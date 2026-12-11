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
 * @file    eos_midi.h
 *
 * @brief   Transport-independent MIDI CC, NRPN and program-change input.
 *
 * The router consumes a byte stream. It does not know whether the bytes come
 * from TRS MIDI, USB or a test. A control change on the selected channel is
 * resolved through the parameter registry and written to one part. NRPN uses
 * CC 99 and 98 for the address, CC 6 and 38 for the value, and CC 101 and 100
 * cancel the selection. CC 0 selects a bank for the next program change.
 *
 * The optional change callback runs after a mapped value is written. A
 * transport uses it to mark the pattern dirty and request a publish. The
 * optional program callback reports the selected channel, the program and
 * the bank so the app can load a pattern slot. The optional realtime
 * callback reports clock, start, continue and stop bytes; other realtime
 * bytes are consumed without disturbing the message in progress.
 */

#ifndef EOS_MIDI_H
#define EOS_MIDI_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"

/*----- Typedefs -----------------------------------------------------*/

/** Called after a mapped parameter reaches the target part. */
typedef void (*t_eos_midi_change)(void *ctx, uint16_t param, uint16_t value);

/** Called for a program change on the selected channel. */
typedef void (*t_eos_midi_program)(void *ctx, uint8_t channel,
                                   uint8_t program, uint8_t bank);

/** Called for clock, start, continue and stop realtime bytes. */
typedef void (*t_eos_midi_realtime)(void *ctx, uint8_t status);

typedef struct {
    t_eos_part_patch *target;
    t_eos_midi_change change;
    void *change_ctx;
    t_eos_midi_program program;
    void *program_ctx;
    t_eos_midi_realtime realtime;
    void *realtime_ctx;
    uint8_t channel;
    uint8_t bank;
    uint8_t running_status;
    uint8_t data[2];
    uint8_t count;
    uint8_t need;
    uint8_t nrpn_msb;
    uint8_t nrpn_lsb;
    uint8_t nrpn_value_msb;
    uint8_t nrpn_value_lsb;
    bool nrpn_msb_seen;
    bool nrpn_lsb_seen;
    bool nrpn_ready;
} t_eos_midi_input;

/*----- Extern function prototypes -----------------------------------*/

void eos_midi_init(t_eos_midi_input *input, t_eos_part_patch *target,
                   uint8_t channel);
void eos_midi_set_change(t_eos_midi_input *input, t_eos_midi_change change,
                         void *ctx);
void eos_midi_set_program(t_eos_midi_input *input, t_eos_midi_program program,
                          void *ctx);
void eos_midi_set_realtime(t_eos_midi_input *input,
                           t_eos_midi_realtime realtime, void *ctx);
void eos_midi_set_channel(t_eos_midi_input *input, uint8_t channel);

/**
 * @brief   Consume one MIDI byte.
 *
 * @return  true when this byte completed a mapped parameter change.
 */
bool eos_midi_receive(t_eos_midi_input *input, uint8_t byte);

/**
 * @brief   Consume one parsed control change.
 *
 * A transport whose parser already removed the status and data framing can
 * call this instead of rebuilding the bytes. The NRPN selection and data
 * entry state is the same as on the byte stream.
 *
 * @return  true when the control change completed a mapped parameter change.
 */
bool eos_midi_receive_cc(t_eos_midi_input *input, uint8_t channel, uint8_t cc,
                         uint8_t value);

/**
 * @brief   Consume one parsed program change.
 *
 * A transport whose parser already removed the status byte can call this
 * instead of rebuilding the byte stream. The bank is the last CC 0 seen on
 * the selected channel, 0..15.
 *
 * @return  true when the channel matched and the program callback ran.
 */
bool eos_midi_receive_program(t_eos_midi_input *input, uint8_t channel,
                              uint8_t program);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_MIDI_H */
