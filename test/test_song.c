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
 * @file    test_song.c
 *
 * @brief   Song model, bar-clock playback and song file round trip.
 */

#include "test_host.h"

#include "eos_song.h"

typedef struct {
    uint8_t *data;
    uint32_t capacity;
    uint32_t length;
    uint32_t read_pos;
} t_memory_file;

static int memory_write(void *ctx, const uint8_t *data, uint32_t length);
static int memory_read(void *ctx, uint8_t *data, uint32_t length);

static int memory_write(void *ctx, const uint8_t *data, uint32_t length) {

    t_memory_file *memory = (t_memory_file *)ctx;

    if ((memory == NULL) || (memory->length + length > memory->capacity)) {
        return -1;
    }

    memcpy(memory->data + memory->length, data, length);
    memory->length += length;

    return 0;
}

static int memory_read(void *ctx, uint8_t *data, uint32_t length) {

    t_memory_file *memory = (t_memory_file *)ctx;

    if ((memory == NULL) || (memory->read_pos + length > memory->length)) {
        return -1;
    }

    memcpy(data, memory->data + memory->read_pos, length);
    memory->read_pos += length;

    return 0;
}

static void _song_three(t_eos_song *song) {

    t_eos_song_entry entry;

    eos_song_init(song);
    (void)strncpy(song->name, "NIGHT SET", EOS_PATTERN_NAME_LEN - 1u);

    check(eos_song_add(song, 1u), "the first entry is added", __LINE__);
    check(eos_song_add(song, 2u), "the second entry is added", __LINE__);
    check(eos_song_add(song, 3u), "the third entry is added", __LINE__);
    check(song->length == 3u, "the song holds three entries", __LINE__);

    memset(&entry, 0, sizeof(entry));
    entry.pattern = 1u;
    entry.repeats = 1u;
    entry.transpose = 0;
    entry.scene = 0u;
    entry.bars = 1u;
    check(eos_song_set(song, 0u, &entry), "entry one is set", __LINE__);

    entry.pattern = 2u;
    entry.transpose = 5;
    entry.scene = 3u;
    entry.bars = 2u;
    check(eos_song_set(song, 1u, &entry), "entry two is set", __LINE__);

    entry.pattern = 3u;
    entry.repeats = 2u;
    entry.transpose = -7;
    entry.scene = 1u;
    entry.bars = 1u;
    check(eos_song_set(song, 2u, &entry), "entry three is set", __LINE__);

    check(eos_song_valid(song), "the song is valid", __LINE__);
}

static void _test_model(void) {

    t_eos_song song;
    t_eos_song_entry entry;

    _song_three(&song);

    memset(&entry, 0, sizeof(entry));
    entry.pattern = EOS_PATTERN_SLOTS;
    entry.repeats = 1u;
    entry.bars = 1u;
    check(!eos_song_set(&song, 0u, &entry), "an out-of-range slot is refused",
          __LINE__);

    entry.pattern = 1u;
    entry.repeats = 0u;
    check(!eos_song_set(&song, 0u, &entry), "zero repeats is refused",
          __LINE__);

    entry.repeats = 1u;
    entry.scene = EOS_SCENE_COUNT;
    check(!eos_song_set(&song, 0u, &entry), "an out-of-range scene is refused",
          __LINE__);

    entry.scene = 0u;
    entry.transpose = EOS_SONG_TRANSPOSE_MAX + 1;
    check(!eos_song_set(&song, 0u, &entry), "an out-of-range transpose is refused",
          __LINE__);

    check(eos_song_remove(&song, 0u), "an entry is removed", __LINE__);
    check(song.length == 2u, "the song shrinks", __LINE__);
    check(song.entry[0].pattern == 2u, "the next entry moves up", __LINE__);
    check(!eos_song_remove(&song, 2u), "a missing entry cannot be removed",
          __LINE__);
}

