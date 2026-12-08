/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

                    A clean-room Electribe 2 firmware.

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

        ElectribeOS is distributed in the hope that it will be useful,
       but WITHOUT ANY WARRANTY; without even the implied warranty of
        MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
          See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    electribeos.c
 *
 * @brief   Blackfin sound engine: playhead, 32 voices, per part filter.
 *
 * The DSP owns musical time. It reads the pattern the CPU published into
 * shared memory, walks it with eos_playhead, and synthesises every part
 * without any per note traffic over the link.
 *
 * Parameter addressing: the kernel hands us one 16 bit index, so the part
 * number is packed in the high byte (`(part << 8) | param`). Global
 * controls live at EOS_DSP_*_PARAM.
 *
 * It is built and rendered on the host by test/test_dsp.c, which maps the
 * shared block at its target address and measures the samples. The Blackfin
 * build, its timing under the kernel and the codec are still unverified.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "module.h"
#include "types.h"

#include "eos_fx_engine.h"
#include "eos_live.h"
#include "eos_pattern.h"
#include "eos_env.h"
#include "eos_glide.h"
#include "eos_playhead.h"
#include "eos_sample_arena.h"
#include "eos_sample_bank.h"
#include "eos_shared.h"

/*----- Macros -------------------------------------------------------*/

/** How often the filter envelope gain is recomputed, in frames. */
#define EOS_FILTER_EG_CHUNK 64u

/** How often the pitch envelope scale is recomputed, in frames. */
#define EOS_PITCH_EG_CHUNK 8u

/*----- Macros -------------------------------------------------------*/

#define EOS_KARPLUS_TAPS 512
#define EOS_SYNC_FRAMES 64
#define EOS_TWO_PI 6.28318530718f
#define EOS_NO_VOICE 0xff

/* One cycle of a sine with linear interpolation between the entries. 1024
 * entries is 4.7e-6 of full scale at worst, about -106 dB, for a multiply
 * and an add instead of a library call: the oscillator needs this for every
 * partial of every voice, every sample. */
#define EOS_SINE_BITS 10u
#define EOS_SINE_SIZE (1u << EOS_SINE_BITS)
#define EOS_SINE_GUARD (EOS_SINE_SIZE + 1u)

enum { ENV_IDLE = 0, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t active;
    uint8_t part;
    uint8_t note;
    uint8_t stage;
    uint32_t age;
    uint32_t gate_frames;
    float phase1;
    float phase2;
    float phase3;
    float inc1;
    float inc2;
    float inc3;
    float env;
    float attack_step;
    float decay_step;
    float sustain;
    float release_step;
    float low;
    float band;
    float sample_pos;
    uint32_t sample_start;
    uint32_t sample_end;
    float sample_inc;
    uint8_t sample_slot;
    float karplus[EOS_KARPLUS_TAPS];
    uint16_t karplus_pos;
    uint32_t noise;   ///< State of the noise source, never zero.
    uint16_t karplus_len;   ///< Delay taps, which sets the string's pitch.
    float karplus_frac;     ///< The rest of the period, in samples.
    float karplus_fb;       ///< Loop feedback, scaled to the string's length.
    float gain;
    float pan;
    float glide;      ///< Frequency scale, 1.0 when not gliding.
    float glide_step;
    float fenv;       ///< Filter envelope, 0..1.
    float fatk;
    float fdec;
    float fsus;
    float frel;
    float famount;    ///< -1..1 from FILTER_EG_AMOUNT.
    float fgain;      ///< Filter coefficient after the envelope.
    uint8_t fstage;
    float penv;       ///< Pitch envelope, 0..1.
    float patk;
    float pdec;
    float pscale;     ///< Pitch envelope scale, refreshed in chunks.
    int32_t pdepth;   ///< Signed offset in parameter units.
    uint8_t pstage;
} t_voice;

typedef struct {
    uint16_t param[EOS_PART_PARAM_COUNT];
    float cutoff_g;
    float cutoff_damp;
    float amp;
    uint8_t last_note; ///< Note the part played last, for SLIDE.
    uint8_t have_last;

    /* The parameters a voice reads every sample, in the form it wants them:
     * see _cache_part. */
    uint8_t c_osc1;    ///< Oscillator 1 type.
    uint8_t c_osc2;    ///< Oscillator 2 type.
    uint8_t c_osc3;    ///< Oscillator 3 type.
    uint8_t c_filter;  ///< Filter model.
    uint8_t c_loop;    ///< Sampler loops rather than a one shot.
    float c_shape1;    ///< 0..1 shapes, depths, levels and pan.
    float c_fm1;
    float c_level1;
    float c_shape2;
    float c_fm2;
    float c_level2;
    float c_level3;
    float c_pan;
} t_part;

/*----- Static variable definitions ----------------------------------*/

static t_voice g_voice[EOS_VOICE_COUNT];
static t_part g_part[EOS_PART_COUNT];
static float g_sine[EOS_SINE_GUARD];
static t_eos_playhead g_playhead;
static volatile t_eos_shared *g_shared;

static uint32_t g_frame_count;
static uint32_t g_voice_age;
static uint32_t g_sample_rate = SAMPLERATE;
static float g_volume = 0.8f;
static uint8_t g_transport;
static uint32_t g_last_step;
static uint32_t g_sample_seq;
static uint32_t g_seek_seq;
static float g_lfo[EOS_PART_COUNT][2];
static float g_mod_pitch[EOS_PART_COUNT];
static float g_mod_amp[EOS_PART_COUNT];
static float g_scene_gain[EOS_PART_COUNT];

static t_eos_sample_bank g_samples;
static t_eos_master_fx g_master_fx;
static t_eos_insert_fx g_insert[EOS_PART_COUNT];
static float g_mfx[5];

/*----- Static function prototypes -----------------------------------*/

static volatile t_eos_shared *_shared(void);
static void _sync_shared(void);
static void _trigger(void *ctx, uint8_t part, uint8_t step, uint8_t note,
                     uint8_t vel, uint32_t gate_frames, uint8_t flags,
                     uint8_t instance, uint8_t instances);
static int16_t _alloc_voice(uint8_t part, uint8_t note);
static void _voice_start(t_voice *voice, uint8_t part, uint8_t note,
                         uint8_t vel, uint32_t gate_frames, uint32_t step,
                         uint8_t instance);
static void _voice_release(t_voice *voice);
static float _osc(uint8_t type, float phase, float shape, float fm_phase,
                  float fm_depth, t_voice *voice, uint8_t part);
static float _karplus_read(const t_voice *voice, uint16_t pos, uint16_t len,
                           float frac, uint16_t back);
