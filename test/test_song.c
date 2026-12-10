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

#define CARD_FILES 4
#define CARD_SIZE (64u * 1024u)

typedef struct {
    char path[32];
    uint8_t data[CARD_SIZE];
    uint32_t length;
    uint32_t pos;
    bool used;
} t_card_file;

typedef struct {
    t_card_file file[CARD_FILES];
    bool rename_fails;
} t_card;

struct t_eos_file {
    t_card *card;
    int index;
};

static t_card g_card;

static int _card_find(t_card *card, const char *path) {

    int i;

    for (i = 0; i < CARD_FILES; i++) {
        if (card->file[i].used && (strcmp(card->file[i].path, path) == 0)) {
            return i;
        }
    }

    return -1;
}

static t_eos_file *_card_open(void *ctx, const char *path, bool write) {

    static t_eos_file file;
    t_card *card = (t_card *)ctx;
    int index = _card_find(card, path);
    int i;

    if (index < 0) {
        if (!write) {
            return NULL;
        }
        for (i = 0; i < CARD_FILES; i++) {
            if (!card->file[i].used) {
                index = i;
                break;
            }
        }
        if (index < 0) {
            return NULL;
        }
        card->file[index].used = true;
        strncpy(card->file[index].path, path,
                sizeof(card->file[index].path) - 1);
        card->file[index].path[sizeof(card->file[index].path) - 1] = '\0';
    }

    if (write) {
        card->file[index].length = 0u;
    }

    card->file[index].pos = 0u;
    file.card = card;
    file.index = index;

    return &file;
}

static int _card_read(t_eos_file *file, uint8_t *data, uint32_t length) {

    t_card_file *slot = &file->card->file[file->index];

    if ((slot->pos + length) > slot->length) {
        return -1;
    }

    memcpy(data, &slot->data[slot->pos], length);
    slot->pos += length;

    return 0;
}

static int _card_write(t_eos_file *file, const uint8_t *data, uint32_t length) {

    t_card_file *slot = &file->card->file[file->index];

    if ((slot->pos + length) > CARD_SIZE) {
        return -1;
    }

    memcpy(&slot->data[slot->pos], data, length);
    slot->pos += length;

    if (slot->pos > slot->length) {
        slot->length = slot->pos;
    }

    return 0;
}

static int _card_close(t_eos_file *file) {

    (void)file;

    return 0;
}

static bool _card_exists(void *ctx, const char *path) {

    return _card_find((t_card *)ctx, path) >= 0;
}

static int _card_remove(void *ctx, const char *path) {

    t_card *card = (t_card *)ctx;
    int index = _card_find(card, path);

    if (index >= 0) {
        card->file[index].used = false;
    }

    return 0;
}

static int _card_rename(void *ctx, const char *from, const char *to) {

    t_card *card = (t_card *)ctx;
    int index;
    int other;

    if (card->rename_fails) {
        return -1;
    }

    index = _card_find(card, from);

    if (index < 0) {
        return -1;
    }

    other = _card_find(card, to);

    if (other >= 0) {
        card->file[other].used = false;
    }

    strncpy(card->file[index].path, to, sizeof(card->file[index].path) - 1);
    card->file[index].path[sizeof(card->file[index].path) - 1] = '\0';

    return 0;
}

static int _card_free_space(void *ctx, uint64_t *bytes) {

    (void)ctx;

    if (bytes != NULL) {
        *bytes = 1024u * 1024u;
    }

    return 0;
}

static int _card_list(void *ctx,
                      void (*visit)(void *user, const char *name),
                      void *user) {

    t_card *card = (t_card *)ctx;
    int i;

    for (i = 0; i < CARD_FILES; i++) {
        if (card->file[i].used) {
            const char *name = strrchr(card->file[i].path, '/');
            visit(user, (name != NULL) ? name + 1 : card->file[i].path);
        }
    }

    return 0;
}

static const t_eos_storage g_card_storage = {
    "card",
    _card_open, _card_read, _card_write, _card_close,
    _card_exists, _card_remove, _card_rename,
    _card_free_space, _card_list, NULL, NULL,
};