static void _test_tick(void) {

    t_eos_song song;
    t_eos_song_run run;
    t_eos_song_event event;

    _song_three(&song);
    memset(&event, 0, sizeof(event));
    eos_song_start(&run);

    check(!eos_song_tick(&run, &song, 0u, &event),
          "the bar the song starts in plays out", __LINE__);
    check(eos_song_tick(&run, &song, 16u, &event),
          "the second entry starts after a bar", __LINE__);
    check(event.pattern == 2u, "the second pattern is next", __LINE__);
    check(event.transpose == 5, "the transpose follows the entry", __LINE__);
    check(event.scene == 3u, "the scene follows the entry", __LINE__);
    check(event.entry == 1u, "the entry index is reported", __LINE__);

    check(!eos_song_tick(&run, &song, 32u, &event),
          "a two-bar entry holds its second bar", __LINE__);
    check(eos_song_tick(&run, &song, 48u, &event),
          "the third entry starts after two bars", __LINE__);
    check(event.pattern == 3u, "the third pattern is next", __LINE__);
    check(event.transpose == -7, "a negative transpose is kept", __LINE__);

    check(!eos_song_tick(&run, &song, 64u, &event),
          "the first repeat of two holds", __LINE__);
    check(!eos_song_tick(&run, &song, 80u, &event),
          "a non-looping song stops at the end", __LINE__);
    check(!run.active, "the song run is inactive after the end", __LINE__);

    song.loop = 1u;
    eos_song_start(&run);
    check(!eos_song_tick(&run, &song, 0u, &event), "the loop starts in bar zero",
          __LINE__);
    check(eos_song_tick(&run, &song, 16u, &event), "the loop reaches entry two",
          __LINE__);
    check(!eos_song_tick(&run, &song, 32u, &event),
          "the second bar of entry two holds", __LINE__);
    check(eos_song_tick(&run, &song, 48u, &event), "the loop reaches entry three",
          __LINE__);
    check(!eos_song_tick(&run, &song, 64u, &event),
          "the first repeat of entry three holds", __LINE__);
    check(eos_song_tick(&run, &song, 80u, &event), "the loop returns to entry one",
          __LINE__);
    check(event.entry == 0u && event.pattern == 1u,
          "the loop wraps to the first pattern", __LINE__);

    eos_song_stop(&run);
    check(!eos_song_tick(&run, &song, 96u, &event),
          "a stopped run does not advance", __LINE__);
}

static void _test_file(void) {

    static uint8_t song_buffer[1024];
    static uint8_t song_copy[1024];
    static uint8_t pattern_buffer[131072];

    t_eos_song song;
    t_eos_song loaded;
    t_eos_pattern pattern;
    t_memory_file memory = {song_buffer, (uint32_t)sizeof(song_buffer), 0u, 0u};
    t_memory_file song_file = {song_copy, (uint32_t)sizeof(song_copy), 0u, 0u};
    t_memory_file pattern_file = {pattern_buffer,
                                  (uint32_t)sizeof(pattern_buffer), 0u, 0u};

    _song_three(&song);
    song.loop = 1u;

    check(eos_song_write(&song, memory_write, &memory) == 0,
          "a song writes", __LINE__);
    check(memory.length > 14u, "the song file has a header and a payload",
          __LINE__);

    memory.read_pos = 0u;
    check(eos_song_read(&loaded, memory_read, &memory) == 0,
          "a song reads back", __LINE__);
    check(strcmp(loaded.name, song.name) == 0, "the name round trips", __LINE__);
    check(loaded.length == 3u, "the entry count round trips", __LINE__);
    check(loaded.loop == 1u, "the loop flag round trips", __LINE__);
    check(loaded.entry[1].pattern == 2u, "the pattern round trips", __LINE__);
    check(loaded.entry[1].transpose == 5, "the transpose round trips", __LINE__);
    check(loaded.entry[1].scene == 3u, "the scene round trips", __LINE__);
    check(loaded.entry[1].bars == 2u, "the bar length round trips", __LINE__);
    check(loaded.entry[2].repeats == 2u, "the repeat count round trips",
          __LINE__);

    memory.read_pos = 0u;
    memory.data[memory.length - 1u] ^= 0xffu;
    check(eos_song_read(&loaded, memory_read, &memory) != 0,
          "a bad CRC is refused", __LINE__);
    check(loaded.length == 0u, "a bad song resets to empty", __LINE__);

    memory.length = 0u;
    memory.read_pos = 0u;
    check(eos_song_write(&song, memory_write, &memory) == 0,
          "a second song writes", __LINE__);
    memory.length -= 4u;
    memory.read_pos = 0u;
    check(eos_song_read(&loaded, memory_read, &memory) != 0,
          "a truncated song is refused", __LINE__);
    check(loaded.length == 0u, "a truncated song resets to empty", __LINE__);

    song.entry[0].pattern = EOS_PATTERN_SLOTS;
    memory.length = 0u;
    memory.read_pos = 0u;
    check(eos_song_write(&song, memory_write, &memory) == EOS_PATCH_E_INVALID,
          "an invalid song is not written", __LINE__);
    song.entry[0].pattern = 1u;

    eos_patch_defaults(&pattern);
    check(eos_patch_write(&pattern, memory_write, &pattern_file) == 0,
          "a pattern writes for the cross-load check", __LINE__);
    pattern_file.read_pos = 0u;
    check(eos_song_read(&loaded, memory_read, &pattern_file) ==
              EOS_PATCH_E_INVALID,
          "a pattern file is not a song", __LINE__);

    check(eos_song_write(&song, memory_write, &song_file) == 0,
          "a song writes for the cross-load check", __LINE__);
    song_file.read_pos = 0u;
    check(eos_patch_read(&pattern, memory_read, &song_file) ==
              EOS_PATCH_E_INVALID,
          "a song file is not a pattern", __LINE__);
}

void run_song(void) {

    _test_model();
    _test_tick();
    _test_file();
}
