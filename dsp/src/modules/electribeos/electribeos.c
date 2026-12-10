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
 * @brief   Blackfin render core: one stereo frame from the live pattern.
 *
 * This file holds the per frame path and nothing else. The module entry
 * points are in `eos_dsp_module.c`, the shared block sync and modulation in
 * `eos_dsp_clock.c`, the voices in `eos_dsp_voice.c`, the oscillators in
 * `eos_dsp_osc.h` and `eos_dsp_osc.c`, the parameters in `eos_dsp_params.c`
 * and the effects in `eos_dsp_fx.c`.
 *
 * The filter and envelope stages are compiled into this unit on purpose:
 * `eos_dsp_filter.h` and `eos_dsp_env.h` are inlined into the loop the
 * instruction counter measures, and a cross file call per voice per frame
 * would show in that count.
 *
 * The Blackfin build, its timing under the kernel and the codec are still
 * unverified.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>
#include <string.h>

#include "module.h"
#include "types.h"

#include "eos_dsp.h"
#include "eos_dsp_env.h"
#include "eos_dsp_filter.h"
#include "eos_dsp_osc.h"
#include "eos_dsp_tables.h"
#include "eos_env.h"
#include "eos_live.h"
#include "eos_shared.h"

/*----- Static variable definitions ----------------------------------*/

t_voice g_voice[EOS_VOICE_COUNT] __attribute__((section(".sdram")));
t_part g_part[EOS_PART_COUNT];
t_eos_playhead g_playhead;
volatile t_eos_shared *g_shared;

uint32_t g_frame_count;
uint32_t g_sample_rate = SAMPLERATE;
float g_volume = 0.8f;
uint8_t g_transport;
uint32_t g_last_step;
float g_mod_pitch[EOS_PART_COUNT];
float g_mod_amp[EOS_PART_COUNT];
float g_scene_gain[EOS_PART_COUNT];

t_eos_sample_bank g_samples;

/*----- Static function prototypes -----------------------------------*/

static volatile t_eos_shared *_shared(void);
static void _apply_live(void);
static void _render(float *left, float *right);

/*----- Extern function implementations ------------------------------*/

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
        eos_dsp_sync_shared();
    }

    if (g_transport != 0) {

        /* Locks belong to the first frame of their step, before the step's
         * notes start, so a voice is born with the locked cutoff rather than
         * with the previous step's value. A seek is the one case where the
         * step about to begin is not the one already in the playhead. */
        if (!g_playhead.begun) {

            g_last_step = g_playhead.seek_pending ? g_playhead.seek_step
                                                  : g_playhead.step;
            eos_dsp_apply_locks(g_last_step);
        }

        eos_playhead_advance(&g_playhead, 1, eos_dsp_trigger, 0);
    }

    _apply_live();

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

/*----- Static function implementations ------------------------------*/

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

            slot = eos_dsp_alloc_voice(entries[i].part, entries[i].note);

            if (slot < 0) {
                continue;
            }

            eos_dsp_voice_start(&g_voice[slot], entries[i].part,
                                entries[i].note, entries[i].vel, 0,
                                g_playhead.state != 0 ? g_playhead.state->step
                                                      : 0u,
                                0);
            continue;
        }

        for (v = 0; v < EOS_VOICE_COUNT; v++) {

            if ((g_voice[v].active != 0) &&
                (g_voice[v].part == entries[i].part) &&
                (g_voice[v].note == entries[i].note)) {
                eos_dsp_voice_release(&g_voice[v]);
            }
        }
    }
}

static volatile t_eos_shared *_shared(void) {

    if (g_shared == 0) {
        g_shared = eos_shared_dsp();
    }

    return g_shared;
}

