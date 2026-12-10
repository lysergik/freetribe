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

   You should have received a copy of the GNU Affero General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    eos_song.h
 *
 * @brief   Song model and bar-clock playback.
 *
 * A song is a saved arrangement of pattern entries. Each entry names a
 * pattern, a repeat count, a transpose, a scene and a bar length. The DSP
 * still owns musical time; the CPU advances the song at bar boundaries, the
 * same place the temporary chain changes pattern.
 */

#ifndef EOS_SONG_H
#define EOS_SONG_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SONG_STEPS_PER_BAR 16u
#define EOS_SONG_TRANSPOSE_MAX 24
#define EOS_SONG_REPEATS_MAX 16u
#define EOS_SONG_BARS_MAX 16u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t index;          ///< Entry being played.
    uint8_t bars_played;    ///< Bars of the current repeat.
    uint8_t repeats_played; ///< Completed repeats of the entry.
    uint32_t last_bar;      ///< Last bar boundary seen.
    bool active;
} t_eos_song_run;

typedef struct {
    uint8_t pattern;   ///< Pattern slot to load.
    int8_t transpose;  ///< Semitones for the entry.
    uint8_t scene;     ///< Scene to select.
    uint8_t entry;     ///< Entry that started.
} t_eos_song_event;

/*----- Extern function prototypes -----------------------------------*/

void eos_song_init(t_eos_song *song);
bool eos_song_add(t_eos_song *song, uint8_t pattern);
bool eos_song_remove(t_eos_song *song, uint8_t index);
bool eos_song_set(t_eos_song *song, uint8_t index,
                  const t_eos_song_entry *entry);
bool eos_song_valid(const t_eos_song *song);

void eos_song_start(t_eos_song_run *run);
void eos_song_stop(t_eos_song_run *run);

/**
 * @brief   Advance the song at a bar boundary.
 *
 * @param[in,out] run    Song position.
 * @param[in]     song   Song being played.
 * @param[in]     step   Absolute step from the playhead.
 * @param[out]    event  Filled when a new entry starts.
 * @return  true when the caller must load `event->pattern`; false otherwise.
 *
 * The first entry is loaded by the caller before `eos_song_start`. The first
 * boundary only records where the song is, so the bar the song starts in
 * plays out. A non-looping song stops after its last repeat; the current
 * pattern keeps playing.
 */
bool eos_song_tick(t_eos_song_run *run, const t_eos_song *song, uint32_t step,
                   t_eos_song_event *event);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SONG_H */