static void _test_card(void) {

    t_eos_song song;
    t_eos_song loaded;
    uint8_t map[8];
    char path[32];

    memset(&g_card, 0, sizeof(g_card));
    eos_song_init(&song);
    memcpy(song.name, "CARD SONG", 9);
    song.entry[0].pattern = 2;
    song.entry[0].repeats = 2;
    song.entry[0].transpose = 3;
    song.entry[0].scene = 1;
    song.entry[0].bars = 2;
    song.entry[1].pattern = 5;
    song.entry[1].repeats = 1;
    song.entry[1].transpose = -3;
    song.entry[1].scene = 0;
    song.entry[1].bars = 1;
    song.length = 2;
    song.loop = 1;
    check(eos_song_valid(&song), "card song is valid", __LINE__);

    eos_storage_song_path(path, sizeof(path), 3);
    check(strcmp(path, "/EOS/SONG_003.eosong") == 0, "song path", __LINE__);
    eos_storage_song_temp_path(path, sizeof(path), 3);
    check(strcmp(path, "/EOS/SONG_003.tmp") == 0, "song temp path", __LINE__);
    eos_storage_song_backup_path(path, sizeof(path), 3);
    check(strcmp(path, "/EOS/SONG_003.bak") == 0, "song backup path", __LINE__);

    check(eos_storage_save_song(&g_card_storage, &g_card, 3, &song) == 0,
          "song saves", __LINE__);
    check(eos_storage_has_song(&g_card_storage, &g_card, 3), "song exists",
          __LINE__);
    check(!eos_storage_has_song(&g_card_storage, &g_card, 4), "next slot empty",
          __LINE__);

    memset(&loaded, 0, sizeof(loaded));
    check(eos_storage_load_song(&g_card_storage, &g_card, 3, &loaded) == 0,
          "song loads", __LINE__);
    check(memcmp(&loaded, &song, sizeof(song)) == 0, "song round trips",
          __LINE__);

    memset(map, 0, sizeof(map));
    check(eos_storage_song_map(&g_card_storage, &g_card, map, sizeof(map)) == 0,
          "song map", __LINE__);
    check((map[3 >> 3] & (1u << (3 & 7))) != 0, "song map marks 3", __LINE__);
    check((map[4 >> 3] & (1u << (4 & 7))) == 0, "song map leaves 4", __LINE__);
    check(eos_storage_song_map(&g_card_storage, &g_card, map, 1) ==
              EOS_STORAGE_E_ARG,
          "short map refused", __LINE__);

    {
        t_eos_song before;
        int index;

        memcpy(&before, &loaded, sizeof(before));
        eos_storage_song_path(path, sizeof(path), 3);
        index = _card_find(&g_card, path);
        check(index >= 0, "live song file is on the card", __LINE__);
        g_card.file[index].data[20] ^= 0xff;
        check(eos_storage_load_song(&g_card_storage, &g_card, 3, &loaded) != 0,
              "corrupt song refused", __LINE__);
        check(memcmp(&loaded, &before, sizeof(loaded)) == 0,
              "corrupt song leaves the live copy", __LINE__);
        g_card.file[index].data[20] ^= 0xff;
    }

    check(eos_storage_load_song(&g_card_storage, &g_card, 4, &loaded) ==
              EOS_STORAGE_E_OPEN,
          "missing song refused", __LINE__);
    check(eos_storage_save_song(&g_card_storage, &g_card, EOS_SONG_MAX, &song) ==
              EOS_STORAGE_E_ARG,
          "song slot bound", __LINE__);
    check(eos_storage_save_song(NULL, &g_card, 0, &song) < 0,
          "no song backend", __LINE__);

    {
        t_eos_song newer = song;

        newer.entry[0].pattern = 7;
        g_card.rename_fails = true;
        check(eos_storage_save_song(&g_card_storage, &g_card, 3, &newer) != 0,
              "rename failure refused", __LINE__);
        check(eos_storage_load_song(&g_card_storage, &g_card, 3, &loaded) == 0,
              "old song survives", __LINE__);
        check(loaded.entry[0].pattern == 2, "old entry survives", __LINE__);
        g_card.rename_fails = false;
    }

    {
        t_eos_storage plain = g_card_storage;

        plain.rename = NULL;
        check(eos_storage_save_song(&plain, &g_card, 5, &song) == 0,
              "plain song saves", __LINE__);
        check(eos_storage_has_song(&plain, &g_card, 5), "plain song exists",
              __LINE__);
    }
}

