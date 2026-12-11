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
 * One table describes every part parameter: name, range, default, the
 * capabilities the engine needs (modulatable, enumerated, bipolar), the knob
 * page that edits it and its MIDI map. The knob pages, the lock gate and the
 * CC and NRPN lookups all read this table, so a parameter has one record.
 *
 * NRPN follows the manual: 16 pages of 16 addresses, page in the MSB and the
 * parameter's position on that page in the LSB. The position is its index in
 * this table, so an address cannot drift from the record.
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
#define EOS_PFLAG_LEVEL 0x20 ///< The fixed last knob on every page.

/* Sound pages and their eleven knobs. The registry owns the numbers so the
 * table and the screen shell cannot disagree. */
#define EOS_PARAM_PAGE_SOUND 0
#define EOS_PARAM_PAGE_OSC1 1
#define EOS_PARAM_PAGE_OSC2 2
#define EOS_PARAM_PAGE_ENVELOPES 3
#define EOS_PARAM_PAGE_MOD 4
#define EOS_PARAM_PAGE_SAMPLER 5
#define EOS_PARAM_PAGE_COUNT 6
#define EOS_PARAM_KNOB_COUNT 11
#define EOS_PARAM_NO_PAGE 0xffu
#define EOS_PARAM_NO_KNOB 0xffu

/* MIDI map. A record without a CC says so; every record has an NRPN. */
#define EOS_PARAM_NO_CC 0xffu
#define EOS_PARAM_NONE 0xffffu
#define EOS_PARAM_NRPN_PAGES 16u
#define EOS_PARAM_NRPN_PER_PAGE 16u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const char *name;
    uint16_t min;
    uint16_t max;
    uint16_t def;
    uint8_t flags;
    uint8_t page; ///< EOS_PARAM_PAGE_*, or EOS_PARAM_NO_PAGE.
    uint8_t knob; ///< 0..EOS_PARAM_KNOB_COUNT-1, or EOS_PARAM_NO_KNOB.
    uint8_t cc;   ///< MIDI CC number, or EOS_PARAM_NO_CC.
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

/** MIDI CC assigned to a parameter, or EOS_PARAM_NO_CC. */
uint8_t eos_param_cc(uint16_t index);

/** Parameter for a CC, or EOS_PARAM_NONE when the map has no such entry. */
uint16_t eos_param_by_cc(uint8_t cc);

/** NRPN page (MSB) and parameter index on that page (LSB). */
uint8_t eos_param_nrpn_msb(uint16_t index);
uint8_t eos_param_nrpn_lsb(uint16_t index);

/** Parameter for an NRPN address, or EOS_PARAM_NONE. */
uint16_t eos_param_by_nrpn(uint8_t msb, uint8_t lsb);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PARAM_H */