static float _filter(t_voice *voice, uint8_t part, float input, float g);
static void _update_coefficients(uint8_t part);
static void _apply_cutoff(uint8_t part, int32_t cutoff);
static void _modulate(void);
static float _note_hz(uint8_t note, int16_t pitch, int16_t detune);
static float _param(uint8_t part, uint16_t index);
static float _param_norm(uint8_t part, uint16_t index);
static void _cache_part(uint8_t part);
static void _sine_init(void);
static float _sine(float cycles);
static void _render(float *left, float *right);
static void _apply_locks(uint32_t step);
static void _apply_live(void);

/*----- Extern function implementations ------------------------------*/

void module_init(void) {

    uint8_t part;

    memset(g_voice, 0, sizeof(g_voice));
    memset(g_part, 0, sizeof(g_part));

    _sine_init();

    g_shared = eos_shared_dsp();

    eos_sample_bank_init(&g_samples);
    eos_fx_master_init(&g_master_fx, g_sample_rate);

    for (part = 0; part < EOS_PART_COUNT; part++) {
        eos_fx_insert_init(&g_insert[part], g_sample_rate);
    }

    g_mfx[0] = (float)EOS_FX_NONE;

    eos_playhead_init(&g_playhead, g_sample_rate);
    eos_playhead_set_state(&g_playhead, &g_shared->playhead);

    for (part = 0; part < EOS_PART_COUNT; part++) {

        g_mod_pitch[part] = 1.0f;
        g_mod_amp[part] = 1.0f;
        g_scene_gain[part] = 1.0f;
        g_part[part].param[EOS_P_AMP_LEVEL] = 700;
        g_part[part].param[EOS_P_PAN] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_VOICE_MODE] = 0;
        g_part[part].param[EOS_P_VOICE_CAP] = 4;
        g_part[part].param[EOS_P_OSC1_TYPE] = 1;
        g_part[part].param[EOS_P_OSC1_LEVEL] = 800;
        g_part[part].param[EOS_P_OSC1_PITCH] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC1_DETUNE] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC1_SHAPE] = 256;
        g_part[part].param[EOS_P_OSC2_TYPE] = 1;
        g_part[part].param[EOS_P_OSC2_LEVEL] = 500;
        g_part[part].param[EOS_P_OSC2_PITCH] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC2_DETUNE] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC2_SHAPE] = 768;
        g_part[part].param[EOS_P_OSC3_TYPE] = 0;
        g_part[part].param[EOS_P_OSC3_LEVEL] = 0;
        g_part[part].param[EOS_P_FILTER_TYPE] = 0;
        g_part[part].param[EOS_P_CUTOFF] = 800;
        g_part[part].param[EOS_P_RESONANCE] = 128;
        g_part[part].param[EOS_P_AMP_ATTACK] = 0;
        g_part[part].param[EOS_P_AMP_DECAY] = 400;
        g_part[part].param[EOS_P_AMP_SUSTAIN] = 900;
        g_part[part].param[EOS_P_AMP_RELEASE] = 200;
        g_part[part].param[EOS_P_FILTER_EG_AMOUNT] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_MFX_SEND] = 0;

        _cache_part(part);
        _update_coefficients(part);
    }
}

/**
 * @brief   One stereo frame.
 *
 * The kernel calls this once per codec frame, so the playhead advances one
 * frame at a time and triggers land on the exact sample.
 */
void module_process(fract32 *in, fract32 *out) {

    float left = 0.0f;
    float right = 0.0f;

    (void)in;

    g_frame_count++;

    if ((g_frame_count % EOS_SYNC_FRAMES) == 0) {
        _sync_shared();
    }

    if (g_transport != 0) {
        eos_playhead_advance(&g_playhead, 1, _trigger, 0);
    }

    _apply_live();

    if (g_playhead.step != g_last_step) {
        g_last_step = g_playhead.step;
        _apply_locks(g_last_step);
    }

    _render(&left, &right);

    if (left > 1.0f) {
        left = 1.0f;
    }

    if (left < -1.0f) {
        left = -1.0f;
    }

    if (right > 1.0f) {
        right = 1.0f;
    }

    if (right < -1.0f) {
        right = -1.0f;
    }

    /* 2147483520 is not a float: it rounds up to 2^31, and the conversion
     * of anything at or above 2^31 is undefined. Scale in double instead. */
    out[0] = (fract32)((double)left * 2147483647.0);
    out[1] = (fract32)((double)right * 2147483647.0);
}

void module_set_param(uint16_t param_index, int32_t value) {

    uint8_t part;
    uint16_t index;

    if ((param_index & EOS_DSP_GLOBAL_MASK) == EOS_DSP_GLOBAL_BASE) {

        switch (param_index) {

        case EOS_DSP_TRANSPORT_PARAM:

            if (value != 0) {
                g_transport = 1;
                eos_playhead_play(&g_playhead);
            } else {
                g_transport = 0;
                eos_playhead_stop(&g_playhead);
            }
            break;

        case EOS_DSP_VOLUME_PARAM:
            g_volume = (float)((value < 0) ? 0 : value) / 1023.0f;
            break;

        case EOS_DSP_MFX_TYPE_PARAM:
            g_mfx[0] = (float)value;
            break;

        case EOS_DSP_MFX_MIX_PARAM:
        case EOS_DSP_MFX_A_PARAM:
        case EOS_DSP_MFX_B_PARAM:
        case EOS_DSP_MFX_C_PARAM:
            g_mfx[1 + (param_index - EOS_DSP_MFX_MIX_PARAM)] =
                (float)((value < 0) ? 0 : value) / 1023.0f;
            break;

        default:
            break;
        }

        eos_fx_master_set(&g_master_fx, (uint8_t)g_mfx[0], g_mfx[1], g_mfx[2],
                          g_mfx[3], g_mfx[4]);

        return;
    }

    part = (uint8_t)(param_index >> 8);
    index = param_index & 0xffu;

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return;
    }

    if (value < 0) {
        value = 0;
    }

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    g_part[part].param[index] = (uint16_t)value;
    _cache_part(part);

    /* Anything the filter or the insert effect keeps a copy of has to be
     * refreshed here, or an edit never reaches the audio. */
    if ((index == EOS_P_CUTOFF) || (index == EOS_P_RESONANCE) ||
        (index == EOS_P_FILTER_TYPE) || (index == EOS_P_AMP_LEVEL) ||
        (index == EOS_P_PAN) || (index == EOS_P_IFX_TYPE) ||
        (index == EOS_P_IFX_MIX) || (index == EOS_P_IFX_A) ||
        (index == EOS_P_IFX_B) || (index == EOS_P_IFX_C)) {
        _update_coefficients(part);
    }
}

int32_t module_get_param(uint16_t param_index) {

    uint8_t part = (uint8_t)(param_index >> 8);
    uint16_t index = param_index & 0xffu;

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return 0;
    }

    return (int32_t)g_part[part].param[index];
}

uint32_t module_get_param_count(void) { return EOS_PART_PARAM_COUNT; }

void module_get_param_name(uint16_t param_index, char *text) {

    (void)param_index;

    if (text != 0) {
        text[0] = 'P';
        text[1] = '\0';
    }
}