static bool _card_copy(const char *from, const char *to) {

    int src = _card_find(&g_card, from);
    t_eos_file *dst;

    if (src < 0) {
        return false;
    }

    dst = _card_open(&g_card, to, true);

    if (dst == NULL) {
        return false;
    }

    if (g_card.file[src].length > 0u) {
        memcpy(&g_card.file[dst->index].data[0], &g_card.file[src].data[0],
               g_card.file[src].length);
        g_card.file[dst->index].length = g_card.file[src].length;
    }

    (void)_card_close(dst);

    return true;
}

static void _test_card_recovery(void) {

    t_eos_song song;
    t_eos_song loaded;
    char live[32];
    char backup[32];
    char temp[32];

    memset(&g_card, 0, sizeof(g_card));
    eos_song_init(&song);
    song.entry[0].pattern = 4;
    song.entry[0].repeats = 1;
    song.entry[0].bars = 1;
    song.length = 1;

    eos_storage_song_path(live, sizeof(live), 6);
    eos_storage_song_backup_path(backup, sizeof(backup), 6);
    eos_storage_song_temp_path(temp, sizeof(temp), 6);

    /* A power cut after the backup rename leaves only the backup. */
    check(eos_storage_save_song(&g_card_storage, &g_card, 6, &song) == 0,
          "recovery song saves", __LINE__);
    check(_card_rename(&g_card, live, backup) == 0, "backup only is made",
          __LINE__);
    check(!_card_exists(&g_card, live), "live is gone", __LINE__);
    check(eos_storage_recover(&g_card_storage, &g_card) == EOS_STORAGE_OK,
          "song recovery runs", __LINE__);
    check(_card_exists(&g_card, live), "backup is restored", __LINE__);
    check(!_card_exists(&g_card, backup), "restored backup is removed",
          __LINE__);
    memset(&loaded, 0, sizeof(loaded));
    check(eos_storage_load_song(&g_card_storage, &g_card, 6, &loaded) == 0,
          "restored song loads", __LINE__);
    check(memcmp(&loaded, &song, sizeof(song)) == 0, "restored song matches",
          __LINE__);

    /* A backup beside a live song is stale and goes. */
    check(_card_copy(live, backup), "stale backup is made", __LINE__);
    check(eos_storage_recover(&g_card_storage, &g_card) == EOS_STORAGE_OK,
          "stale backup recovery runs", __LINE__);
    check(_card_exists(&g_card, live), "live song stays", __LINE__);
    check(!_card_exists(&g_card, backup), "stale backup goes", __LINE__);

    /* A temporary is never restored. */
    {
        t_eos_file *file = _card_open(&g_card, temp, true);
        uint8_t junk = 0u;

        check(file != NULL, "temporary opens", __LINE__);
        check(_card_write(file, &junk, 1) == 0, "temporary writes", __LINE__);
        check(_card_close(file) == 0, "temporary closes", __LINE__);
        check(_card_exists(&g_card, temp), "temporary is made", __LINE__);
        check(eos_storage_recover(&g_card_storage, &g_card) == EOS_STORAGE_OK,
              "temporary recovery runs", __LINE__);
        check(!_card_exists(&g_card, temp), "temporary goes", __LINE__);
    }

    check(eos_storage_erase_song(&g_card_storage, &g_card, 6) == 0,
          "song erases", __LINE__);
    check(!eos_storage_has_song(&g_card_storage, &g_card, 6), "erased song is gone",
          __LINE__);

    /* A slot with only a backup still erases cleanly. */
    check(eos_storage_save_song(&g_card_storage, &g_card, 7, &song) == 0,
          "backup-only song saves", __LINE__);
    eos_storage_song_path(live, sizeof(live), 7);
    eos_storage_song_backup_path(backup, sizeof(backup), 7);
    check(_card_rename(&g_card, live, backup) == 0, "backup-only is made",
          __LINE__);
    check(eos_storage_erase_song(&g_card_storage, &g_card, 7) == 0,
          "backup-only song erases", __LINE__);
    check(!_card_exists(&g_card, backup), "backup-only erase removes the backup",
          __LINE__);
}

void run_song(void) {

    _test_model();
    _test_tick();
    _test_file();
    _test_card();
    _test_card_recovery();
}
