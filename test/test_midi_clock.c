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
 * @file    test_midi_clock.c
 *
 * @brief   MIDI clock interval averaging and transport state.
 *
 * The timestamps are synthetic half-milliseconds. One beat is 24 intervals;
 * the first tick only starts the window, so a tempo needs 25 calls.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

#include "eos_midi_clock.h"

/*----- Static function implementations ------------------------------*/

static void _beat(t_eos_midi_clock *clock, uint32_t *now,
                  uint32_t high_half_ms, uint32_t low_half_ms,
                  uint8_t high_count) {

    uint8_t i;

    for (i = 0u; i < EOS_MIDI_CLOCK_TICKS_PER_BEAT; i++) {
        *now += (i < high_count) ? high_half_ms : low_half_ms;
        eos_midi_clock_tick(clock, *now);
    }
}

/*----- Extern function implementations ------------------------------*/

void run_midi_clock(void) {

    t_eos_midi_clock clock;
    uint32_t now;

    eos_midi_clock_init(&clock);
    check(eos_midi_clock_bpm(&clock) == 0u,
          "a new clock has no tempo", __LINE__);
    check(!eos_midi_clock_running(&clock),
          "a new clock is stopped", __LINE__);

    eos_midi_clock_start(&clock);
    check(eos_midi_clock_running(&clock), "start runs the clock", __LINE__);

    /* 16 intervals of 42 and 8 of 41 half-ms are 1000 half-ms per beat. */
    now = 0u;
    eos_midi_clock_tick(&clock, now);
    _beat(&clock, &now, 42u, 41u, 16u);
    check(eos_midi_clock_bpm(&clock) == 120u,
          "one beat at 120 BPM is averaged", __LINE__);

    eos_midi_clock_stop(&clock);
    check(!eos_midi_clock_running(&clock),
          "stop stops the clock", __LINE__);
    check(eos_midi_clock_bpm(&clock) == 120u,
          "stop keeps the last tempo", __LINE__);

    eos_midi_clock_continue(&clock);
    check(eos_midi_clock_running(&clock),
          "continue runs the clock", __LINE__);

    /* 16 intervals of 83 and 8 of 84 half-ms are 2000 half-ms per beat. */
    now = 0u;
    eos_midi_clock_tick(&clock, now);
    _beat(&clock, &now, 83u, 84u, 16u);
    check(eos_midi_clock_bpm(&clock) == 60u,
          "one beat at 60 BPM is averaged", __LINE__);

    /* A zero interval is ignored without corrupting the next beat. */
    now = 0u;
    eos_midi_clock_tick(&clock, now);
    eos_midi_clock_tick(&clock, now);
    _beat(&clock, &now, 42u, 41u, 16u);
    check(eos_midi_clock_bpm(&clock) == 120u,
          "a zero interval starts a new window", __LINE__);

    /* A gap longer than the timeout starts a new window. */
    now = 0u;
    eos_midi_clock_tick(&clock, now);
    now += EOS_MIDI_CLOCK_GAP_HALF_MS + 1u;
    eos_midi_clock_tick(&clock, now);
    _beat(&clock, &now, 42u, 41u, 16u);
    check(eos_midi_clock_bpm(&clock) == 120u,
          "a long gap starts a new window", __LINE__);

    /* Very fast ticks clamp to the maximum, very slow ones to the minimum. */
    now = 0u;
    eos_midi_clock_tick(&clock, now);
    _beat(&clock, &now, 1u, 1u, EOS_MIDI_CLOCK_TICKS_PER_BEAT);
    check(eos_midi_clock_bpm(&clock) == EOS_MIDI_CLOCK_BPM_MAX,
          "a fast clock clamps to the maximum", __LINE__);

    now = 0u;
    eos_midi_clock_tick(&clock, now);
    _beat(&clock, &now, EOS_MIDI_CLOCK_GAP_HALF_MS,
          EOS_MIDI_CLOCK_GAP_HALF_MS, EOS_MIDI_CLOCK_TICKS_PER_BEAT);
    check(eos_midi_clock_bpm(&clock) == EOS_MIDI_CLOCK_BPM_MIN,
          "a slow clock clamps to the minimum", __LINE__);

    /* A start resets timing but keeps the last published tempo. */
    eos_midi_clock_start(&clock);
    check(eos_midi_clock_bpm(&clock) == EOS_MIDI_CLOCK_BPM_MIN,
          "start keeps the last tempo", __LINE__);

    eos_midi_clock_init(NULL);
    eos_midi_clock_tick(NULL, 0u);
    eos_midi_clock_start(NULL);
    eos_midi_clock_continue(NULL);
    eos_midi_clock_stop(NULL);
    check((eos_midi_clock_bpm(NULL) == 0u) &&
              !eos_midi_clock_running(NULL),
          "null clock calls are safe", __LINE__);
}

/*----- End of file --------------------------------------------------*/
