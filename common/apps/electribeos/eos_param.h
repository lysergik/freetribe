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
 * @file    eos_param.h
 *
 * @brief   Parameter metadata and value scaling.
 *
 * One table describes every part parameter: name, range, default and the
 * capabilities the engine needs (modulatable, enumerated, bipolar).
 */

#ifndef EOS_PARAM_H
#define EOS_PARAM_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_PFLAG_BIPOLAR 0x01 ///< Centre value means zero.
#define EOS_PFLAG_ENUM 0x02    ///< Index into a named list.
#define EOS_PFLAG_MOD 0x04     ///< Valid modulation destination.
#define EOS_PFLAG_LOCK 0x08    ///< Can be parameter locked per step.
#define EOS_PFLAG_DISCRETE 0x10

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const char *name;
    uint16_t min;
    uint16_t max;
    uint16_t def;
    uint8_t flags;
} t_eos_param_info;

/*----- Extern function prototypes -----------------------------------*/

const t_eos_param_info *eos_param_info(uint16_t index);
uint16_t eos_param_count(void);
uint16_t eos_param_clamp(uint16_t index, int32_t value);
uint16_t eos_param_default(uint16_t index);
bool eos_param_is_mod(uint16_t index);
bool eos_param_is_bipolar(uint16_t index);

const char *eos_param_value_name(uint16_t index, uint16_t value);

uint16_t eos_param_knob_to_value(uint16_t index, uint8_t knob);
uint8_t eos_param_value_to_knob(uint16_t index, uint16_t value);
uint16_t eos_param_step(uint16_t index, uint16_t value, int8_t delta);

const char *eos_param_name(uint16_t index);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PARAM_H */