volatile t_eos_shared *eos_dsp_shared_block(void) {

    return _shared();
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

        /* One part pointer and one special-model mask for the whole frame:
         * the three slots read them, and at -O1 a repeated g_part[part] is
         * a reload each time. */
        t_part *p = &g_part[part];
        uint8_t special = p->c_special;

        EOS_ENV_AMP_STAGE(voice);

        if (voice->gate_frames > 0) {
            voice->gate_frames--;
            if (voice->gate_frames == 0) {
                eos_dsp_voice_release(voice);
            }
        }

        EOS_ENV_FILTER_STAGE(voice);
        EOS_ENV_FILTER_GAIN(voice, part);

        fgain = voice->fgain;

        EOS_ENV_PITCH_STAGE(voice);
        EOS_ENV_PITCH_SCALE(voice, pitch_scale);


        type1 = p->c_osc1;
        type2 = p->c_osc2;
        type3 = p->c_osc3;

        sample = 0.0f;

        /* Sampler: one read per frame, and the read advances the head. */
        if (type1 == EOS_OSC_SAMPLE) {

            /* A registry update rebuilds the bank and hands the old PCM
             * back to whoever owns the arena, so a head prepared before it
             * would point at the wrong frames: stop this voice's sample
             * rather than play them, until the next trigger. */
            if (voice->sample_epoch != g_samples.epoch) {
                voice->sample.ready = 0;
            }

            /* A one shot stops at the end of its play range and stays there
             * until the next trigger; the head knows which it is, because
             * LOOP is read when the note starts like START, END and TUNE. */
            sample += eos_sample_head_next(&voice->sample) * p->c_level1;
        }

        /* The default patch: two analog-family slots and a special third.
         * Its own path avoids the switch, which costs more on this shape
         * than the straight line of calls. */
        if (special == 0x04u) {
            sample += _osc_common(type1, voice->phase1, p->c_shape1) *
                      p->c_level1;
            sample += _osc_common(type2, voice->phase2, p->c_shape2) *
                      p->c_level2;
            sample += _osc_special(type3, voice->phase3, 0.5f,
                                   voice->phase1, 0.0f, 1.0f,
                                   p->c_pitch3, voice, 2u) * p->c_level3;
        } else {

        /* Every other combination: the mask has eight states, and a switch
         * jumps straight to the mix instead of testing each bit again for
         * every voice. The special calls are the same ones the per bit
         * tests made. */
        switch (special & 0x07u) {

        case 0x00u:
            sample += _osc_common(type1, voice->phase1, p->c_shape1) *
                      p->c_level1;
            sample += _osc_common(type2, voice->phase2, p->c_shape2) *
                      p->c_level2;
            sample += _osc_common(type3, voice->phase3, 0.5f) *
                      p->c_level3;
            break;

        case 0x01u:
            sample += _osc_special(type1, voice->phase1, p->c_shape1,
                                   voice->phase2, p->c_fm1, p->c_fm_ratio1,
                                   p->c_pitch1, voice, 0u) * p->c_level1;
            sample += _osc_common(type2, voice->phase2, p->c_shape2) *
                      p->c_level2;
            sample += _osc_common(type3, voice->phase3, 0.5f) *
                      p->c_level3;
            break;

        case 0x02u:
            sample += _osc_common(type1, voice->phase1, p->c_shape1) *
                      p->c_level1;
            sample += _osc_special(type2, voice->phase2, p->c_shape2,
                                   voice->phase1, p->c_fm2, p->c_fm_ratio2,
                                   p->c_pitch2, voice, 1u) * p->c_level2;
            sample += _osc_common(type3, voice->phase3, 0.5f) *
                      p->c_level3;
            break;

        case 0x03u:
            sample += _osc_special(type1, voice->phase1, p->c_shape1,
                                   voice->phase2, p->c_fm1, p->c_fm_ratio1,
                                   p->c_pitch1, voice, 0u) * p->c_level1;
            sample += _osc_special(type2, voice->phase2, p->c_shape2,
                                   voice->phase1, p->c_fm2, p->c_fm_ratio2,
                                   p->c_pitch2, voice, 1u) * p->c_level2;
            sample += _osc_common(type3, voice->phase3, 0.5f) *
                      p->c_level3;
            break;

        case 0x04u:
            sample += _osc_common(type1, voice->phase1, p->c_shape1) *
                      p->c_level1;
            sample += _osc_common(type2, voice->phase2, p->c_shape2) *
                      p->c_level2;
            sample += _osc_special(type3, voice->phase3, 0.5f,
                                   voice->phase1, 0.0f, 1.0f,
                                   p->c_pitch3, voice, 2u) * p->c_level3;
            break;

        case 0x05u:
            sample += _osc_special(type1, voice->phase1, p->c_shape1,
                                   voice->phase2, p->c_fm1, p->c_fm_ratio1,
                                   p->c_pitch1, voice, 0u) * p->c_level1;
            sample += _osc_common(type2, voice->phase2, p->c_shape2) *
                      p->c_level2;
            sample += _osc_special(type3, voice->phase3, 0.5f,
                                   voice->phase1, 0.0f, 1.0f,
                                   p->c_pitch3, voice, 2u) * p->c_level3;
            break;

        case 0x06u:
            sample += _osc_common(type1, voice->phase1, p->c_shape1) *
                      p->c_level1;
            sample += _osc_special(type2, voice->phase2, p->c_shape2,
                                   voice->phase1, p->c_fm2, p->c_fm_ratio2,
                                   p->c_pitch2, voice, 1u) * p->c_level2;
            sample += _osc_special(type3, voice->phase3, 0.5f,
                                   voice->phase1, 0.0f, 1.0f,
                                   p->c_pitch3, voice, 2u) * p->c_level3;
            break;

        default:
            sample += _osc_special(type1, voice->phase1, p->c_shape1,
                                   voice->phase2, p->c_fm1, p->c_fm_ratio1,
                                   p->c_pitch1, voice, 0u) * p->c_level1;
            sample += _osc_special(type2, voice->phase2, p->c_shape2,
                                   voice->phase1, p->c_fm2, p->c_fm_ratio2,
                                   p->c_pitch2, voice, 1u) * p->c_level2;
            sample += _osc_special(type3, voice->phase3, 0.5f,
                                   voice->phase1, 0.0f, 1.0f,
                                   p->c_pitch3, voice, 2u) * p->c_level3;
            break;
        }

        }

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

eos_env_voice_done:
        ;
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
