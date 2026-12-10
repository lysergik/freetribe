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
 * @file    eos_song.c
 *
 * @brief   Song defaults, entry edits and the song file format.
 *
 * File layout, little endian:
 *
 *   0  char[4]  "EOSG"
 *   4  u8       format version (1)
 *   5  u16      payload length
 *   7  payload  name[16], loop u8, count u8, entries (4 bytes each)
 *   .. u32      payload CRC32 (IEEE, over the payload only)
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_patch.h"
#include "eos_song.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SONG_VERSION 1u
#define EOS_SONG_HEADER_LEN 7u
#define EOS_SONG_TAIL_LEN 4u
#define EOS_SONG_MAX_PAYLOAD (EOS_SONG_NAME_LEN + 2u + \
                              (EOS_SONG_ENTRIES * 4u))
#define EOS_SONG_MAX_FILE (EOS_SONG_HEADER_LEN + EOS_SONG_MAX_PAYLOAD + \
                           EOS_SONG_TAIL_LEN)
#define EOS_SONG_TRANSPOSE_MAX 24

/*----- Static function prototypes -----------------------------------*/

static uint32_t _crc32(const uint8_t *data, uint32_t length);
static void _put_u16(uint8_t *out, uint16_t value);
static uint16_t _get_u16(const uint8_t *in);
static void _put_u32(uint8_t *out, uint32_t value);
static uint32_t _get_u32(const uint8_t *in);
static uint32_t _pack(const t_eos_song *song, uint8_t *out);

/*----- Static function implementations ------------------------------*/

static uint32_t _crc32(const uint8_t *data, uint32_t length) {

    uint32_t crc = 0xffffffffu;
    uint8_t bit;

    while (length-- > 0u) {

        crc ^= *data++;

        for (bit = 0; bit < 8u; bit++) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }

    return ~crc;
}

static void _put_u16(uint8_t *out, uint16_t value) {

    out[0] = (uint8_t)(value & 0xffu);
    out[1] = (uint8_t)((value >> 8) & 0xffu);
}

static uint16_t _get_u16(const uint8_t *in) {

    return (uint16_t)(in[0] | ((uint16_t)in[1] << 8));
}

static void _put_u32(uint8_t *out, uint32_t value) {

    out[0] = (uint8_t)(value & 0xffu);
    out[1] = (uint8_t)((value >> 8) & 0xffu);
    out[2] = (uint8_t)((value >> 16) & 0xffu);
    out[3] = (uint8_t)((value >> 24) & 0xffu);
}

