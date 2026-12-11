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
 * @file    eos_midi_clock.h
 *
 * @brief   Transport-independent MIDI clock timing.
 *
 * The MIDI router reports the realtime clock and transport bytes. This
 * follower turns a monotonic half-millisecond timestamp into a tempo and a
 * running state. It owns no playhead and writes no pattern: the app bridge
 * will connect it to the transport when the clock-source setting lands.
 *
 * MIDI clock is 24 ticks per quarter note. The follower averages one beat
 * of intervals before it publishes a tempo, so a single late byte does not
 * move the BPM. A gap longer than EOS_MIDI_CLOCK_GAP_HALF_MS starts a new
 * measurement; the last published tempo stays until the next beat.
 *
 * The output side turns a tempo and a monotonic timestamp into the number of
 * clock bytes due. It uses the same half-millisecond clock and an integer
 * accumulator, so it neither drifts nor needs floating point. It does not
 * own a transport or a MIDI port; the caller sends the bytes.
 */

#ifndef EOS_MIDI_CLOCK_H
#define EOS_MIDI_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

/** MIDI clock ticks in one quarter note. */
#define EOS_MIDI_CLOCK_TICKS_PER_BEAT 24u

#define EOS_MIDI_CLOCK_BPM_MIN 20u
#define EOS_MIDI_CLOCK_BPM_MAX 300u

/** A longer interval is a stopped or interrupted clock, not a slow tick. */
#define EOS_MIDI_CLOCK_GAP_HALF_MS 1000u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint32_t last_half_ms;
    uint32_t total_half_ms;
    uint16_t bpm;
    uint8_t ticks;
    bool have_tick;
    bool running;
} t_eos_midi_clock;

/*----- Extern function prototypes -----------------------------------*/

void eos_midi_clock_init(t_eos_midi_clock *clock);

/** Add one 0xF8 tick at a monotonic half-millisecond timestamp. */
void eos_midi_clock_tick(t_eos_midi_clock *clock, uint32_t now_half_ms);

/** A start or continue byte begins a new timing window. */
void eos_midi_clock_start(t_eos_midi_clock *clock);
void eos_midi_clock_continue(t_eos_midi_clock *clock);

/** A stop byte ends the transport and the current timing window. */
void eos_midi_clock_stop(t_eos_midi_clock *clock);

/** The last complete beat, or zero until 24 intervals have arrived. */
uint16_t eos_midi_clock_bpm(const t_eos_midi_clock *clock);
bool eos_midi_clock_running(const t_eos_midi_clock *clock);

/*----- Output generator ---------------------------------------------*/

typedef struct {
    uint32_t last_half_ms;
    uint32_t accum; ///< Fraction of one clock tick, below 120000.
    uint16_t bpm;
    bool have_last;
    bool running;
} t_eos_midi_clock_out;

void eos_midi_clock_out_init(t_eos_midi_clock_out *clock, uint16_t bpm);

/** Change tempo without resetting the phase or the accumulated fraction. */
void eos_midi_clock_out_set_bpm(t_eos_midi_clock_out *clock, uint16_t bpm);

/** Start resets the phase; the first clock byte is one tick later. */
void eos_midi_clock_out_start(t_eos_midi_clock_out *clock,
                              uint32_t now_half_ms);
void eos_midi_clock_out_stop(t_eos_midi_clock_out *clock);

/** Return how many 0xF8 bytes are due since the previous call. */
uint8_t eos_midi_clock_out_tick(t_eos_midi_clock_out *clock,
                                uint32_t now_half_ms);

uint16_t eos_midi_clock_out_bpm(const t_eos_midi_clock_out *clock);
bool eos_midi_clock_out_running(const t_eos_midi_clock_out *clock);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_MIDI_CLOCK_H */