/*----- Static function implementations ------------------------------*/

/**
 * @brief   Apply the parameter locks the CPU queued for this step.
 *
 * Entries are keyed by absolute step, so a part that walks backwards or
 * pingpongs still gets the value written for the step it actually plays.
 */
/**
 * @brief   Start and stop the notes played from the pads.
 *
 * A live note is held until its release arrives, so it ignores the step
 * gate; the sequencer's own voices are untouched.
 */
static void _apply_live(void) {

    t_eos_live_entry entries[8];
    uint8_t count = eos_live_drain(&_shared()->live, entries, 8);
    uint8_t i;

    for (i = 0; i < count; i++) {

        uint8_t v;

        if ((entries[i].part >= EOS_PART_COUNT) ||
            (entries[i].note > 127)) {
            continue;
        }

        if (entries[i].on != 0) {

            int16_t slot;

            /* A muted part stays muted under the fingers too. */
            if ((g_playhead.gate_mask & (1u << entries[i].part)) == 0) {
                continue;
            }

            slot = _alloc_voice(entries[i].part, entries[i].note);

            if (slot < 0) {
                continue;
            }

            _voice_start(&g_voice[slot], entries[i].part, entries[i].note,
                         entries[i].vel, 0, g_playhead.state != 0 ?
                             g_playhead.state->step : 0u, 0);
            continue;
        }

        for (v = 0; v < EOS_VOICE_COUNT; v++) {

            if ((g_voice[v].active != 0) &&
                (g_voice[v].part == entries[i].part) &&
                (g_voice[v].note == entries[i].note)) {
                _voice_release(&g_voice[v]);
            }
        }
    }
}

static void _apply_locks(uint32_t step) {

    volatile t_eos_lock_ring *ring = &_shared()->locks;

    while (ring->consumer != ring->producer) {

        volatile t_eos_lock_entry *entry =
            &ring->entry[ring->consumer % EOS_LOCK_RING];

        if (entry->step > step) {
            break;
        }

        if ((entry->part < EOS_PART_COUNT) &&
            (entry->param < EOS_PART_PARAM_COUNT)) {
            g_part[entry->part].param[entry->param] = entry->value;
            _cache_part(entry->part);
            _update_coefficients(entry->part);
        }

        ring->consumer = ring->consumer + 1u;
    }
}

static volatile t_eos_shared *_shared(void) {

    if (g_shared == 0) {
        g_shared = eos_shared_dsp();
    }

    return g_shared;
}

/**
 * @brief   Where the part is inside its pattern, as the matrix sees it.
 *
 * The index comes from the playhead, so reverse and random play modes sweep
 * the value the way they play the pattern.
 */
static int16_t _part_step_value(uint8_t part) {

    const t_eos_dsp_pattern *pattern = g_playhead.pattern;
    uint8_t length;
    uint8_t mode;
    uint8_t step;

    if ((pattern == 0) || (part >= EOS_PART_COUNT)) {
        return 0;
    }

    length = pattern->parts[part].length;
    mode = pattern->parts[part].play_mode;
    step = eos_playhead_step_index(g_playhead.step, length, mode, part);

    return eos_mod_step_value_source(step, length);
}

/**
 * @brief   Run each part's modulation slots at control rate.
 *
 * Filter cutoff is the destination that matters most and is applied here;
 * audio rate destinations stay on the step path.
 */
static void _modulate(void) {

    volatile t_eos_mod_publish *mods = &_shared()->mods;
    uint8_t wheel = _shared()->control.modwheel;
    uint8_t touch = _shared()->control.aftertouch;
    uint8_t part;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        int16_t sources[EOS_SRC_COUNT];
        int32_t offset;
        float rate1 = _param_norm(part, EOS_P_LFO1_RATE);
        float rate2 = _param_norm(part, EOS_P_LFO2_RATE);

        g_lfo[part][0] += EOS_TWO_PI * (0.05f + (rate1 * 20.0f)) /
                          (float)g_sample_rate * (float)EOS_SYNC_FRAMES;
        g_lfo[part][1] += EOS_TWO_PI * (0.05f + (rate2 * 20.0f)) /
                          (float)g_sample_rate * (float)EOS_SYNC_FRAMES;

        if (g_lfo[part][0] > EOS_TWO_PI) {
            g_lfo[part][0] -= EOS_TWO_PI;
        }

        if (g_lfo[part][1] > EOS_TWO_PI) {
            g_lfo[part][1] -= EOS_TWO_PI;
        }

        memset(sources, 0, sizeof(sources));

        /* The newest sounding voice of the part feeds the envelope
         * sources, so a filter sweep can drag the matrix with it. */
        {
            uint8_t v;
            uint32_t newest = 0;
            const t_voice *pick = 0;

            for (v = 0; v < EOS_VOICE_COUNT; v++) {

                if ((g_voice[v].active == 0) || (g_voice[v].part != part)) {
                    continue;
                }

                if ((pick == 0) || (g_voice[v].age > newest)) {
                    newest = g_voice[v].age;
                    pick = &g_voice[v];
                }
            }

            if (pick != 0) {
                sources[EOS_SRC_AMP_ENV] = eos_mod_env_source(pick->env);
                sources[EOS_SRC_FILTER_ENV] = eos_mod_env_source(pick->fenv);
            }
        }

        /* The panel's performance controls arrive with the transport, so a
         * mod wheel sweep moves every part that routes it. */
        sources[EOS_SRC_MODWHEEL] = eos_mod_wheel_source(wheel);
        sources[EOS_SRC_AFTERTOUCH] = eos_mod_wheel_source(touch);

        /* Velocity and key track stay per voice, but the step the part is on
         * belongs here: every voice of the part sweeps together. */
        sources[EOS_SRC_STEP_VALUE] = _part_step_value(part);

        sources[EOS_SRC_LFO1] = (int16_t)(sinf(g_lfo[part][0]) * 1024.0f);
        sources[EOS_SRC_LFO2] =
            (int16_t)((1.0f - (4.0f * fabsf((g_lfo[part][1] / EOS_TWO_PI) -
                                             0.5f))) *
                      1024.0f);

        offset = eos_mod_sum((const t_eos_mod_matrix *)&mods->part[part],
                             sources, EOS_P_CUTOFF);

        _apply_cutoff(part, (int32_t)g_part[part].param[EOS_P_CUTOFF] + offset);

        /* Pitch and level are applied per sample from these factors. */
        offset = eos_mod_sum((const t_eos_mod_matrix *)&mods->part[part],
                             sources, EOS_P_OSC1_PITCH);
        g_mod_pitch[part] = eos_mod_pitch_scale(offset);

        offset = eos_mod_sum((const t_eos_mod_matrix *)&mods->part[part],
                             sources, EOS_P_AMP_LEVEL);
        g_mod_amp[part] = eos_mod_amp_gain(offset);
    }
}

