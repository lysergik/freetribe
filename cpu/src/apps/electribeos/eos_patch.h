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
 * @file    eos_patch.h
 *
 * @brief   Project data model and the EOSP pattern file format.
 *
 * Everything a musician programs lives in one t_eos_pattern: part patches,
 * per part step data, scenes, chain and master effect settings. Patterns are
 * written to SD one file at a time, so RAM only ever holds the one being
 * edited. Files are streamed, never buffered whole.
 */

#ifndef EOS_PATCH_H
#define EOS_PATCH_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_mod.h"
#include "eos_proto.h"
#include "eos_scene.h"
#include "eos_seq.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_FILE_MAGIC0 'E'
#define EOS_FILE_MAGIC1 'O'
#define EOS_FILE_MAGIC2 'S'
#define EOS_FILE_MAGIC3 'P'
#define EOS_FILE_VERSION 1

/** Pattern slots the browser, chain and storage address. */
#define EOS_PATTERN_SLOTS 250

/**
 * eos_patch_read() result when the bytes and CRC are good but a field is
 * outside the range the engine can use.
 */
#define EOS_PATCH_E_INVALID (-10)

#define EOS_PATTERN_FILE_EXT ".eospat"
#define EOS_PROJECT_FILE_EXT ".eosproj"
#define EOS_SONG_FILE_EXT ".eosong"

/* Part engine flavours. */
enum eos_engine_type {
    EOS_ENGINE_SYNTH = 0,
    EOS_ENGINE_SAMPLER,
    EOS_ENGINE_DRUM,
    EOS_ENGINE_COUNT
};

/* Part patch flags. */
#define EOS_PART_FLAG_EXTRA_OSC 0x01
#define EOS_PART_FLAG_LATCH 0x02

/* Section tags inside the payload. */
enum eos_section_tag {
    EOS_TAG_META = 1,
    EOS_TAG_MASTER = 2,
    EOS_TAG_PARTS = 3,
    EOS_TAG_PATTERNS = 4,
    EOS_TAG_SCENES = 5,
    EOS_TAG_CHAIN = 6,
    EOS_TAG_SONG = 7
};

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t engine;
    uint8_t midi_ch;
    uint8_t flags;
    uint8_t pad;
    uint8_t scale;
    uint8_t root;
    uint8_t reserved[2];
    char name[EOS_PART_NAME_LEN];
    uint16_t p[EOS_PART_PARAM_COUNT];
    t_eos_mod_matrix mod;
} t_eos_part_patch;

typedef struct {
    uint8_t pattern;
    uint8_t bars;
} t_eos_chain_entry;

typedef struct {
    char name[EOS_PATTERN_NAME_LEN];
    uint16_t bpm;
    uint8_t swing;
    uint8_t root;
    uint8_t scale;
    uint8_t flags;
    uint16_t master[EOS_MASTER_PARAM_COUNT];
    t_eos_part_patch part[EOS_PART_COUNT];
    t_eos_part_pattern pattern[EOS_PART_COUNT];
    t_eos_scene scene[EOS_SCENE_COUNT];
    t_eos_chain_entry chain[EOS_CHAIN_MAX];
    uint8_t chain_length;
    uint8_t chain_active;
    uint8_t reserved[2];
} t_eos_pattern;

typedef struct {
    uint8_t pattern;   ///< Pattern slot.
    uint8_t repeats;   ///< 1..16; how many times the entry plays.
    int8_t transpose;  ///< Semitones, -24..+24.
    uint8_t scene;     ///< 0..EOS_SCENE_COUNT-1.
    uint8_t bars;      ///< Bars per repeat, 1..16.
} t_eos_song_entry;

typedef struct {
    char name[EOS_PATTERN_NAME_LEN];
    t_eos_song_entry entry[EOS_SONG_ENTRIES];
    uint8_t length;
    uint8_t loop;
    uint8_t reserved[2];
} t_eos_song;

/** Byte sink used by the writer. Returns 0 on success. */
typedef int (*t_eos_write_fn)(void *ctx, const uint8_t *data, uint32_t length);

/** Byte source used by the reader. Returns 0 on success. */
typedef int (*t_eos_read_fn)(void *ctx, uint8_t *data, uint32_t length);

/*----- Extern function prototypes -----------------------------------*/

void eos_patch_defaults(t_eos_pattern *pattern);
void eos_patch_part_defaults(t_eos_part_patch *part, uint8_t index);

uint16_t eos_patch_get(const t_eos_part_patch *part, uint16_t param);
void eos_patch_set(t_eos_part_patch *part, uint16_t param, int32_t value);

uint32_t eos_patch_crc(const t_eos_pattern *pattern);
uint32_t eos_patch_payload_length(const t_eos_pattern *pattern);

int eos_patch_write(const t_eos_pattern *pattern, t_eos_write_fn write,
                    void *ctx);

/**
 * Read and validate a pattern. Returns 0, a negative parse error, or
 * EOS_PATCH_E_INVALID for a well-formed file with an out-of-range field.
 * On every error the pattern is reset to defaults, never half loaded.
 */
int eos_patch_read(t_eos_pattern *pattern, t_eos_read_fn read, void *ctx);

/** True when every field is inside the range the engine can use. */
bool eos_patch_validate(const t_eos_pattern *pattern);

uint32_t eos_song_crc(const t_eos_song *song);
int eos_song_write(const t_eos_song *song, t_eos_write_fn write, void *ctx);

/**
 * Read and validate a song file. Returns 0, a negative parse error, or
 * EOS_PATCH_E_INVALID for a well-formed file with an out-of-range field.
 * On every error the song is reset, never half loaded.
 */
int eos_song_read(t_eos_song *song, t_eos_read_fn read, void *ctx);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PATCH_H */
