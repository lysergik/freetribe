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
 * @file    eos_midi.c
 *
 * @brief   Transport-independent MIDI CC, NRPN, program and realtime input.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_midi.h"
#include "eos_param.h"

/*----- Macros -------------------------------------------------------*/

#define STATUS_MASK 0xf0u
#define CHANNEL_MASK 0x0fu
#define STATUS_CONTROL_CHANGE 0xb0u
#define STATUS_PROGRAM_CHANGE 0xc0u
#define STATUS_SYSTEM 0xf0u
#define STATUS_REALTIME 0xf8u
#define STATUS_CLOCK 0xf8u
#define STATUS_START 0xfau
#define STATUS_CONTINUE 0xfbu
#define STATUS_STOP 0xfcu
#define STATUS_RESET 0xffu

#define CC_BANK_SELECT 0u
#define CC_DATA_MSB 6u
#define CC_DATA_LSB 38u
#define CC_NRPN_LSB 98u
#define CC_NRPN_MSB 99u
#define CC_RPN_LSB 100u
#define CC_RPN_MSB 101u

#define CC_MAX 127u
#define NRPN_MAX 16383u

/*----- Static function prototypes -----------------------------------*/

static void _clear_message(t_eos_midi_input *input);
static void _clear_nrpn(t_eos_midi_input *input);
static uint8_t _data_count(uint8_t status);
static uint16_t _scale(uint16_t param, uint32_t value, uint32_t maximum);
static bool _apply(t_eos_midi_input *input, uint16_t param, uint16_t value);
static bool _apply_nrpn(t_eos_midi_input *input);
static bool _control_change(t_eos_midi_input *input, uint8_t cc,
                            uint8_t value);

/*----- Extern function implementations ------------------------------*/

void eos_midi_init(t_eos_midi_input *input, t_eos_part_patch *target,
                   uint8_t channel) {

    if (input == NULL) {
        return;
    }

    memset(input, 0, sizeof(*input));
    input->target = target;
    input->channel = (uint8_t)(channel & CHANNEL_MASK);
}

void eos_midi_set_change(t_eos_midi_input *input, t_eos_midi_change change,
                         void *ctx) {

    if (input == NULL) {
        return;
    }

    input->change = change;
    input->change_ctx = ctx;
}

void eos_midi_set_program(t_eos_midi_input *input, t_eos_midi_program program,
                          void *ctx) {

    if (input == NULL) {
        return;
    }

    input->program = program;
    input->program_ctx = ctx;
}

void eos_midi_set_realtime(t_eos_midi_input *input,
                           t_eos_midi_realtime realtime, void *ctx) {

    if (input == NULL) {
        return;
    }

    input->realtime = realtime;
    input->realtime_ctx = ctx;
}

void eos_midi_set_channel(t_eos_midi_input *input, uint8_t channel) {

    if (input == NULL) {
        return;
    }

    input->channel = (uint8_t)(channel & CHANNEL_MASK);
}

bool eos_midi_receive(t_eos_midi_input *input, uint8_t byte) {

    uint8_t status;
    uint8_t data1;
    uint8_t data2;

    if (input == NULL) {
        return false;
    }

    /* A reset clears the message and the NRPN selection. The other realtime
     * messages may appear between any two bytes and must not disturb them. */
    if (byte == STATUS_RESET) {
        _clear_message(input);
        _clear_nrpn(input);
        return false;
    }

    if (byte >= STATUS_REALTIME) {
        if ((input->realtime != NULL) &&
            ((byte == STATUS_CLOCK) || (byte == STATUS_START) ||
             (byte == STATUS_CONTINUE) || (byte == STATUS_STOP))) {
            input->realtime(input->realtime_ctx, byte);
        }
        return false;
    }

    if (byte >= STATUS_SYSTEM) {
        _clear_message(input);
        return false;
    }

    if ((byte & 0x80u) != 0u) {
        input->running_status = byte;
        input->need = _data_count(byte);
        input->count = 0u;
        return false;
    }

    if ((input->running_status == 0u) || (input->need == 0u) ||
        (input->count >= input->need)) {
        return false;
    }

    input->data[input->count] = byte;
    input->count++;

    if (input->count < input->need) {
        return false;
    }

    status = input->running_status;
    data1 = input->data[0];
    data2 = input->data[1];
    input->count = 0u;

    if ((status & STATUS_MASK) == STATUS_PROGRAM_CHANGE) {
        (void)eos_midi_receive_program(input, status & CHANNEL_MASK, data1);
        return false;
    }

    if ((status & STATUS_MASK) != STATUS_CONTROL_CHANGE) {
        return false;
    }

    return eos_midi_receive_cc(input, status & CHANNEL_MASK, data1, data2);
}

