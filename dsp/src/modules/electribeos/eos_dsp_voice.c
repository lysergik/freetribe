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
 * @file    eos_dsp_voice.c
 *
 * @brief   The life of a voice: allocation, start, release and step values.
 *
 * These functions run on a note or a step, not per sample. The render loop
 * calls the release and the oscillator directly, so this file stays off the
 * per frame path.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "eos_dsp.h"
#include "eos_dsp_tables.h"
#include "eos_glide.h"
#include "eos_mod.h"

/*----- Static variable definitions ----------------------------------*/

uint32_t g_voice_age;

/*----- Static function prototypes -----------------------------------*/

static void _karplus_excite(t_voice *voice, uint16_t len);

/*----- Extern function implementations ------------------------------*/

int16_t eos_dsp_part_step_value(uint8_t part) {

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

void eos_dsp_trigger(void *ctx, uint8_t part, uint8_t step, uint8_t note,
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
        int16_t slot = eos_dsp_alloc_voice(part, note);

        if (slot < 0) {
            return;
        }

        voice = &g_voice[slot];
    }

    eos_dsp_voice_start(voice, part, note, vel, gate_frames, step, instance);

    /* SLIDE steps start at the previous note and glide up or down. */
    if ((flags & EOS_DSP_STEP_SLIDE) != 0) {

        uint32_t glide_ms = 1u +
                            (uint32_t)(eos_dsp_param_norm(part, EOS_P_GLIDE) *
                                       500.0f);
        uint32_t frames =
            (glide_ms * (uint32_t)g_sample_rate) / 1000u;

        if (g_part[part].have_last && (g_part[part].last_note != note)) {
            int16_t pitch = (int16_t)g_part[part].param[EOS_P_OSC1_PITCH] -
                            (EOS_PARAM_MAX / 2);
            int16_t detune = (int16_t)g_part[part].param[EOS_P_OSC1_DETUNE] -
                             (EOS_PARAM_MAX / 2);
            float from_hz =
                eos_dsp_note_hz(g_part[part].last_note, pitch, detune);
            float from_taps = (float)g_sample_rate / from_hz;

            voice->glide = eos_glide_ratio(g_part[part].last_note, note);
            voice->glide_step = eos_glide_increment(frames);

            if (from_taps > (float)(EOS_KARPLUS_TAPS - 3)) {
                from_taps = (float)(EOS_KARPLUS_TAPS - 3);
            }

            if (from_taps < 4.0f) {
                from_taps = 4.0f;
            }

            from_taps -= 0.5f;

            if (from_taps < 4.0f) {
                from_taps = 4.0f;
            }

            voice->karplus_period = from_taps;
            voice->karplus_step =
                (voice->karplus_target - from_taps) / (float)frames;

            /* The line was excited at the new note's length. Pluck it again
             * at the old one so the slide starts on the previous pitch. */
            voice->karplus_len = (uint16_t)from_taps;
            voice->karplus_frac = from_taps - (float)voice->karplus_len;
            _karplus_excite(voice, voice->karplus_len);
        }
    }

    g_part[part].last_note = note;
    g_part[part].have_last = 1;
}

