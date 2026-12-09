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
 * @file    eos_dsp_osc.h
 *
 * @brief   The per-sample oscillator shapes, compiled into the render unit.
 *
 * `_osc` runs once per oscillator per voice per frame, so it is kept in the
 * same translation unit as the render loop. The table and its setup are in
 * `eos_dsp_osc.c`; this header only holds the shapes and the Karplus read.
 */

#ifndef EOS_DSP_OSC_H
#define EOS_DSP_OSC_H

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>

#include "eos_dsp.h"

/*----- Static function prototypes -----------------------------------*/

static float _karplus_read(const t_voice *voice, uint16_t pos, uint16_t len,
                           float frac, uint16_t back);

/*----- Static function implementations ------------------------------*/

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

/**
 * @brief   The shapes that need nothing but a phase and a shape control.
 *
 * FM, noise and Karplus are in `_osc_special`; this function stays small so
 * a part on an analog or wavetable oscillator pays as little as it did
 * before the special models grew their controls.
 */
static inline __attribute__((always_inline)) float
_osc_common(uint8_t type, float phase, float shape) {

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

    case EOS_OSC_PHASE_DIST:
        /* The phase is bent inside each cycle, so the note keeps its pitch
         * and the waveform gets sharper. Scaling the phase by a factor, as
         * this did, multiplies the frequency instead: half depth played the
         * note a twelfth up. */
        value = _sine(phase + (0.9f * shape * phase * (1.0f - phase)));
        break;

    case EOS_OSC_SAMPLE:
        /* Played once per frame from the render loop, so the position
         * advances once. */
    default:
        value = 0.0f;
        break;
    }

    return value;
}

/**
 * @brief   FM, noise and Karplus, which keep state or take a ratio.
 *
 * Keeping these out of `_osc_common` stops their state from staying live
 * across the call a common oscillator makes three times per voice per frame.
 */
static float _osc_special(uint8_t type, float phase, float shape,
                          float fm_phase, float fm_depth, float fm_ratio,
                          float noise_pitch, t_voice *voice, uint8_t slot) {

    float value = 0.0f;

    switch (type) {

    case EOS_OSC_FM:
        /* The phase offset is in cycles, so the radians of a classic FM
         * index are divided by two pi rather than multiplied back. The
         * ratio scales the modulator's phase, not its output. */
        value = _sine(phase + ((fm_depth * _sine(fm_phase * fm_ratio)) *
                               0.15915494f));
        break;

    case EOS_OSC_NOISE: {

        float white;
        float coeff;
        uint8_t hold = 1;

        /* PITCH below the middle holds the white source for up to eight
         * frames, which lowers the noise's centre; SHAPE is the one pole
         * colour, dark at zero and open white at full. */
        if (noise_pitch < 0.5f) {
            hold = (uint8_t)(1u + (uint8_t)((0.5f - noise_pitch) * 14.0f));
        }

        voice->noise_hold[slot]++;

        if (voice->noise_hold[slot] >= hold) {
            voice->noise[slot] ^= voice->noise[slot] << 13;
            voice->noise[slot] ^= voice->noise[slot] >> 17;
            voice->noise[slot] ^= voice->noise[slot] << 5;
            voice->noise_hold[slot] = 0;
        }

        white = ((float)(voice->noise[slot] >> 8) /
                 (float)0x00800000u) - 1.0f;
        coeff = shape;

        if (coeff < 0.01f) {
            coeff = 0.01f;
        }

        voice->noise_lp[slot] += (white - voice->noise_lp[slot]) * coeff;
        value = voice->noise_lp[slot];
        break;
    }

    case EOS_OSC_KARPLUS: {

        uint16_t len;
        uint16_t pos = voice->karplus_pos;
        float frac;
        float taps = voice->karplus_base;
        float first;
        float second;

        /* Karplus-Strong: averaging two neighbouring taps damps the top of
         * the string as the wave travels, so the pluck darkens and settles
         * on its pitch instead of staying a burst of noise. A three point
         * average is stronger, but it is applied once per sample and so
         * dozens of times per lap on a short string: at C6 it took so much
         * out of every pass that the note was gone in a few milliseconds.
         * Mixing in an excitation that is always zero left a line that
         * started empty empty for ever.
         *
         * The period is the note's taps, divided by the glide factor. A
         * slide changes the read distance over time, so the string follows
         * the same glide as the other oscillators. */
        if ((voice->glide > 0.01f) && (voice->glide != 1.0f)) {
            taps /= voice->glide;
        }

        if (taps > (float)(EOS_KARPLUS_TAPS - 3)) {
            taps = (float)(EOS_KARPLUS_TAPS - 3);
        }

        if (taps < 4.0f) {
            taps = 4.0f;
        }

        taps -= 0.5f;

        if (taps < 4.0f) {
            taps = 4.0f;
        }

        len = (uint16_t)taps;
        frac = taps - (float)len;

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

    return value;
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

/*----- End of file --------------------------------------------------*/

#endif /* EOS_DSP_OSC_H */