static void _sync_shared(void) {

    uint8_t part;

    volatile t_eos_shared *shared = _shared();
    volatile t_eos_dsp_pattern *latest;

    if (shared == 0) {
        return;
    }

    latest = eos_pattern_latest(&shared->ipc, g_playhead.pattern_seq);

    if (latest != 0) {
        eos_playhead_offer(&g_playhead, (const t_eos_dsp_pattern *)latest);
    }

    /* Rebuild the sample bank when the CPU publishes a new registry. */
    if (shared->samples.seq != g_sample_seq) {

        g_sample_seq = shared->samples.seq;
        eos_sample_bank_init(&g_samples);
        eos_sample_bank_apply(
            &g_samples,
            (const t_eos_sample_registry *)&shared->samples,
            (const int16_t *)(uintptr_t)EOS_SAMPLE_ARENA_DSP_BASE);
    }

    if (shared->control.seek_seq != g_seek_seq) {

        g_seek_seq = shared->control.seek_seq;
        eos_playhead_seek(&g_playhead, shared->control.seek_step);
    }

    _modulate();

    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_scene_gain[part] =
            (float)shared->gain.gain[part] / (float)EOS_GAIN_UNITY;
    }

    eos_playhead_set_gate_mask(&g_playhead, shared->control.gate_mask);
    eos_playhead_set_fill(&g_playhead, shared->control.fill != 0);
    eos_playhead_set_tempo(&g_playhead, shared->control.tempo_milli);
}

static void _trigger(void *ctx, uint8_t part, uint8_t step, uint8_t note,
                     uint8_t vel, uint32_t gate_frames, uint8_t flags,
                     uint8_t instance, uint8_t instances) {

    t_voice *voice;
    uint8_t i;

    (void)ctx;
    (void)step;
    (void)instance;
    (void)instances;

    if ((part >= EOS_PART_COUNT) || (note > 127)) {
        return;
    }

    /* A tie extends the sounding voice instead of retriggering it. */
    if ((flags & EOS_DSP_STEP_TIE) != 0) {

        for (i = 0; i < EOS_VOICE_COUNT; i++) {

            if ((g_voice[i].active != 0) && (g_voice[i].part == part)) {
                g_voice[i].gate_frames += gate_frames;
                g_voice[i].stage = ENV_ATTACK;
            }
        }

        return;
    }

    if (g_playhead.gate_mask & (1u << part)) {
        /* Audible part. */
    } else {
        return;
    }

    {
        int16_t slot = _alloc_voice(part, note);

        if (slot < 0) {
            return;
        }

        voice = &g_voice[slot];
    }

    _voice_start(voice, part, note, vel, gate_frames, step, instance);

    /* SLIDE steps start at the previous note and glide up or down. */
    if ((flags & EOS_DSP_STEP_SLIDE) != 0) {

        uint32_t glide_ms = 1u +
                            (uint32_t)(_param_norm(part, EOS_P_GLIDE) *
                                       500.0f);
        uint32_t frames =
            (glide_ms * (uint32_t)g_sample_rate) / 1000u;

        if (g_part[part].have_last && (g_part[part].last_note != note)) {
            voice->glide = eos_glide_ratio(g_part[part].last_note, note);
            voice->glide_step = eos_glide_increment(frames);
        }
    }

    g_part[part].last_note = note;
    g_part[part].have_last = 1;
}

static int16_t _alloc_voice(uint8_t part, uint8_t note) {

    uint8_t i;
    int16_t best = -1;
    uint32_t oldest = 0xffffffffu;
    uint8_t cap = (uint8_t)g_part[part].param[EOS_P_VOICE_CAP];
    uint8_t mono = (uint8_t)g_part[part].param[EOS_P_VOICE_MODE];
    uint8_t count = 0;

    if (cap < 1) {
        cap = 1;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if ((g_voice[i].active != 0) && (g_voice[i].part == part)) {

            count++;

            if ((mono != 0) || (g_voice[i].note == note)) {
                return (int16_t)i;
            }
        }
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if (g_voice[i].active == 0) {
            return (int16_t)i;
        }
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if ((g_voice[i].part == part) && (g_voice[i].age < oldest)) {
            oldest = g_voice[i].age;
            best = i;
        }
    }

    if ((best < 0) || (count < cap)) {

        oldest = 0xffffffffu;

        for (i = 0; i < EOS_VOICE_COUNT; i++) {
            if (g_voice[i].age < oldest) {
                oldest = g_voice[i].age;
                best = (int16_t)i;
            }
        }
    }

    return best;
}

