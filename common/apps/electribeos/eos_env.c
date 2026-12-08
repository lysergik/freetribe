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

----------------------------------------------------------------------*/

/**
 * @file    eos_env.c
 *
 * @brief   One filter coefficient per voice, from the part and its envelope.
 *
 * The envelope moves the cutoff by an even number of octaves, because a
 * sweep that is linear in hertz races through the top of the range and
 * barely moves at the bottom. For a state variable filter in its working
 * range the coefficient is close enough to proportional to the cutoff that
 * halving it drops about an octave.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>

#include "eos_env.h"

/*----- Macros -------------------------------------------------------*/

/* The floor only has to keep the coefficient positive when the envelope
 * drives it below zero; it must not reach into the knob's own range. The
 * lowest cutoff the parameter can ask for is 30 Hz, which is a coefficient
 * of about 0.004 at 48 kHz, so the floor sits well under that. At 0.02 the
 * bottom quarter of the cutoff range all produced the same filter. */
#define EOS_FILTER_GAIN_MIN 0.002f
#define EOS_FILTER_GAIN_MAX 1.4f

/* How far a full depth moves the cutoff at the end of the envelope, in
 * octaves, in either direction. */
#define EOS_FILTER_EG_OCTAVES 4.0f

/*----- Extern function implementations ------------------------------*/

float eos_env_filter_gain(float base, float amount, float env) {

    float gain;

    if (env < 0.0f) {
        env = 0.0f;
    }

    if (env > 1.0f) {
        env = 1.0f;
    }

    if (amount < -1.0f) {
        amount = -1.0f;
    }

    if (amount > 1.0f) {
        amount = 1.0f;
    }

    /* The sweep is even in octaves, not in the coefficient: a filter that
     * covers the same number of hertz per second races through the high end
     * and crawls at the low end, which is what made a closing sweep appear
     * to do all its work in the last fifth of the attack. Halving the
     * coefficient is close enough to dropping an octave for a state variable
     * filter in its working range. */
    gain = base * powf(2.0f, amount * env * EOS_FILTER_EG_OCTAVES);

    if (gain < EOS_FILTER_GAIN_MIN) {
        gain = EOS_FILTER_GAIN_MIN;
    }

    if (gain > EOS_FILTER_GAIN_MAX) {
        gain = EOS_FILTER_GAIN_MAX;
    }

    return gain;
}

/*----- End of file --------------------------------------------------*/