static uint32_t _get_u32(const uint8_t *in) {

    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static uint32_t _pack(const t_eos_song *song, uint8_t *out) {

    uint8_t i;
    uint32_t pos = 0;

    memcpy(&out[pos], song->name, EOS_SONG_NAME_LEN);
    pos += EOS_SONG_NAME_LEN;
    out[pos++] = song->loop;
    out[pos++] = song->length;

    for (i = 0; i < song->length; i++) {
        out[pos++] = song->entry[i].pattern;
        out[pos++] = song->entry[i].bars;
        out[pos++] = (uint8_t)song->entry[i].transpose;
        out[pos++] = song->entry[i].scene;
    }

    return pos;
}

/*----- Extern function implementations ------------------------------*/

void eos_song_init(t_eos_song *song) {

    if (song == 0) {
        return;
    }

    memset(song, 0, sizeof(*song));
    memcpy(song->name, "SONG", 5);
    song->loop = 1;
}

bool eos_song_append(t_eos_song *song, uint8_t pattern, uint8_t bars) {

    t_eos_song_entry *entry;

    if ((song == 0) || (song->length >= EOS_SONG_ENTRIES) ||
        (pattern >= EOS_PATTERN_SLOTS)) {
        return false;
    }

    entry = &song->entry[song->length];
    entry->pattern = pattern;
    entry->bars = (bars == 0u) ? 1u : bars;
    entry->transpose = 0;
    entry->scene = 0;
    song->length++;

    return true;
}

bool eos_song_set_bars(t_eos_song *song, uint8_t bars) {

    if ((song == 0) || (song->length == 0u) || (bars == 0u)) {
        return false;
    }

    song->entry[song->length - 1u].bars = bars;

    return true;
}

void eos_song_clear(t_eos_song *song) {

    if (song == 0) {
        return;
    }

    song->length = 0;
}

bool eos_song_valid(const t_eos_song *song) {

    uint8_t i;

    if ((song == 0) || (song->length > EOS_SONG_ENTRIES) ||
        (song->loop > 1u) || (memchr(song->name, 0, EOS_SONG_NAME_LEN) == 0)) {
        return false;
    }

    for (i = 0; i < song->length; i++) {

        const t_eos_song_entry *entry = &song->entry[i];

        if ((entry->pattern >= EOS_PATTERN_SLOTS) || (entry->bars == 0u) ||
            (entry->transpose < -EOS_SONG_TRANSPOSE_MAX) ||
            (entry->transpose > EOS_SONG_TRANSPOSE_MAX) ||
            (entry->scene >= EOS_SCENE_COUNT)) {
            return false;
        }
    }

    return true;
}

uint32_t eos_song_payload_length(const t_eos_song *song) {

    if (song == 0) {
        return 0;
    }

    return EOS_SONG_NAME_LEN + 2u + ((uint32_t)song->length * 4u);
}

uint32_t eos_song_crc(const t_eos_song *song) {

    uint8_t payload[EOS_SONG_MAX_PAYLOAD];
    uint32_t length;

    if (song == 0) {
        return 0;
    }

    length = _pack(song, payload);

    return _crc32(payload, length);
}

int eos_song_write(const t_eos_song *song, t_eos_song_write_fn write,
                   void *ctx) {

    uint8_t file[EOS_SONG_MAX_FILE];
    uint8_t *payload = &file[EOS_SONG_HEADER_LEN];
    uint32_t length;
    uint32_t crc;

    if ((song == 0) || (write == 0) || (song->length > EOS_SONG_ENTRIES)) {
        return -1;
    }

    file[0] = 'E';
    file[1] = 'O';
    file[2] = 'S';
    file[3] = 'G';
    file[4] = EOS_SONG_VERSION;

    length = _pack(song, payload);
    _put_u16(&file[5], (uint16_t)length);
    crc = _crc32(payload, length);
    _put_u32(&file[EOS_SONG_HEADER_LEN + length], crc);

    return write(ctx, file, EOS_SONG_HEADER_LEN + length + EOS_SONG_TAIL_LEN);
}

int eos_song_read(t_eos_song *song, t_eos_song_read_fn read, void *ctx) {

    uint8_t file[EOS_SONG_MAX_FILE];
    uint8_t *payload = &file[EOS_SONG_HEADER_LEN];
    uint32_t length;
    uint32_t crc;
    uint8_t count;
    uint8_t i;
    uint32_t pos = 0;

    if ((song == 0) || (read == 0)) {
        return -1;
    }

    eos_song_init(song);

    if (read(ctx, file, EOS_SONG_HEADER_LEN) != 0) {
        return -1;
    }

    length = _get_u16(&file[5]);

    if ((file[0] != 'E') || (file[1] != 'O') || (file[2] != 'S') ||
        (file[3] != 'G')) {
        return -2;
    }

    if (file[4] != EOS_SONG_VERSION) {
        return -3;
    }

    if ((length < (EOS_SONG_NAME_LEN + 2u)) ||
        (length > EOS_SONG_MAX_PAYLOAD) ||
        (((length - (EOS_SONG_NAME_LEN + 2u)) % 4u) != 0u)) {
        return -4;
    }

    if (read(ctx, payload, length) != 0) {
        return -1;
    }

    if (read(ctx, &file[EOS_SONG_HEADER_LEN + length], EOS_SONG_TAIL_LEN) != 0) {
        return -1;
    }

    crc = _get_u32(&file[EOS_SONG_HEADER_LEN + length]);

    if (crc != _crc32(payload, length)) {
        return -5;
    }

    memcpy(song->name, &payload[pos], EOS_SONG_NAME_LEN);
    pos += EOS_SONG_NAME_LEN;
    song->loop = payload[pos++];
    count = payload[pos++];

    if ((count > EOS_SONG_ENTRIES) ||
        ((uint32_t)count != ((length - (EOS_SONG_NAME_LEN + 2u)) / 4u))) {
        eos_song_init(song);
        return -6;
    }

    for (i = 0; i < count; i++) {
        song->entry[i].pattern = payload[pos++];
        song->entry[i].bars = payload[pos++];
        song->entry[i].transpose = (int8_t)payload[pos++];
        song->entry[i].scene = payload[pos++];
    }

    song->length = count;

    if (!eos_song_valid(song)) {
        eos_song_init(song);
        return -6;
    }

    return 0;
}

/*----- End of file --------------------------------------------------*/