int16_t eos_dsp_alloc_voice(uint8_t part, uint8_t note) {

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

void eos_dsp_voice_start(t_voice *voice, uint8_t part, uint8_t note,
                         uint8_t vel, uint32_t gate_frames, uint32_t step,
                         uint8_t instance) {

    float attack_ms;
    float decay_ms;
    float release_ms;
    float sr = (float)g_sample_rate;
    int16_t osc1_pitch = (int16_t)g_part[part].param[EOS_P_OSC1_PITCH] -
                         (EOS_PARAM_MAX / 2);
    int16_t osc1_detune = (int16_t)g_part[part].param[EOS_P_OSC1_DETUNE] -
                          (EOS_PARAM_MAX / 2);

    memset(voice->karplus, 0, sizeof(voice->karplus));

    /* The string is as long as the note's period, whole taps and the
     * fraction between them, so it plays the note that asked for it rather
     * than the nearest whole sample. The line holds 512 taps, which reaches
     * down to about F sharp 2; anything below that is clamped. */
    {
        float taps = sr / eos_dsp_note_hz(note, osc1_pitch, osc1_detune);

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
        voice->karplus_period = taps;
        voice->karplus_target = taps;
        voice->karplus_step = 0.0f;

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
    _karplus_excite(voice, voice->karplus_len);

    voice->active = 1;
    voice->part = part;
    voice->note = note;
    voice->stage = ENV_ATTACK;
    voice->age = ++g_voice_age;
    voice->gate_frames = gate_frames;
    voice->env = 0.0f;
    voice->low = 0.0f;
    voice->band = 0.0f;
    voice->noise_lp = 0.0f;
    voice->karplus_pos = 0;
    voice->gain = (float)vel / 127.0f;

    uint8_t slot = (uint8_t)g_part[part].param[EOS_P_SAMPLE_SLOT];

    voice->sample.ready = 0;
    voice->sample_epoch = g_samples.epoch;

    if ((slot < EOS_SAMPLE_BANK_SLOTS) && g_samples.slot[slot].used) {

        const t_eos_sample_slot *entry = &g_samples.slot[slot];
        float start = eos_dsp_param_norm(part, EOS_P_SAMPLE_START);
        float tune = ((float)g_part[part].param[EOS_P_SAMPLE_TUNE] -
                      ((float)EOS_PARAM_MAX * 0.5f)) /
                     (float)EOS_PARAM_MAX;
        float position = start * (float)entry->frames;
        uint32_t first = (uint32_t)position;

        /* One output frame advances the read head by the interval from the
         * sample's root note, scaled by the rate the sample was recorded at
         * against the rate this engine runs at. Dividing by the sample rate
         * alone would crawl at a few samples a second. */
        float step = (eos_dsp_note_hz(note, 0, 0) /
                      eos_dsp_note_hz((entry->root != 0) ? entry->root : 60,
                                      0, 0)) *
                     ((float)entry->rate / sr) * (1.0f + tune);

        /* SAMPLE_END trims the tail; the play range is start..end. */
        uint32_t last = first +
                        (uint32_t)(eos_dsp_param_norm(part, EOS_P_SAMPLE_END) *
                                   (float)(entry->frames - first));

        if (last < (first + 32u)) {
            last = first + 32u;
        }

        if (last > entry->frames) {
            last = entry->frames;
        }

        /* Everything that does not change while the note sounds is decided
         * here: the per frame path is a load, an interpolate and an add. */
        eos_sample_bank_prepare(&g_samples, slot, 0, first, last,
                                (uint64_t)(position *
                                           (float)EOS_SAMPLE_FRAC_ONE),
                                (uint64_t)(step *
                                           (float)EOS_SAMPLE_FRAC_ONE),
                                g_part[part].c_loop != 0u, &voice->sample);
    }

    voice->phase1 = eos_dsp_param_norm(part, EOS_P_OSC1_PHASE);
    voice->phase2 = 0.25f;
    voice->phase3 = 0.5f;
    voice->glide = 1.0f;
    voice->glide_step = 1.0f;

    /* Filter envelope: same four stages, its own times. */
    {
        float fatk_ms = 1.0f + (eos_dsp_param_norm(part, EOS_P_FILTER_ATTACK) *
                                4000.0f);
        float fdec_ms = 1.0f + (eos_dsp_param_norm(part, EOS_P_FILTER_DECAY) *
                                4000.0f);
        float frel_ms = 1.0f +
                        (eos_dsp_param_norm(part, EOS_P_FILTER_RELEASE) *
                         4000.0f);

        voice->fenv = 0.0f;
        voice->fstage = ENV_ATTACK;
        voice->fgain = g_part[part].cutoff_g;
        voice->fsus = eos_dsp_param_norm(part, EOS_P_FILTER_SUSTAIN);
        voice->fatk = 1.0f / ((fatk_ms / 1000.0f) * sr);
        voice->fdec = (1.0f - voice->fsus) /
                      ((fdec_ms / 1000.0f) * sr);
        voice->frel = voice->fsus / ((frel_ms / 1000.0f) * sr);
        voice->famount =
            (eos_dsp_param_norm(part, EOS_P_FILTER_EG_AMOUNT) * 2.0f) - 1.0f;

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
        float patk_ms = 1.0f + (eos_dsp_param_norm(part, EOS_P_PITCH_ATTACK) *
                                4000.0f);
        float pdec_ms = 1.0f + (eos_dsp_param_norm(part, EOS_P_PITCH_DECAY) *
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

    voice->inc1 = eos_dsp_note_hz(note, osc1_pitch, osc1_detune) / sr;

    voice->inc2 = eos_dsp_note_hz(
                      note,
                      (int16_t)g_part[part].param[EOS_P_OSC2_PITCH] -
                          (EOS_PARAM_MAX / 2),
                      (int16_t)g_part[part].param[EOS_P_OSC2_DETUNE] -
                          (EOS_PARAM_MAX / 2)) /
                  sr;

    {
        int16_t osc3_note = (int16_t)note;
        uint8_t mode = (uint8_t)g_part[part].param[EOS_P_OSC3_MODE];

        if (mode == 1u) {
            osc3_note -= 12;
        } else if (mode == 2u) {
            osc3_note += 7;
        }

        if (osc3_note < 0) {
            osc3_note = 0;
        } else if (osc3_note > 127) {
            osc3_note = 127;
        }

        voice->inc3 = eos_dsp_note_hz(
                          (uint8_t)osc3_note,
                          (int16_t)g_part[part].param[EOS_P_OSC3_PITCH] -
                              (EOS_PARAM_MAX / 2),
                          (int16_t)g_part[part].param[EOS_P_OSC3_DETUNE] -
                              (EOS_PARAM_MAX / 2)) /
                      sr;
    }

    /* Velocity and key track are per voice, so they are folded in once
     * here rather than in the control rate modulation loop. */
    {
        const t_eos_mod_matrix *mod =
            (const t_eos_mod_matrix *)&eos_dsp_shared_block()->mods.part[part];
        int16_t sources[EOS_SRC_COUNT];
        float pitch_scale;

        memset(sources, 0, sizeof(sources));

        sources[EOS_SRC_VELOCITY] = eos_mod_velocity_source(vel);
        sources[EOS_SRC_KEYTRACK] = eos_mod_keytrack_source(note);
        sources[EOS_SRC_STEP_VALUE] = eos_dsp_part_step_value(part);
        sources[EOS_SRC_STEP_RANDOM] =
            eos_mod_step_random_source(step, part, instance);

        voice->gain *=
            eos_mod_amp_gain(eos_mod_sum(mod, sources, EOS_P_AMP_LEVEL));

        pitch_scale =
            eos_dsp_pitch_scale(eos_mod_sum(mod, sources, EOS_P_OSC1_PITCH));

        voice->inc1 *= pitch_scale;
        voice->inc2 *= pitch_scale;
        voice->inc3 *= pitch_scale;
    }

    attack_ms = 1.0f + (eos_dsp_param_norm(part, EOS_P_AMP_ATTACK) * 4000.0f);
    decay_ms = 1.0f + (eos_dsp_param_norm(part, EOS_P_AMP_DECAY) * 4000.0f);
    release_ms =
        1.0f + (eos_dsp_param_norm(part, EOS_P_AMP_RELEASE) * 4000.0f);

    voice->sustain = eos_dsp_param_norm(part, EOS_P_AMP_SUSTAIN);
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

/** Fill one period of the delay line with noise at a given length. */
static void _karplus_excite(t_voice *voice, uint16_t len) {

    uint32_t i;

    for (i = 0; i < len; i++) {
        voice->noise ^= voice->noise << 13;
        voice->noise ^= voice->noise >> 17;
        voice->noise ^= voice->noise << 5;

        voice->karplus[(EOS_KARPLUS_TAPS - len + i) % EOS_KARPLUS_TAPS] =
            ((float)(voice->noise >> 8) / (float)0x00800000u) - 1.0f;
    }
}

void eos_dsp_voice_release(t_voice *voice) {

    if (voice->stage != ENV_RELEASE) {
        voice->stage = ENV_RELEASE;
        voice->fstage = ENV_RELEASE;
        voice->release_step = voice->env / (0.1f * (float)g_sample_rate);

        if (voice->release_step < 1.0e-7f) {
            voice->release_step = 1.0e-7f;
        }
    }
}

/*----- End of file --------------------------------------------------*/
