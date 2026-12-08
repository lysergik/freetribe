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
 * @file    eos_sat.c
 *
 * @brief   Saturation curves for filters, without a library call.
 *
 * The ladder filter saturates once per voice per sample, and the library
 * tanh cost 500 thousand instructions a block at 32 voices, an eighth of the
 * whole block, for a curve whose input never leaves plus or minus two and a
 * half. This is that curve as an odd polynomial instead.
 *
 * The coefficients come from test/fit_ladder_sat.py, which fits tanh on
 * 0..EOS_SAT_RANGE by reweighted least squares and refuses to print a fit
 * that misses EOS_SAT_BOUND. test_dsp.c pins this function to the same bound,
 * so changing a coefficient without regenerating it fails the suite.
 *
 * The curve is not exactly tanh past the range: the input is clamped, so the
 * output is held at tanh(2.5) = 0.9868 instead of going on to one. That is
 * the trade for a saturator that costs nothing and cannot run away.
 */

/*----- Includes -----------------------------------------------------*/

#include "eos_sat.h"

/*----- Extern function implementations ------------------------------*/

float eos_ladder_sat(float x) {

    float u;

    if (x > EOS_SAT_RANGE) {
        x = EOS_SAT_RANGE;
    } else if (x < -EOS_SAT_RANGE) {
        x = -EOS_SAT_RANGE;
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

/*----- End of file --------------------------------------------------*/
