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
 * A coefficient is roughly proportional to cutoff, so scaling it by up to
 * 4x with the envelope is a little over two octaves of sweep, which is the
 * useful range for a filter envelope.
 */

/*----- Includes -----------------------------------------------------*/

#include "eos_env.h"

/*----- Macros -------------------------------------------------------*/

/* The floor only has to keep the coefficient positive when the envelope
 * drives it below zero; it must not reach into the knob's own range. The
 * lowest cutoff the parameter can ask for is 30 Hz, which is a coefficient
 * of about 0.004 at 48 kHz, so the floor sits well under that. At 0.02 the
 * bottom quarter of the cutoff range all produced the same filter. */
#define EOS_FILTER_GAIN_MIN 0.002f
#define EOS_FILTER_GAIN_MAX 1.4f

/*----- Extern function implementations ------------------------------*/

float eos_env_filter_gain(float base, float amount, float env) {

    float gain;
    float scale;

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

    /* The depth is linear in the coefficient and a coefficient cannot go
     * below zero, so a negative amount has to reach zero at the end of the
     * envelope, not a third of the way in: with the same three times scale
     * in both directions a closing sweep spent itself in the first third of
     * the attack and then sat still. A positive amount has room to overshoot
     * and opens the filter by up to four times. */
    scale = (amount < 0.0f) ? 1.0f : 3.0f;

    gain = base * (1.0f + (scale * amount * env));

    if (gain < EOS_FILTER_GAIN_MIN) {
        gain = EOS_FILTER_GAIN_MIN;
    }

    if (gain > EOS_FILTER_GAIN_MAX) {
        gain = EOS_FILTER_GAIN_MAX;
    }

    return gain;
}

/*----- End of file --------------------------------------------------*/
