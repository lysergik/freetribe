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
 * @file    eos_fx.h
 *
 * @brief   Effect registry: names and parameter labels for 16 effect types.
 *
 * Time based effects run on the master bus on the DSP; the cheap shaping
 * effects are available per part as insert effects. The UI needs names, so
 * they live here rather than on the DSP.
 */

#ifndef EOS_FX_H
#define EOS_FX_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

/** The bypass entry plus the six shaping models offered per part. */
#define EOS_FX_INSERT_COUNT 7
#define EOS_FX_INSERT_INVALID 0xffu

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const char *name;
    const char *param[3];
    uint8_t is_time_based; ///< Only offered on the master bus.
} t_eos_fx_info;

/*----- Extern function prototypes -----------------------------------*/

const t_eos_fx_info *eos_fx_info(uint8_t type);
const char *eos_fx_name(uint8_t type);
const char *eos_fx_param_name(uint8_t type, uint8_t index);
bool eos_fx_is_time_based(uint8_t type);
uint8_t eos_fx_count(void);

uint8_t eos_fx_insert_count(void);
uint8_t eos_fx_insert_type(uint8_t slot);
uint8_t eos_fx_insert_slot(uint8_t type);
bool eos_fx_is_insert(uint8_t type);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_FX_H */
