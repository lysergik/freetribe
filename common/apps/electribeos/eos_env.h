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
 * @file    eos_env.h
 *
 * @brief   Envelope maths shared by the filter and pitch modulators.
 */

#ifndef EOS_ENV_H
#define EOS_ENV_H

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Filter cutoff coefficient with an envelope applied.
 *
 * @param[in]   base    Coefficient for the unmodulated cutoff.
 * @param[in]   amount  -1..1, negative closes the filter, positive opens it.
 * @param[in]   env     Envelope value, 0..1.
 */
float eos_env_filter_gain(float base, float amount, float env);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_ENV_H */