static void _voice_start(t_voice *voice, uint8_t part, uint8_t note,
                         uint8_t vel, uint32_t gate_frames, uint32_t step,
                         uint8_t instance) {

    float attack_ms;
    float decay_ms;
    float release_ms;
    float sr = (float)g_sample_rate;
    uint32_t i;

    memset(voice->karplus, 0, sizeof(voice->karplus));

    /* The string is as long as the note's period, whole taps and the
     * fraction between them, so it plays the note that asked for it rather
     * than the nearest whole sample. The line holds 512 taps, which reaches
     * down to about F sharp 2; anything below that is clamped. */
    {
        float taps = sr / _note_hz(note, 0, 0);

        if (taps > (float)(EOS_KARPLUS_TAPS - 3)) {
            taps = (float)(EOS_KARPLUS_TAPS - 3);
        }

        if (taps < 4.0f) {
            taps = 4.0f;
        }

        /* The loop averages two neighbouring taps, which delays it by half
         * a sample, so the line is half a sample shorter than the period. */
        taps -= 0.5f;

        if (taps < 4.0f) {
            taps = 4.0f;
        }

        voice->karplus_len = (uint16_t)taps;
        voice->karplus_frac = taps - (float)voice->karplus_len;

        /* A wave loses a little each time it goes round, and a long string
         * goes round far fewer times a second than a short one, so the loss
         * per lap has to shrink with the length if every note is to ring for
         * about the same time. A lap is len samples, so a coefficient of
         * exp(-len / 24000) is a fixed decay time of half a second whatever
         * the note: scaling the coefficient the other way made high notes
         * die in milliseconds. */
        voice->karplus_fb =
            expf(-(float)voice->karplus_len / 24000.0f);
    }

    /* Any value but zero: zero is the fixed point of the noise generator. */
    voice->noise = 0x9e3779b9u ^ ((uint32_t)part << 8) ^ (uint32_t)note ^
                   (g_voice_age * 2654435761u);

    /* Pluck the string: the delay line is the instrument, so it starts with
     * a burst of noise rather than silence, which would ring with nothing.
     * Exactly one period of it, in the taps the first lap will read: filling
     * the whole line instead threw a broadband click over the top of the
     * pluck, which both sounded wrong and hid the string's period. */
    for (i = 0; i < voice->karplus_len; i++) {
        voice->noise ^= voice->noise << 13;
        voice->noise ^= voice->noise >> 17;
        voice->noise ^= voice->noise << 5;

        voice->karplus[(EOS_KARPLUS_TAPS - voice->karplus_len + i) %
                       EOS_KARPLUS_TAPS] =
            ((float)(voice->noise >> 8) / (float)0x00800000u) - 1.0f;
    }

    voice->active = 1;
    voice->part = part;
    voice->note = note;
    voice->stage = ENV_ATTACK;
    voice->age = ++g_voice_age;
    voice->gate_frames = gate_frames;
    voice->env = 0.0f;
    voice->low = 0.0f;
    voice->band = 0.0f;
    voice->karplus_pos = 0;
    voice->gain = (float)vel / 127.0f;

    voice->sample_slot = (uint8_t)g_part[part].param[EOS_P_SAMPLE_SLOT];
    voice->sample_pos = 0.0f;
    voice->sample_inc = 0.0f;

    if ((voice->sample_slot < EOS_SAMPLE_BANK_SLOTS) &&
        g_samples.slot[voice->sample_slot].used) {

        const t_eos_sample_slot *entry = &g_samples.slot[voice->sample_slot];
        float start = _param_norm(part, EOS_P_SAMPLE_START);
        float tune = ((float)g_part[part].param[EOS_P_SAMPLE_TUNE] -
                      ((float)EOS_PARAM_MAX * 0.5f)) /
                     (float)EOS_PARAM_MAX;

        /* One output frame advances the read head by the interval from the
         * sample's root note, scaled by the rate the sample was recorded at
         * against the rate this engine runs at. Dividing by the sample rate
         * alone would crawl at a few samples a second. */
        voice->sample_pos = start * (float)entry->frames;
        voice->sample_inc = (_note_hz(note, 0, 0) /
                             _note_hz((entry->root != 0) ? entry->root : 60, 0,
                                      0)) *
                            ((float)entry->rate / sr) * (1.0f + tune);

        /* SAMPLE_END trims the tail; the play range is start..end. */
        voice->sample_start = (uint32_t)voice->sample_pos;
        voice->sample_end = voice->sample_start +
                            (uint32_t)(_param_norm(part, EOS_P_SAMPLE_END) *
                                       (float)(entry->frames -
                                               voice->sample_start));

        if (voice->sample_end < (voice->sample_start + 32u)) {
            voice->sample_end = voice->sample_start + 32u;
        }

        if (voice->sample_end > entry->frames) {
            voice->sample_end = entry->frames;
        }
    }

    voice->phase1 = 0.0f;
    voice->phase2 = 0.25f;
    voice->phase3 = 0.5f;
    voice->glide = 1.0f;
    voice->glide_step = 1.0f;

    /* Filter envelope: same four stages, its own times. */
    {
        float fatk_ms = 1.0f + (_param_norm(part, EOS_P_FILTER_ATTACK) *
                                4000.0f);
        float fdec_ms = 1.0f + (_param_norm(part, EOS_P_FILTER_DECAY) *
                                4000.0f);
        float frel_ms = 1.0f + (_param_norm(part, EOS_P_FILTER_RELEASE) *
                                4000.0f);

        voice->fenv = 0.0f;
        voice->fstage = ENV_ATTACK;
        voice->fgain = g_part[part].cutoff_g;
        voice->fsus = _param_norm(part, EOS_P_FILTER_SUSTAIN);
        voice->fatk = 1.0f / ((fatk_ms / 1000.0f) * sr);
        voice->fdec = (1.0f - voice->fsus) /
                      ((fdec_ms / 1000.0f) * sr);
        voice->frel = voice->fsus / ((frel_ms / 1000.0f) * sr);
        voice->famount =
            (_param_norm(part, EOS_P_FILTER_EG_AMOUNT) * 2.0f) - 1.0f;

        if (voice->fatk < 1.0e-7f) {
            voice->fatk = 1.0e-7f;
        }

        if (voice->fdec < 1.0e-7f) {
            voice->fdec = 1.0e-7f;
        }

        if (voice->frel < 1.0e-7f) {
            voice->frel = 1.0e-7f;
        }
    }

    /* Pitch envelope: attack up, decay back to zero, no sustain. */
    {
        float patk_ms = 1.0f + (_param_norm(part, EOS_P_PITCH_ATTACK) *
                                4000.0f);
        float pdec_ms = 1.0f + (_param_norm(part, EOS_P_PITCH_DECAY) *
                                4000.0f);

        voice->penv = 0.0f;
        voice->pstage = ENV_ATTACK;
        voice->patk = 1.0f / ((patk_ms / 1000.0f) * sr);
        voice->pdec = 1.0f / ((pdec_ms / 1000.0f) * sr);
        voice->pdepth = (int32_t)g_part[part].param[EOS_P_PITCH_DEPTH] -
                        (EOS_PARAM_MAX / 2);
        voice->pscale = 1.0f;

        if (voice->patk < 1.0e-7f) {
            voice->patk = 1.0e-7f;
        }

        if (voice->pdec < 1.0e-7f) {
            voice->pdec = 1.0e-7f;
        }
    }

    voice->inc1 = _note_hz(note,
                           (int16_t)g_part[part].param[EOS_P_OSC1_PITCH] -
                               (EOS_PARAM_MAX / 2),
                           (int16_t)g_part[part].param[EOS_P_OSC1_DETUNE] -
                               (EOS_PARAM_MAX / 2)) /
                  sr;

    voice->inc2 = _note_hz(note,
                           (int16_t)g_part[part].param[EOS_P_OSC2_PITCH] -
                               (EOS_PARAM_MAX / 2),
                           (int16_t)g_part[part].param[EOS_P_OSC2_DETUNE] -
                               (EOS_PARAM_MAX / 2)) /
                  sr;

    voice->inc3 = _note_hz(note,
                           (int16_t)g_part[part].param[EOS_P_OSC3_PITCH] -
                               (EOS_PARAM_MAX / 2),
                           (int16_t)g_part[part].param[EOS_P_OSC3_DETUNE] -
                               (EOS_PARAM_MAX / 2)) /
                  sr;

    /* Velocity and key track are per voice, so they are folded in once
     * here rather than in the control rate modulation loop. */
    {
        const t_eos_mod_matrix *mod =
            (const t_eos_mod_matrix *)&_shared()->mods.part[part];
        int16_t sources[EOS_SRC_COUNT];
        float pitch_scale;

        memset(sources, 0, sizeof(sources));

        sources[EOS_SRC_VELOCITY] = eos_mod_velocity_source(vel);
        sources[EOS_SRC_KEYTRACK] = eos_mod_keytrack_source(note);
        sources[EOS_SRC_STEP_VALUE] = _part_step_value(part);
        sources[EOS_SRC_STEP_RANDOM] =
            eos_mod_step_random_source(step, part, instance);

        voice->gain *=
            eos_mod_amp_gain(eos_mod_sum(mod, sources, EOS_P_AMP_LEVEL));

        pitch_scale =
            eos_mod_pitch_scale(eos_mod_sum(mod, sources, EOS_P_OSC1_PITCH));

        voice->inc1 *= pitch_scale;
        voice->inc2 *= pitch_scale;
        voice->inc3 *= pitch_scale;
    }

    attack_ms = 1.0f + (_param_norm(part, EOS_P_AMP_ATTACK) * 4000.0f);
    decay_ms = 1.0f + (_param_norm(part, EOS_P_AMP_DECAY) * 4000.0f);
    release_ms = 1.0f + (_param_norm(part, EOS_P_AMP_RELEASE) * 4000.0f);

    voice->sustain = _param_norm(part, EOS_P_AMP_SUSTAIN);
    voice->attack_step = 1.0f / ((attack_ms / 1000.0f) * sr);
    voice->decay_step = (1.0f - voice->sustain) /
                        ((decay_ms / 1000.0f) * sr);
    voice->release_step = voice->sustain /
                          ((release_ms / 1000.0f) * sr);

    if (voice->attack_step < 1.0e-7f) {
        voice->attack_step = 1.0e-7f;
    }

    if (voice->decay_step < 1.0e-7f) {
        voice->decay_step = 1.0e-7f;
    }
}

