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

----------------------------------------------------------------------*/

/**
 * @file    test_song.c
 *
 * @brief   Song entries and the song file round trip.
 *
 * The chain belongs to the song, so this suite proves that a song written
 * to bytes reads back with the same entries, transpose and scene, and that
 * a damaged or out-of-range file is refused.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "test_host.h"

/*----- Static variable definitions ----------------------------------*/

static uint8_t g_bytes[512];
static uint32_t g_length;
static uint32_t g_at;

/*----- Static function implementations ------------------------------*/

static int _write(void *ctx, const uint8_t *data, uint32_t length) {

    (void)ctx;

    if ((g_length + length) > sizeof(g_bytes)) {
        return -1;
    }

    memcpy(&g_bytes[g_length], data, length);
    g_length += length;

    return 0;
}

static int _read(void *ctx, uint8_t *data, uint32_t length) {

    (void)ctx;

    if ((g_at + length) > g_length) {
        return -1;
    }

    memcpy(data, &g_bytes[g_at], length);
    g_at += length;

    return 0;
}

static void test_entries(void) {

    t_eos_song song;

    eos_song_init(&song);
    check(strcmp(song.name, "SONG") == 0, "the default name is SONG", __LINE__);
    check(song.loop == 1, "a new song loops", __LINE__);
    check(song.length == 0, "a new song is empty", __LINE__);

    check(eos_song_append(&song, 4, 1), "append one entry", __LINE__);
    check(eos_song_append(&song, 9, 2), "append a second entry", __LINE__);
    check(song.length == 2, "two entries", __LINE__);
    check(song.entry[0].pattern == 4, "first slot", __LINE__);
    check(song.entry[1].bars == 2, "second entry lasts two bars", __LINE__);

    check(eos_song_set_bars(&song, 0) == false, "zero bars is refused",
          __LINE__);
    check(eos_song_set_bars(&song, 3), "set the last bar count", __LINE__);
    check(song.entry[1].bars == 3, "the last entry changed", __LINE__);

    check(eos_song_append(&song, EOS_PATTERN_SLOTS, 1) == false,
          "a slot out of range is refused", __LINE__);

    eos_song_clear(&song);
    check(song.length == 0, "clear removes the entries", __LINE__);
    check(song.loop == 1, "clear keeps the loop flag", __LINE__);
}

static void test_round_trip(void) {

    t_eos_song source;
    t_eos_song loaded;

    eos_song_init(&source);
    memcpy(source.name, "LIVE SET", 9);
    source.loop = 0;
    check(eos_song_append(&source, 7, 4), "append slot 7", __LINE__);
    check(eos_song_append(&source, 8, 2), "append slot 8", __LINE__);
    check(eos_song_append(&source, 9, 1), "append slot 9", __LINE__);
    source.entry[1].transpose = -12;
    source.entry[2].scene = 3;

    g_length = 0;
    check(eos_song_write(&source, _write, 0) == 0, "the song writes", __LINE__);
    check(g_length == (7u + 18u + 12u + 4u), "the file length is 41 bytes",
          __LINE__);

    g_at = 0;
    check(eos_song_read(&loaded, _read, 0) == 0, "the song reads back",
          __LINE__);
    check(strcmp(loaded.name, "LIVE SET") == 0, "the name survives", __LINE__);
    check(loaded.loop == 0, "the loop flag survives", __LINE__);
    check(loaded.length == 3, "three entries survive", __LINE__);
    check(loaded.entry[0].pattern == 7, "entry 0 slot", __LINE__);
    check(loaded.entry[0].bars == 4, "entry 0 bars", __LINE__);
    check(loaded.entry[1].transpose == -12, "entry 1 transpose", __LINE__);
    check(loaded.entry[2].scene == 3, "entry 2 scene", __LINE__);

    /* A flipped payload byte fails the CRC and resets the result. */
    g_bytes[12] ^= 0x01u;
    g_at = 0;
    check(eos_song_read(&loaded, _read, 0) == -5, "a bad CRC is refused",
          __LINE__);
    check(loaded.length == 0, "a refused song is reset", __LINE__);
}

static void test_limits(void) {

    t_eos_song song;
    uint8_t i;

    eos_song_init(&song);

    for (i = 0; i < EOS_SONG_ENTRIES; i++) {
        check(eos_song_append(&song, (uint8_t)(i % EOS_PATTERN_SLOTS), 1),
              "fill the song", __LINE__);
    }

    check(song.length == EOS_SONG_ENTRIES, "the song is full", __LINE__);
    check(eos_song_append(&song, 1, 1) == false, "a full song is refused",
          __LINE__);

    song.entry[0].transpose = 25;
    check(eos_song_valid(&song) == false, "a transpose out of range is invalid",
          __LINE__);
    song.entry[0].transpose = 0;
    song.entry[0].bars = 0;
    check(eos_song_valid(&song) == false, "zero bars is invalid", __LINE__);
    song.entry[0].bars = 1;
    check(eos_song_valid(&song), "the full song is valid", __LINE__);
}

/*----- Extern function implementations ------------------------------*/

void run_song(void) {

    test_entries();
    test_round_trip();
    test_limits();
}

/*----- End of file --------------------------------------------------*/
