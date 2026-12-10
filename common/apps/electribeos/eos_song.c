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
 * @file    eos_song.c
 *
 * @brief   Song entries, repeats and bar-clock playback.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_song.h"

/*----- Extern function implementations ------------------------------*/

void eos_song_init(t_eos_song *song) {

    if (song == NULL) {
        return;
    }

    memset(song, 0, sizeof(*song));
}

bool eos_song_add(t_eos_song *song, uint8_t pattern) {

    t_eos_song_entry *entry;

    if ((song == NULL) || (song->length >= EOS_SONG_ENTRIES) ||
        (pattern >= EOS_PATTERN_SLOTS)) {
        return false;
    }

    entry = &song->entry[song->length];
    memset(entry, 0, sizeof(*entry));
    entry->pattern = pattern;
    entry->repeats = 1u;
    entry->bars = 1u;
    song->length++;

    return true;
}

bool eos_song_remove(t_eos_song *song, uint8_t index) {

    if ((song == NULL) || (index >= song->length)) {
        return false;
    }

    if ((index + 1u) < song->length) {
        memmove(&song->entry[index], &song->entry[index + 1u],
                (size_t)(song->length - index - 1u) * sizeof(song->entry[0]));
    }

    song->length--;
    memset(&song->entry[song->length], 0, sizeof(song->entry[0]));

    return true;
}

bool eos_song_set(t_eos_song *song, uint8_t index,
                  const t_eos_song_entry *entry) {

    if ((song == NULL) || (entry == NULL) || (index >= song->length)) {
        return false;
    }

    if ((entry->pattern >= EOS_PATTERN_SLOTS) ||
        (entry->scene >= EOS_SCENE_COUNT) ||
        (entry->transpose < -EOS_SONG_TRANSPOSE_MAX) ||
        (entry->transpose > EOS_SONG_TRANSPOSE_MAX) ||
        (entry->repeats == 0u) || (entry->repeats > EOS_SONG_REPEATS_MAX) ||
        (entry->bars == 0u) || (entry->bars > EOS_SONG_BARS_MAX)) {
        return false;
    }

    song->entry[index] = *entry;

    return true;
}

bool eos_song_valid(const t_eos_song *song) {

    uint8_t i;

    if (song == NULL) {
        return false;
    }

    if ((song->length > EOS_SONG_ENTRIES) || (song->loop > 1u)) {
        return false;
    }

    for (i = 0; i < song->length; i++) {

        const t_eos_song_entry *entry = &song->entry[i];

        if ((entry->pattern >= EOS_PATTERN_SLOTS) ||
            (entry->scene >= EOS_SCENE_COUNT) ||
            (entry->transpose < -EOS_SONG_TRANSPOSE_MAX) ||
            (entry->transpose > EOS_SONG_TRANSPOSE_MAX) ||
            (entry->repeats == 0u) ||
            (entry->repeats > EOS_SONG_REPEATS_MAX) ||
            (entry->bars == 0u) || (entry->bars > EOS_SONG_BARS_MAX)) {
            return false;
        }
    }

    return true;
}

void eos_song_start(t_eos_song_run *run) {

    if (run == NULL) {
        return;
    }

    memset(run, 0, sizeof(*run));
    run->last_bar = 0xffffffffu;
    run->active = true;
}

void eos_song_stop(t_eos_song_run *run) {

    if (run == NULL) {
        return;
    }

    run->active = false;
}

bool eos_song_tick(t_eos_song_run *run, const t_eos_song *song, uint32_t step,
                   t_eos_song_event *event) {

    const t_eos_song_entry *entry;
    uint32_t bar;
    uint8_t length;
    uint8_t bars;
    uint8_t repeats;

    if ((run == NULL) || (song == NULL) || (event == NULL) ||
        (!run->active)) {
        return false;
    }

    length = song->length;

    if (length == 0u) {
        run->active = false;
        return false;
    }

    if (length > EOS_SONG_ENTRIES) {
        length = EOS_SONG_ENTRIES;
    }

    if (run->index >= length) {
        run->index = 0u;
        run->bars_played = 0u;
        run->repeats_played = 0u;
    }

    bar = step / EOS_SONG_STEPS_PER_BAR;

    if (bar == run->last_bar) {
        return false;
    }

    /* The bar the song starts in must play out, so the first boundary only
     * records where we are. */
    if (run->last_bar == 0xffffffffu) {
        run->last_bar = bar;
        return false;
    }

    run->last_bar = bar;
    entry = &song->entry[run->index];
    bars = entry->bars ? entry->bars : 1u;
    repeats = entry->repeats ? entry->repeats : 1u;

    run->bars_played++;

    if (run->bars_played < bars) {
        return false;
    }

    run->bars_played = 0u;
    run->repeats_played++;

    if (run->repeats_played < repeats) {
        return false;
    }

    run->repeats_played = 0u;
    run->index++;

    if (run->index >= length) {

        if (song->loop == 0u) {
            run->active = false;
            return false;
        }

        run->index = 0u;
    }

    entry = &song->entry[run->index];
    event->pattern = (entry->pattern < EOS_PATTERN_SLOTS) ? entry->pattern : 0u;
    event->transpose = entry->transpose;
    event->scene = (entry->scene < EOS_SCENE_COUNT) ? entry->scene : 0u;
    event->entry = run->index;

    return true;
}

/*----- End of file --------------------------------------------------*/