static void _voice_release(t_voice *voice) {

    if (voice->stage != ENV_RELEASE) {
        voice->stage = ENV_RELEASE;
        voice->fstage = ENV_RELEASE;
        voice->release_step = voice->env / (0.1f * (float)g_sample_rate);

        if (voice->release_step < 1.0e-7f) {
            voice->release_step = 1.0e-7f;
        }
    }
}

/**
 * @brief   Read the plucked string at a fractional distance.
 *
 * `len` taps back plus `frac` of the next one, then `back` more taps: the
 * whole sample part and the fraction together are the period of the note,
 * so a note whose period falls between two samples still plays in tune.
 */
static float _karplus_read(const t_voice *voice, uint16_t pos, uint16_t len,
                           float frac, uint16_t back) {

    uint16_t first = (uint16_t)((pos + EOS_KARPLUS_TAPS - (len + back)) %
                                EOS_KARPLUS_TAPS);
    uint16_t second =
        (uint16_t)((first + EOS_KARPLUS_TAPS - 1u) % EOS_KARPLUS_TAPS);

    return voice->karplus[first] +
           ((voice->karplus[second] - voice->karplus[first]) * frac);
}

/**
 * @brief   Fill the sine table, with the first entry repeated as a guard.
 */
static void _sine_init(void) {

    uint32_t i;

    for (i = 0; i < EOS_SINE_GUARD; i++) {
        g_sine[i] = sinf(EOS_TWO_PI * (float)i / (float)EOS_SINE_SIZE);
    }
}

/**
 * @brief   Sine of a phase measured in cycles, from the table.
 *
 * One cycle is one entry in the table, so a value past the wrap is the same
 * expression as any other: subtract the whole part and interpolate. `sinf`
 * does argument reduction on every call, which is why it is not in here.
 */
static float _sine(float cycles) {

    float scaled;
    float frac;
    uint32_t index;

    /* Only the fractional part matters, and the conversion truncates. */
    cycles -= (float)(int32_t)cycles;

    if (cycles < 0.0f) {
        cycles += 1.0f;
    }

    scaled = cycles * (float)EOS_SINE_SIZE;
    index = (uint32_t)scaled;

    if (index >= EOS_SINE_SIZE) {
        index = EOS_SINE_SIZE - 1u;
    }

    frac = scaled - (float)index;

    return g_sine[index] + ((g_sine[index + 1u] - g_sine[index]) * frac);
}

static float _osc(uint8_t type, float phase, float shape, float fm_phase,
                  float fm_depth, t_voice *voice, uint8_t part) {

    float value = 0.0f;
    float sine;
    float saw;

    switch (type) {

    case EOS_OSC_ANALOG:
        saw = (2.0f * phase) - 1.0f;
        sine = _sine(phase);

        if (shape < 0.5f) {
            value = (saw * (1.0f - (2.0f * shape))) + (sine * (2.0f * shape));
        } else {
            float square = (phase < 0.5f) ? 1.0f : -1.0f;
            value = (sine * (2.0f - (2.0f * shape))) +
                    (square * ((2.0f * shape) - 1.0f));
        }
        break;

    case EOS_OSC_WAVETABLE:
        value = (_sine(phase) * (1.0f - shape)) +
                (_sine(3.0f * phase) * shape);
        break;

    case EOS_OSC_FM:
        /* The phase offset is in cycles, so the radians of a classic FM
         * index are divided by two pi rather than multiplied back. */
        value = _sine(phase + ((fm_depth * _sine(fm_phase)) * 0.15915494f));
        break;

    case EOS_OSC_PHASE_DIST:
        /* The phase is bent inside each cycle, so the note keeps its pitch
         * and the waveform gets sharper. Scaling the phase by a factor, as
         * this did, multiplies the frequency instead: half depth played the
         * note a twelfth up. */
        value = _sine(phase + (0.9f * shape * phase * (1.0f - phase)));
        break;

    case EOS_OSC_NOISE:
        /* xorshift32, advanced once per call: a real white source with no DC
         * offset. The old generator shifted the frame counter instead of
         * mixing it, so it only moved every 256 frames and read as a slow
         * ramp that a closed filter happily passed as DC. */
        voice->noise ^= voice->noise << 13;
        voice->noise ^= voice->noise >> 17;
        voice->noise ^= voice->noise << 5;

        value = ((float)(voice->noise >> 8) / (float)0x00800000u) - 1.0f;
        break;

    case EOS_OSC_SAMPLE:
        /* Played once per frame from _render, so the position advances once. */
        value = 0.0f;
        break;

    case EOS_OSC_KARPLUS: {

        uint16_t len = voice->karplus_len;
        uint16_t pos = voice->karplus_pos;
        float frac = voice->karplus_frac;
        float first;
        float second;

        /* Karplus-Strong: averaging two neighbouring taps damps the top of
         * the string as the wave travels, so the pluck darkens and settles
         * on its pitch instead of staying a burst of noise. A three point
         * average is stronger, but it is applied once per sample and so
         * dozens of times per lap on a short string: at C6 it took so much
         * out of every pass that the note was gone in a few milliseconds.
         * Mixing in an excitation that is always zero left a line that
         * started empty empty for ever. */
        if (len < 4u) {
            len = 4u;
        }

        if (len > (EOS_KARPLUS_TAPS - 2u)) {
            len = EOS_KARPLUS_TAPS - 2u;
        }

        if (pos >= EOS_KARPLUS_TAPS) {
            pos = 0;
        }

        first = _karplus_read(voice, pos, len, frac, 0u);
        second = _karplus_read(voice, pos, len, frac, 1u);

        voice->karplus[pos] =
            0.5f * (first + second) * voice->karplus_fb;
        voice->karplus_pos =
            (uint16_t)((pos + 1u) % EOS_KARPLUS_TAPS);

        value = first;
        break;
    }

    default:
        value = 0.0f;
        break;
    }

    (void)part;

    return value;
}

