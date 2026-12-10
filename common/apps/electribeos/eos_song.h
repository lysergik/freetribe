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
 * @file    eos_song.h
 *
 * @brief   A song: the ordered list of patterns the transport plays.
 *
 * The chain belongs to the song, not to a pattern. A chain is the song's
 * entry list, so saving or copying a pattern never carries another
 * pattern's running order with it. Each entry names a pattern slot, a bar
 * count, a transpose and a scene.
 */

#ifndef EOS_SONG_H
#define EOS_SONG_H

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

#define EOS_SONG_ENTRIES 64
#define EOS_SONG_NAME_LEN 16
#define EOS_SONG_FILE_EXT ".eossong"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t pattern;   ///< Pattern slot, 0..EOS_PATTERN_SLOTS-1.
    uint8_t bars;      ///< Bars before the next entry, 1..255.
    int8_t transpose;  ///< Semitones, -24..24.
    uint8_t scene;     ///< Scene, 0..EOS_SCENE_COUNT-1.
} t_eos_song_entry;

typedef struct {
    char name[EOS_SONG_NAME_LEN];
    uint8_t length;  ///< Used entries, 0..EOS_SONG_ENTRIES.
    uint8_t loop;    ///< 1 plays the last entry into the first.
    t_eos_song_entry entry[EOS_SONG_ENTRIES];
} t_eos_song;

/** Byte sink for the writer. Returns 0 on success. */
typedef int (*t_eos_song_write_fn)(void *ctx, const uint8_t *data,
                                   uint32_t length);

/** Byte source for the reader. Returns 0 on success. */
typedef int (*t_eos_song_read_fn)(void *ctx, uint8_t *data, uint32_t length);

/*----- Extern function prototypes -----------------------------------*/

/** Fill a song with the defaults: name "SONG", loop on, no entries. */
void eos_song_init(t_eos_song *song);

/** Append one entry. Refuses a full song or a pattern slot out of range. */
bool eos_song_append(t_eos_song *song, uint8_t pattern, uint8_t bars);

/** Set the bar count of the last entry. Refuses an empty song. */
bool eos_song_set_bars(t_eos_song *song, uint8_t bars);

/** Remove every entry. The name and the loop flag stay. */
void eos_song_clear(t_eos_song *song);

/** True when every used value is in range and the name is terminated. */
bool eos_song_valid(const t_eos_song *song);

uint32_t eos_song_payload_length(const t_eos_song *song);
uint32_t eos_song_crc(const t_eos_song *song);

/** Write the whole song file, header and checksum included. */
int eos_song_write(const t_eos_song *song, t_eos_song_write_fn write,
                   void *ctx);

/**
 * Read a song file. Returns 0, a negative parse error, or -6 for a
 * well-formed file with an out-of-range field. On error the song is reset.
 */
int eos_song_read(t_eos_song *song, t_eos_song_read_fn read, void *ctx);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SONG_H */
