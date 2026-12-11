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
 * @file    eos_midi_clock.c
 *
 * @brief   MIDI clock interval averaging and transport state.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_midi_clock.h"

/*----- Macros -------------------------------------------------------*/

/** Half-milliseconds in one minute; the beat is the 24-tick total. */
#define HALF_MS_PER_BEAT_NUMERATOR 120000u

/*----- Extern function implementations ------------------------------*/

void eos_midi_clock_init(t_eos_midi_clock *clock) {

    if (clock == NULL) {
        return;
    }

    memset(clock, 0, sizeof(*clock));
}

void eos_midi_clock_tick(t_eos_midi_clock *clock, uint32_t now_half_ms) {

    uint32_t delta;
    uint32_t bpm;

    if (clock == NULL) {
        return;
    }

    if (!clock->have_tick) {
        clock->last_half_ms = now_half_ms;
        clock->total_half_ms = 0u;
        clock->ticks = 0u;
        clock->have_tick = true;
        return;
    }

    delta = now_half_ms - clock->last_half_ms;
    clock->last_half_ms = now_half_ms;

    if ((delta == 0u) || (delta > EOS_MIDI_CLOCK_GAP_HALF_MS)) {
        clock->total_half_ms = 0u;
        clock->ticks = 0u;
        return;
    }

    clock->total_half_ms += delta;
    clock->ticks++;

    if (clock->ticks >= EOS_MIDI_CLOCK_TICKS_PER_BEAT) {
        bpm = HALF_MS_PER_BEAT_NUMERATOR / clock->total_half_ms;

        if (bpm < EOS_MIDI_CLOCK_BPM_MIN) {
            bpm = EOS_MIDI_CLOCK_BPM_MIN;
        } else if (bpm > EOS_MIDI_CLOCK_BPM_MAX) {
            bpm = EOS_MIDI_CLOCK_BPM_MAX;
        }

        clock->bpm = (uint16_t)bpm;
        clock->total_half_ms = 0u;
        clock->ticks = 0u;
    }
}

void eos_midi_clock_start(t_eos_midi_clock *clock) {

    if (clock == NULL) {
        return;
    }

    clock->running = true;
    clock->have_tick = false;
    clock->total_half_ms = 0u;
    clock->ticks = 0u;
}

void eos_midi_clock_continue(t_eos_midi_clock *clock) {

    if (clock == NULL) {
        return;
    }

    clock->running = true;
    clock->have_tick = false;
    clock->total_half_ms = 0u;
    clock->ticks = 0u;
}

void eos_midi_clock_stop(t_eos_midi_clock *clock) {

    if (clock == NULL) {
        return;
    }

    clock->running = false;
    clock->have_tick = false;
    clock->total_half_ms = 0u;
    clock->ticks = 0u;
}

uint16_t eos_midi_clock_bpm(const t_eos_midi_clock *clock) {

    return (clock == NULL) ? 0u : clock->bpm;
}

bool eos_midi_clock_running(const t_eos_midi_clock *clock) {

    return (clock != NULL) && clock->running;
}

/*----- End of file --------------------------------------------------*/