/**
 * @brief   tanh, near enough, for the ladder's saturator.
 *
 * The ladder passes its output through tanh to keep it bounded, and the
 * library call cost 500 thousand instructions a block at 32 voices, an
 * eighth of the whole block, once per voice per sample. The curve does not
 * need to be exact: this odd polynomial is within 2.2e-4 of tanh out to 2.5,
 * which is the range the filter reaches, and it is clamped there rather than
 * followed further, so the output cannot leave 0.9868 either way.
 *
 * The coefficients are a minimax fit of tanh on 0..2.5 in float precision,
 * checked at 80,001 points: worst error 2.2e-4, monotone, no division.
 */
static float _ladder_sat(float x) {

    float u;

    if (x > 2.5f) {
        x = 2.5f;
    } else if (x < -2.5f) {
        x = -2.5f;
    }

    u = x * x;

    return x * (9.986290335655212e-01f +
                u * (-3.230544328689575e-01f +
                     u * (1.1011316627264023e-01f +
                          u * (-2.8578469529747963e-02f +
                               u * (4.839689005166292e-03f +
                                    u * (-4.608874151017517e-04f +
                                         u * 1.8482614905224182e-05f))))));
}

static float _filter(t_voice *voice, uint8_t part, float input, float g) {

    float damp = g_part[part].cutoff_damp;
    float high;

    voice->low += g * voice->band;
    high = input - voice->low - (damp * voice->band);
    voice->band += g * high;

    switch (g_part[part].c_filter) {

    case EOS_FILTER_HP:
        return high;

    case EOS_FILTER_BP:
        return voice->band;

    case EOS_FILTER_NOTCH:
        return high + voice->low;

    case EOS_FILTER_LADDER:
        return _ladder_sat(voice->low * 1.5f);

    case EOS_FILTER_ACID:
        return voice->low + (voice->band * 0.3f);

    case EOS_FILTER_COMB:
        return input - voice->band;

    case EOS_FILTER_LP:
    default:
        return voice->low;
    }
}

/**
 * @brief   Filter coefficients from a cutoff value, modulated or not.
 */
static void _apply_cutoff(uint8_t part, int32_t cutoff) {

    float resonance = _param_norm(part, EOS_P_RESONANCE);
    float damp = 1.6f - (resonance * 1.5f);
    float limit;
    float hz;

    if (cutoff < 0) {
        cutoff = 0;
    }

    if (cutoff > EOS_PARAM_MAX) {
        cutoff = EOS_PARAM_MAX;
    }

    hz = 30.0f * powf(1000.0f, (float)cutoff / (float)EOS_PARAM_MAX);

    if (hz > 0.45f * (float)g_sample_rate) {
        hz = 0.45f * (float)g_sample_rate;
    }

    g_part[part].cutoff_g = 2.0f * sinf(3.14159265f * hz /
                                        (float)g_sample_rate);
    g_part[part].cutoff_damp = damp;

    /* The state variable loop is stable while g * (g + damp) < 2, so the
     * highest usable coefficient depends on the resonance. Past it the
     * filter gains energy every sample and the output runs away; solving
     * g^2 + damp*g - 2 = 0 gives the limit for the current damping. */
    limit = 0.5f * (sqrtf((damp * damp) + 8.0f) - damp);

    if (g_part[part].cutoff_g > limit) {
        g_part[part].cutoff_g = limit;
    }

    if (g_part[part].cutoff_damp < 0.05f) {
        g_part[part].cutoff_damp = 0.05f;
    }
}

static void _update_coefficients(uint8_t part) {

    _apply_cutoff(part, (int32_t)g_part[part].param[EOS_P_CUTOFF]);

    g_part[part].amp = _param_norm(part, EOS_P_AMP_LEVEL);

    eos_fx_insert_set(&g_insert[part],
                      (uint8_t)g_part[part].param[EOS_P_IFX_TYPE],
                      _param_norm(part, EOS_P_IFX_MIX),
                      _param_norm(part, EOS_P_IFX_A),
                      _param_norm(part, EOS_P_IFX_B),
                      _param_norm(part, EOS_P_IFX_C));
}

static float _note_hz(uint8_t note, int16_t pitch, int16_t detune) {

    float semitones = (float)((int16_t)note - 69) +
                      ((float)pitch / (float)EOS_PARAM_MAX * 48.0f) +
                      ((float)detune / (float)EOS_PARAM_MAX * 2.0f);

    return 440.0f * powf(2.0f, semitones / 12.0f);
}

static float _param(uint8_t part, uint16_t index) {

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return 0.0f;
    }

    return (float)g_part[part].param[index];
}

/**
 * @brief   Copy the parameters the per frame path reads into plain floats.
 *
 * A voice read about a dozen of them every sample, each through a checked
 * call and a division: at 32 voices that was a fifth of the whole engine,
 * spent looking up numbers that only move when a knob, a lock or a mod
 * writes them. They are copied here on every write instead, so a change is
 * still heard on the frame it happens.
 */