bool eos_midi_receive_cc(t_eos_midi_input *input, uint8_t channel, uint8_t cc,
                         uint8_t value) {

    if (input == NULL) {
        return false;
    }

    if ((channel & CHANNEL_MASK) != input->channel) {
        return false;
    }

    return _control_change(input, (uint8_t)(cc & 0x7fu),
                           (uint8_t)(value & 0x7fu));
}

bool eos_midi_receive_program(t_eos_midi_input *input, uint8_t channel,
                              uint8_t program) {

    if (input == NULL) {
        return false;
    }

    if ((channel & CHANNEL_MASK) != input->channel) {
        return false;
    }

    if (input->program != NULL) {
        input->program(input->program_ctx, (uint8_t)(channel & CHANNEL_MASK),
                       (uint8_t)(program & 0x7fu), input->bank);
    }

    return true;
}

/*----- Static function implementations ------------------------------*/

static void _clear_message(t_eos_midi_input *input) {

    input->running_status = 0u;
    input->count = 0u;
    input->need = 0u;
}

static void _clear_nrpn(t_eos_midi_input *input) {

    input->nrpn_msb = 0u;
    input->nrpn_lsb = 0u;
    input->nrpn_value_msb = 0u;
    input->nrpn_value_lsb = 0u;
    input->nrpn_msb_seen = false;
    input->nrpn_lsb_seen = false;
    input->nrpn_ready = false;
}

static uint8_t _data_count(uint8_t status) {

    switch (status & STATUS_MASK) {

    case 0xc0u: /* Program change */
    case 0xd0u: /* Channel pressure */
        return 1u;

    case 0x80u: /* Note off */
    case 0x90u: /* Note on */
    case 0xa0u: /* Polyphonic pressure */
    case 0xb0u: /* Control change */
    case 0xe0u: /* Pitch bend */
        return 2u;

    default:
        return 0u;
    }
}

static uint16_t _scale(uint16_t param, uint32_t value, uint32_t maximum) {

    const t_eos_param_info *info = eos_param_info(param);
    uint32_t span;

    if (info == NULL) {
        return 0u;
    }

    if (info->max <= info->min) {
        return info->min;
    }

    span = (uint32_t)(info->max - info->min);

    return eos_param_clamp(
        param, (int32_t)(info->min + ((span * value + (maximum / 2u)) /
                                      maximum)));
}

static bool _apply(t_eos_midi_input *input, uint16_t param, uint16_t value) {

    if ((input->target == NULL) || (param == EOS_PARAM_NONE) ||
        (param >= EOS_PART_PARAM_COUNT)) {
        return false;
    }

    eos_patch_set(input->target, param, value);

    if (input->change != NULL) {
        input->change(input->change_ctx, param,
                      eos_patch_get(input->target, param));
    }

    return true;
}

static bool _apply_nrpn(t_eos_midi_input *input) {

    uint16_t param;
    uint32_t value;

    if (!input->nrpn_ready) {
        return false;
    }

    param = eos_param_by_nrpn(input->nrpn_msb, input->nrpn_lsb);

    if (param == EOS_PARAM_NONE) {
        return false;
    }

    value = ((uint32_t)input->nrpn_value_msb << 7) |
            (uint32_t)input->nrpn_value_lsb;

    return _apply(input, param, _scale(param, value, NRPN_MAX));
}

static bool _control_change(t_eos_midi_input *input, uint8_t cc,
                            uint8_t value) {

    uint16_t param;

    switch (cc) {

    case CC_BANK_SELECT:
        input->bank = (uint8_t)(value & 0x0fu);
        return false;

    case CC_DATA_MSB:
        if (!input->nrpn_ready) {
            return false;
        }
        input->nrpn_value_msb = value;
        return _apply_nrpn(input);

    case CC_DATA_LSB:
        if (!input->nrpn_ready) {
            return false;
        }
        input->nrpn_value_lsb = value;
        return _apply_nrpn(input);

    case CC_NRPN_LSB:
        input->nrpn_lsb = value;
        input->nrpn_lsb_seen = true;
        input->nrpn_ready = input->nrpn_msb_seen;
        return false;

    case CC_NRPN_MSB:
        input->nrpn_msb = value;
        input->nrpn_msb_seen = true;
        input->nrpn_lsb_seen = false;
        input->nrpn_ready = false;
        input->nrpn_value_msb = 0u;
        input->nrpn_value_lsb = 0u;
        return false;

    case CC_RPN_LSB:
    case CC_RPN_MSB:
        _clear_nrpn(input);
        return false;

    default:
        param = eos_param_by_cc(cc);

        if (param == EOS_PARAM_NONE) {
            return false;
        }

        return _apply(input, param, _scale(param, value, CC_MAX));
    }
}

/*----- End of file --------------------------------------------------*/
