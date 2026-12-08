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
 * @file    eos_sat.h
 *
 * @brief   Saturation curves for filters, without a library call.
 */

#ifndef EOS_SAT_H
#define EOS_SAT_H

/*----- Macros -------------------------------------------------------*/

#define EOS_SAT_RANGE 2.5f  ///< Input beyond this is clamped.
#define EOS_SAT_BOUND 2.2e-4 ///< Worst error against tanh inside the range.

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   tanh for a saturator, near enough, in nineteen instructions.
 *
 * Within EOS_SAT_RANGE the result is within EOS_SAT_BOUND of tanh; past it
 * the input is clamped, so the output is bounded by tanh(EOS_SAT_RANGE),
 * 0.9868, rather than approaching one.
 *
 * @param[in]   x   Input, any value.
 *
 * @return      tanh(x), to within EOS_SAT_BOUND inside the range.
 */
float eos_ladder_sat(float x);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SAT_H */