static void _cache_part(uint8_t part) {

    t_part *p;

    if (part >= EOS_PART_COUNT) {
        return;
    }

    p = &g_part[part];

    p->c_osc1 = (uint8_t)p->param[EOS_P_OSC1_TYPE];
    p->c_osc2 = (uint8_t)p->param[EOS_P_OSC2_TYPE];
    p->c_osc3 = (uint8_t)p->param[EOS_P_OSC3_TYPE];
    p->c_filter = (uint8_t)p->param[EOS_P_FILTER_TYPE];
    p->c_loop = (uint8_t)((p->param[EOS_P_SAMPLE_LOOP] != 0u) ? 1u : 0u);

    p->c_shape1 = (float)p->param[EOS_P_OSC1_SHAPE] / (float)EOS_PARAM_MAX;
    p->c_fm1 = (float)p->param[EOS_P_OSC1_FM_DEPTH] / (float)EOS_PARAM_MAX;
    p->c_level1 = (float)p->param[EOS_P_OSC1_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_shape2 = (float)p->param[EOS_P_OSC2_SHAPE] / (float)EOS_PARAM_MAX;
    p->c_fm2 = (float)p->param[EOS_P_OSC2_FM_DEPTH] / (float)EOS_PARAM_MAX;
    p->c_level2 = (float)p->param[EOS_P_OSC2_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_level3 = (float)p->param[EOS_P_OSC3_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_pan = (float)p->param[EOS_P_PAN] / (float)EOS_PARAM_MAX;
}

static float _param_norm(uint8_t part, uint16_t index) {

    return _param(part, index) / (float)EOS_PARAM_MAX;
}

static void _render(float *left, float *right) {

    float bus[EOS_PART_COUNT];
    uint8_t i;
    uint8_t part;
    float sum_l = 0.0f;
    float sum_r = 0.0f;
    float fgain;
    float pitch_scale = 1.0f;

    memset(bus, 0, sizeof(bus));

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        t_voice *voice = &g_voice[i];
        uint8_t type1;
        uint8_t type2;
        uint8_t type3;
        float sample;

        if (voice->active == 0) {
            continue;
        }

        part = voice->part;

        /* Envelope. */
        switch (voice->stage) {

        case ENV_ATTACK:
            voice->env += voice->attack_step;

            if (voice->env >= 1.0f) {
                voice->env = 1.0f;
                voice->stage = ENV_DECAY;
            }
            break;

        case ENV_DECAY:
            voice->env -= voice->decay_step;

            if (voice->env <= voice->sustain) {
                voice->env = voice->sustain;
                voice->stage = ENV_SUSTAIN;
            }
            break;

        case ENV_SUSTAIN:
            voice->env = voice->sustain;
            break;

        case ENV_RELEASE:
            voice->env -= voice->release_step;

            if (voice->env <= 0.0f) {
                voice->env = 0.0f;
                voice->active = 0;
                continue;
            }
            break;

        default:
            continue;
        }

        if (voice->gate_frames > 0) {
            voice->gate_frames--;
            if (voice->gate_frames == 0) {
                _voice_release(voice);
            }
        }

        switch (voice->fstage) {

        case ENV_ATTACK:
            voice->fenv += voice->fatk;

            if (voice->fenv >= 1.0f) {
                voice->fenv = 1.0f;
                voice->fstage = ENV_DECAY;
            }
            break;

        case ENV_DECAY:
            voice->fenv -= voice->fdec;

            if (voice->fenv <= voice->fsus) {
                voice->fenv = voice->fsus;
                voice->fstage = ENV_SUSTAIN;
            }
            break;

        case ENV_SUSTAIN:
            voice->fenv = voice->fsus;
            break;

        default:
            voice->fenv -= voice->frel;

            if (voice->fenv < 0.0f) {
                voice->fenv = 0.0f;
            }
            break;
        }

        /* The envelope gain is exponential in frequency, which is not cheap
         * enough to run per sample per voice, so it is refreshed once per
         * control period: 750 times a second per voice instead of 48000. */
        if ((g_frame_count & (EOS_FILTER_EG_CHUNK - 1u)) == 0u) {
            voice->fgain = eos_env_filter_gain(g_part[part].cutoff_g,
                                               voice->famount, voice->fenv);
        }

        fgain = voice->fgain;

        if (voice->pstage == ENV_ATTACK) {
            voice->penv += voice->patk;

            if (voice->penv >= 1.0f) {
                voice->penv = 1.0f;
                voice->pstage = ENV_DECAY;
            }
        } else if (voice->penv > 0.0f) {
            voice->penv -= voice->pdec;

            if (voice->penv < 0.0f) {
                voice->penv = 0.0f;
            }
        }

        /* The pitch envelope's exponential is a library call, one per voice
         * per frame, for a value that moves with an envelope the ear cannot
         * hear stepping every eight frames. With no depth it is exactly
         * one and nothing is computed at all. */
        if (voice->pdepth != 0) {

            if ((g_frame_count & (EOS_PITCH_EG_CHUNK - 1u)) == 0u) {
                voice->pscale = eos_mod_pitch_scale(
                    (int32_t)((float)voice->pdepth * voice->penv));
            }

            pitch_scale = voice->pscale;
        }


        type1 = g_part[part].c_osc1;
        type2 = g_part[part].c_osc2;
        type3 = g_part[part].c_osc3;

        sample = 0.0f;

        /* Sampler: one read per frame, so the play position advances once. */
        if ((type1 == EOS_OSC_SAMPLE) &&
            eos_sample_bank_used(&g_samples, voice->sample_slot)) {

            bool looped = g_part[part].c_loop != 0u;

            /* A one shot stops at the end of its play range and stays there
             * until the next trigger; reading one frame past the end and
             * resetting the head would loop it for as long as the gate is
             * open. */
            if (looped ||
                (voice->sample_pos < (float)voice->sample_end)) {

                sample += eos_sample_bank_read_range(
                              &g_samples, voice->sample_slot, 0,
                              voice->sample_pos, voice->sample_start,
                              voice->sample_end, looped) *
                          g_part[part].c_level1;
                voice->sample_pos += voice->sample_inc;
            }
        }

        sample += _osc(type1, voice->phase1, g_part[part].c_shape1,
                       voice->phase2, g_part[part].c_fm1, voice, part) *
                  g_part[part].c_level1;

        sample += _osc(type2, voice->phase2, g_part[part].c_shape2,
                       voice->phase1, g_part[part].c_fm2, voice, part) *
                  g_part[part].c_level2;

        /* Oscillator 3 is the optional third voice: fixed shape, no FM. */
        sample += _osc(type3, voice->phase3, 0.5f, voice->phase1, 0.0f, voice,
                       part) *
                  g_part[part].c_level3;

        /* The glide factor starts at the previous note's ratio: below 1 for
         * a slide up, above 1 for a slide down, so it has to walk towards 1
         * from whichever side it is on. */
        if (voice->glide < 1.0f) {
            voice->glide += voice->glide_step;

            if (voice->glide > 1.0f) {
                voice->glide = 1.0f;
            }
        } else if (voice->glide > 1.0f) {
            voice->glide -= voice->glide_step;

            if (voice->glide < 1.0f) {
                voice->glide = 1.0f;
            }
        }

        voice->phase1 +=
            voice->inc1 * g_mod_pitch[part] * voice->glide * pitch_scale;
        voice->phase2 +=
            voice->inc2 * g_mod_pitch[part] * voice->glide * pitch_scale;
        voice->phase3 +=
            voice->inc3 * g_mod_pitch[part] * voice->glide * pitch_scale;

        sample *= g_mod_amp[part] * g_scene_gain[part];

        if (voice->phase1 >= 1.0f) {
            voice->phase1 -= 1.0f;
        }

        if (voice->phase2 >= 1.0f) {
            voice->phase2 -= 1.0f;
        }

        if (voice->phase3 >= 1.0f) {
            voice->phase3 -= 1.0f;
        }

        sample = _filter(voice, part, sample, fgain);

        bus[part] += sample * voice->env * voice->gain;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {
        bus[part] = eos_fx_insert_process(&g_insert[part], bus[part]);
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        float pan = g_part[part].c_pan;
        float gain = g_part[part].amp * g_volume;

        sum_l += bus[part] * gain * (1.0f - pan);
        sum_r += bus[part] * gain * pan;
    }

    eos_fx_master_process(&g_master_fx, &sum_l, &sum_r);

    /* Sixteen parts summing at once must not clip the codec. */
    *left = sum_l * 0.25f;
    *right = sum_r * 0.25f;
}

/*----- End of file --------------------------------------------------*/
