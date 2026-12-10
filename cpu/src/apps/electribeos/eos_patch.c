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
 * @file    eos_patch.c
 *
 * @brief   Pattern defaults, byte exact serialisation and validation.
 *
 * File layout, little endian:
 *
 *   0  char[4]  "EOSP"
 *   4  u16      format version
 *   6  u32      payload length
 *  10  u32      payload CRC32 (IEEE, over the payload only)
 *  14  payload  tag/length framed sections
 *
 * Sections are tagged so that a newer writer can add sections without
 * breaking an older reader, and an older file still loads in a newer reader.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_param.h"
#include "eos_patch.h"
#include "eos_song.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_HEADER_LENGTH 14u
#define EOS_STEP_BYTES_FIXED 8u
#define EOS_STEP_LOCK_BYTES 3u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    t_eos_write_fn write;
    void *ctx;
    uint32_t crc;
    uint32_t length;
    bool counting;
} t_writer;

typedef struct {
    t_eos_read_fn read;
    void *ctx;
    uint32_t crc;
    uint32_t remaining;
    int status;
    bool bad;
} t_reader;

/*----- Static function prototypes -----------------------------------*/

static uint32_t _crc32_update(uint32_t crc, const uint8_t *data, uint32_t len);

static void _wr(t_writer *w, const uint8_t *data, uint32_t len);
static void _wr_u8(t_writer *w, uint8_t value);
static void _wr_u16(t_writer *w, uint16_t value);
static void _wr_u32(t_writer *w, uint32_t value);
static void _wr_bytes(t_writer *w, const void *data, uint32_t len);

static int _rd(t_reader *r, uint8_t *data, uint32_t len);
static uint8_t _rd_u8(t_reader *r);
static uint16_t _rd_u16(t_reader *r);
static uint32_t _rd_u32(t_reader *r);
static void _rd_bytes(t_reader *r, void *data, uint32_t len);

static uint32_t _step_bytes(const t_eos_step *step);
static uint32_t _pattern_bytes(const t_eos_part_pattern *pattern);

static void _write_section_header(t_writer *w, uint8_t tag, uint32_t length);
static void _write_meta(t_writer *w, const t_eos_pattern *pattern);
static void _write_master(t_writer *w, const t_eos_pattern *pattern);
static void _write_parts(t_writer *w, const t_eos_pattern *pattern);
static void _write_patterns(t_writer *w, const t_eos_pattern *pattern);
static void _write_scenes(t_writer *w, const t_eos_pattern *pattern);
static void _write_chain(t_writer *w, const t_eos_pattern *pattern);
static void _write_song_payload(t_writer *w, const t_eos_song *song);
static void _write_payload(t_writer *w, const t_eos_pattern *pattern);

static void _read_meta(t_reader *r, t_eos_pattern *pattern);
static void _read_master(t_reader *r, t_eos_pattern *pattern);
static void _read_parts(t_reader *r, t_eos_pattern *pattern);
static void _read_patterns(t_reader *r, t_eos_pattern *pattern);
static void _read_scenes(t_reader *r, t_eos_pattern *pattern);
static void _read_chain(t_reader *r, t_eos_pattern *pattern);
static void _read_song(t_reader *r, t_eos_song *song);

static uint16_t _part_mask(void);
static void _copy_name(char *dest, uint32_t size, const char *src);

/*----- Static variable definitions ----------------------------------*/

static const uint32_t g_crc_table[16] = {
    0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu, 0x76dc4190u,
    0x6b6b51f4u, 0x4db26158u, 0x5005713cu, 0xedb88320u, 0xf00f9344u,
    0xd6d6a3e8u, 0xcb61b38cu, 0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u,
    0xbdbdf21cu};

static const char *g_engine_names[EOS_ENGINE_COUNT] = {"Synth", "Sampler",
                                                       "Drum"};

/*----- Extern function implementations ------------------------------*/

void eos_patch_part_defaults(t_eos_part_patch *part, uint8_t index) {

    uint16_t i;

    if (part == NULL) {
        return;
    }

    memset(part, 0, sizeof(*part));

    part->engine = EOS_ENGINE_SYNTH;
    part->midi_ch = (uint8_t)(index % 16);
    part->pad = index;
    part->scale = 0;
    part->root = 0;

    _copy_name(part->name, EOS_PART_NAME_LEN, "Part ");
    part->name[5] = (char)('0' + ((index + 1) / 10));
    part->name[6] = (char)('0' + ((index + 1) % 10));
    part->name[7] = '\0';
    (void)g_engine_names;

    for (i = 0; i < EOS_PART_PARAM_COUNT; i++) {
        part->p[i] = eos_param_default(i);
    }

    eos_mod_init(&part->mod);
}

void eos_patch_defaults(t_eos_pattern *pattern) {

    uint8_t i;
    uint8_t s;

    if (pattern == NULL) {
        return;
    }

    memset(pattern, 0, sizeof(*pattern));

    _copy_name(pattern->name, EOS_PATTERN_NAME_LEN, "New Pattern");

    pattern->bpm = 120;
    pattern->swing = 50;
    pattern->root = 0;
    pattern->scale = 0;
    pattern->flags = 0;

    for (i = 0; i < EOS_MASTER_PARAM_COUNT; i++) {
        pattern->master[i] = (i == EOS_M_FX_MIX) ? EOS_PARAM_MAX : 512;
    }

    pattern->master[EOS_M_FX_TYPE] = EOS_FX_NONE;

    for (i = 0; i < EOS_PART_COUNT; i++) {

        eos_patch_part_defaults(&pattern->part[i], i);

        pattern->pattern[i].length = 16;
        pattern->pattern[i].play_mode = EOS_PLAY_FORWARD;
        pattern->pattern[i].shuffle = 0;
        pattern->pattern[i].root_note = 0;
        pattern->pattern[i].scale = 0;
        pattern->pattern[i].flags = 0;

        for (s = 0; s < EOS_MAX_STEPS; s++) {

            t_eos_step *step = &pattern->pattern[i].steps[s];

            step->note = 60;
            step->vel = 100;
            step->gate = 200;
            step->flags = 0;
            step->prob = EOS_PROB_ALWAYS;
            step->micro = 0;
            step->ratchet = 1;
            step->lock_count = 0;
        }
    }

    for (i = 0; i < EOS_SCENE_COUNT; i++) {
        eos_scene_defaults(&pattern->scene[i], i);
    }

    pattern->chain_length = 0;
    pattern->chain_active = 0;
}

uint16_t eos_patch_get(const t_eos_part_patch *part, uint16_t param) {

    if ((part == NULL) || (param >= EOS_PART_PARAM_COUNT)) {
        return 0;
    }

    return part->p[param];
}

void eos_patch_set(t_eos_part_patch *part, uint16_t param, int32_t value) {

    if ((part == NULL) || (param >= EOS_PART_PARAM_COUNT)) {
        return;
    }

    part->p[param] = eos_param_clamp(param, value);
}

/**
 * @brief   Check every value that can reach the engine or name a slot.
 *
 * The CRC proves the bytes are intact, not that they make sense. A hand
 * edited or hostile file can carry a MIDI channel of 200 or a chain slot
 * that does not exist. This rejects it before the parser result can replace
 * a live pattern. Fields the parser can repair safely are clamped first.
 */
bool eos_patch_validate(const t_eos_pattern *pattern) {

    static const uint8_t step_flags =
        EOS_STEP_ACTIVE | EOS_STEP_TIE | EOS_STEP_SLIDE | EOS_STEP_FILL |
        EOS_STEP_MUTED;
    uint8_t i;
    uint8_t part;
    uint8_t step;

    if (pattern == NULL) {
        return false;
    }

    if ((pattern->bpm < 20u) || (pattern->bpm > 300u) ||
        (pattern->swing > 100u) ||
        (pattern->root >= EOS_ROOT_COUNT) ||
        (pattern->scale >= EOS_SCALE_COUNT) ||
        (pattern->chain_length > EOS_CHAIN_MAX) ||
        (pattern->chain_active > 1u)) {
        return false;
    }

    for (i = 0; i < EOS_MASTER_PARAM_COUNT; i++) {

        if (i == EOS_M_FX_TYPE) {
            if (pattern->master[i] >= EOS_FX_COUNT) {
                return false;
            }
        } else if (pattern->master[i] > EOS_PARAM_MAX) {
            return false;
        }
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        const t_eos_part_patch *patch = &pattern->part[part];
        const t_eos_part_pattern *pat = &pattern->pattern[part];

        if ((patch->engine >= EOS_ENGINE_COUNT) ||
            (patch->midi_ch >= 16u) ||
            (patch->pad >= EOS_PAD_COUNT) ||
            (patch->scale >= EOS_SCALE_COUNT) ||
            (patch->root >= EOS_ROOT_COUNT)) {
            return false;
        }

        for (step = 0; step < EOS_PART_PARAM_COUNT; step++) {
            if (patch->p[step] !=
                eos_param_clamp(step, patch->p[step])) {
                return false;
            }
        }

        for (step = 0; step < EOS_MOD_SLOT_COUNT; step++) {

            const t_eos_mod_slot *slot = &patch->mod.slot[step];

            if ((slot->source >= EOS_SRC_COUNT) ||
                (slot->dest >= EOS_PART_PARAM_COUNT) ||
                ((slot->source != EOS_SRC_NONE) &&
                 !eos_param_is_mod(slot->dest)) ||
                (slot->depth < -EOS_MOD_DEPTH_MAX) ||
                (slot->depth > EOS_MOD_DEPTH_MAX)) {
                return false;
            }
        }

        if ((pat->length < 1u) || (pat->length > EOS_MAX_STEPS) ||
            (pat->play_mode >= EOS_PLAY_MODE_COUNT) ||
            (pat->shuffle > 127u) ||
            (pat->root_note >= EOS_ROOT_COUNT) ||
            (pat->scale >= EOS_SCALE_COUNT)) {
            return false;
        }

        for (step = 0; step < EOS_MAX_STEPS; step++) {

            const t_eos_step *value = &pat->steps[step];
            uint8_t lock;

            if (((value->note > 127u) && (value->note != EOS_DSP_NO_NOTE)) ||
                (value->vel < 1u) || (value->vel > 127u) ||
                (value->gate < 1u) ||
                ((value->flags & (uint8_t)~step_flags) != 0u) ||
                (value->prob > 127u) ||
                (value->micro < -24) || (value->micro > 24) ||
                (value->ratchet < 1u) ||
                (value->ratchet > EOS_RATCHET_MAX) ||
                (value->lock_count > EOS_STEP_LOCK_COUNT)) {
                return false;
            }

            for (lock = 0; lock < value->lock_count; lock++) {

                uint8_t param = value->locks[lock].param;

                if ((param >= EOS_PART_PARAM_COUNT) ||
                    (value->locks[lock].value !=
                     eos_param_clamp(param, value->locks[lock].value))) {
                    return false;
                }
            }
        }
    }

    for (i = 0; i < pattern->chain_length; i++) {
        if (pattern->chain[i].pattern >= EOS_PATTERN_SLOTS) {
            return false;
        }
    }

    return true;
}

/**
 * @brief   CRC32 of the payload, as stored in the file header.
 */
uint32_t eos_patch_crc(const t_eos_pattern *pattern) {

    t_writer writer;

    if (pattern == NULL) {
        return 0;
    }

    memset(&writer, 0, sizeof(writer));
    writer.crc = 0xffffffffu;
    writer.counting = true;

    _write_payload(&writer, pattern);

    return writer.crc ^ 0xffffffffu;
}

uint32_t eos_patch_payload_length(const t_eos_pattern *pattern) {

    t_writer writer;

    if (pattern == NULL) {
        return 0;
    }

    memset(&writer, 0, sizeof(writer));
    writer.counting = true;

    _write_payload(&writer, pattern);

    return writer.length;
}

/**
 * @brief   Stream a pattern to a byte sink.
 *
 * Writes the payload twice: once into a counter, once for real. That avoids
 * buffering the pattern (about 84 KiB) just to fill in the header.
 */
int eos_patch_write(const t_eos_pattern *pattern, t_eos_write_fn write,
                    void *ctx) {

    t_writer counter;
    t_writer writer;
    uint8_t header[EOS_HEADER_LENGTH];
    uint32_t payload_length;
    uint32_t crc;

    if ((pattern == NULL) || (write == NULL)) {
        return -1;
    }

    memset(&counter, 0, sizeof(counter));
    counter.crc = 0xffffffffu;
    counter.counting = true;
    _write_payload(&counter, pattern);

    payload_length = counter.length;
    crc = counter.crc ^ 0xffffffffu;

    header[0] = EOS_FILE_MAGIC0;
    header[1] = EOS_FILE_MAGIC1;
    header[2] = EOS_FILE_MAGIC2;
    header[3] = EOS_FILE_MAGIC3;
    header[4] = (uint8_t)(EOS_FILE_VERSION & 0xff);
    header[5] = (uint8_t)((EOS_FILE_VERSION >> 8) & 0xff);
    header[6] = (uint8_t)(payload_length & 0xff);
    header[7] = (uint8_t)((payload_length >> 8) & 0xff);
    header[8] = (uint8_t)((payload_length >> 16) & 0xff);
    header[9] = (uint8_t)((payload_length >> 24) & 0xff);
    header[10] = (uint8_t)(crc & 0xff);
    header[11] = (uint8_t)((crc >> 8) & 0xff);
    header[12] = (uint8_t)((crc >> 16) & 0xff);
    header[13] = (uint8_t)((crc >> 24) & 0xff);

    if (write(ctx, header, sizeof(header)) != 0) {
        return -2;
    }

    memset(&writer, 0, sizeof(writer));
    writer.write = write;
    writer.ctx = ctx;
    writer.crc = 0xffffffffu;

    _write_payload(&writer, pattern);

    return 0;
}

/**
 * @brief   Read a pattern from a byte source.
 *
 * On error the pattern is left in the defaults state, never half loaded.
 * A file that passes the CRC but holds an out-of-range field returns
 * EOS_PATCH_E_INVALID after the same reset.
 */
int eos_patch_read(t_eos_pattern *pattern, t_eos_read_fn read, void *ctx) {

    t_reader reader;
    uint8_t header[EOS_HEADER_LENGTH];
    uint16_t version;
    uint32_t payload_length;
    uint32_t expected_crc;
    bool seen_meta = false;

    if ((pattern == NULL) || (read == NULL)) {
        return -1;
    }

    eos_patch_defaults(pattern);

    if (read(ctx, header, sizeof(header)) != 0) {
        return -2;
    }

    if ((header[0] != EOS_FILE_MAGIC0) || (header[1] != EOS_FILE_MAGIC1) ||
        (header[2] != EOS_FILE_MAGIC2) || (header[3] != EOS_FILE_MAGIC3)) {
        return -3;
    }

    version = (uint16_t)(header[4] | (header[5] << 8));

    if ((version == 0) || (version > EOS_FILE_VERSION)) {
        return -4;
    }

    payload_length = (uint32_t)header[6] | ((uint32_t)header[7] << 8) |
                     ((uint32_t)header[8] << 16) | ((uint32_t)header[9] << 24);

    expected_crc = (uint32_t)header[10] | ((uint32_t)header[11] << 8) |
                   ((uint32_t)header[12] << 16) | ((uint32_t)header[13] << 24);

    if (payload_length < 16u) {
        return -5;
    }

    memset(&reader, 0, sizeof(reader));
    reader.read = read;
    reader.ctx = ctx;
    reader.crc = 0xffffffffu;
    reader.remaining = payload_length;

    while (reader.remaining >= 5u) {

        uint8_t tag = _rd_u8(&reader);
        uint32_t length = _rd_u32(&reader);
        uint32_t before = reader.remaining;

        switch (tag) {

        case EOS_TAG_META:
            seen_meta = true;
            _read_meta(&reader, pattern);
            break;

        case EOS_TAG_MASTER:
            _read_master(&reader, pattern);
            break;

        case EOS_TAG_PARTS:
            _read_parts(&reader, pattern);
            break;

        case EOS_TAG_PATTERNS:
            _read_patterns(&reader, pattern);
            break;

        case EOS_TAG_SCENES:
            _read_scenes(&reader, pattern);
            break;

        case EOS_TAG_CHAIN:
            _read_chain(&reader, pattern);
            break;

        default:
            break;
        }

        if (reader.bad) {
            eos_patch_defaults(pattern);
            return EOS_PATCH_E_INVALID;
        }

        if (reader.status != 0) {
            break;
        }

        /* Skip anything the reader did not consume (forward compatibility). */
        if (before >= length) {

            uint32_t consumed = before - reader.remaining;

            if (consumed < length) {
                uint8_t scratch[32];
                uint32_t skip = length - consumed;

                while ((skip > 0) && (reader.status == 0)) {
                    uint32_t chunk = (skip > sizeof(scratch)) ? sizeof(scratch)
                                                              : skip;
                    _rd(&reader, scratch, chunk);
                    skip -= chunk;
                }
            }
        } else if (length > 0) {
            reader.status = -6;
        }
    }

    if (reader.status != 0) {
        eos_patch_defaults(pattern);
        return -7;
    }

    if (reader.remaining != 0) {
        eos_patch_defaults(pattern);
        return -8;
    }

    if (!seen_meta) {
        eos_patch_defaults(pattern);
        return EOS_PATCH_E_INVALID;
    }

    if ((reader.crc ^ 0xffffffffu) != expected_crc) {
        eos_patch_defaults(pattern);
        return -9;
    }

    if (!eos_patch_validate(pattern)) {
        eos_patch_defaults(pattern);
        return EOS_PATCH_E_INVALID;
    }

    return 0;
}


uint32_t eos_song_crc(const t_eos_song *song) {

    t_writer writer;

    if (song == NULL) {
        return 0;
    }

    memset(&writer, 0, sizeof(writer));
    writer.crc = 0xffffffffu;
    writer.counting = true;

    _write_song_payload(&writer, song);

    return writer.crc ^ 0xffffffffu;
}

int eos_song_write(const t_eos_song *song, t_eos_write_fn write, void *ctx) {

    t_writer counter;
    t_writer writer;
    uint8_t header[EOS_HEADER_LENGTH];
    uint32_t payload_length;
    uint32_t crc;

    if ((song == NULL) || (write == NULL)) {
        return -1;
    }

    if (!eos_song_valid(song)) {
        return EOS_PATCH_E_INVALID;
    }

    memset(&counter, 0, sizeof(counter));
    counter.crc = 0xffffffffu;
    counter.counting = true;
    _write_song_payload(&counter, song);

    payload_length = counter.length;
    crc = counter.crc ^ 0xffffffffu;

    header[0] = EOS_FILE_MAGIC0;
    header[1] = EOS_FILE_MAGIC1;
    header[2] = EOS_FILE_MAGIC2;
    header[3] = EOS_FILE_MAGIC3;
    header[4] = (uint8_t)(EOS_FILE_VERSION & 0xff);
    header[5] = (uint8_t)((EOS_FILE_VERSION >> 8) & 0xff);
    header[6] = (uint8_t)(payload_length & 0xff);
    header[7] = (uint8_t)((payload_length >> 8) & 0xff);
    header[8] = (uint8_t)((payload_length >> 16) & 0xff);
    header[9] = (uint8_t)((payload_length >> 24) & 0xff);
    header[10] = (uint8_t)(crc & 0xff);
    header[11] = (uint8_t)((crc >> 8) & 0xff);
    header[12] = (uint8_t)((crc >> 16) & 0xff);
    header[13] = (uint8_t)((crc >> 24) & 0xff);

    if (write(ctx, header, sizeof(header)) != 0) {
        return -2;
    }

    memset(&writer, 0, sizeof(writer));
    writer.write = write;
    writer.ctx = ctx;
    writer.crc = 0xffffffffu;

    _write_song_payload(&writer, song);

    return 0;
}

int eos_song_read(t_eos_song *song, t_eos_read_fn read, void *ctx) {

    t_reader reader;
    uint8_t header[EOS_HEADER_LENGTH];
    uint16_t version;
    uint32_t payload_length;
    uint32_t expected_crc;
    bool seen_song = false;

    if ((song == NULL) || (read == NULL)) {
        return -1;
    }

    eos_song_init(song);

    if (read(ctx, header, sizeof(header)) != 0) {
        return -2;
    }

    if ((header[0] != EOS_FILE_MAGIC0) || (header[1] != EOS_FILE_MAGIC1) ||
        (header[2] != EOS_FILE_MAGIC2) || (header[3] != EOS_FILE_MAGIC3)) {
        return -3;
    }

    version = (uint16_t)(header[4] | (header[5] << 8));

    if ((version == 0) || (version > EOS_FILE_VERSION)) {
        return -4;
    }

    payload_length = (uint32_t)header[6] | ((uint32_t)header[7] << 8) |
                     ((uint32_t)header[8] << 16) | ((uint32_t)header[9] << 24);

    expected_crc = (uint32_t)header[10] | ((uint32_t)header[11] << 8) |
                   ((uint32_t)header[12] << 16) | ((uint32_t)header[13] << 24);

    if (payload_length < (2u + EOS_PATTERN_NAME_LEN + 5u)) {
        return -5;
    }

    memset(&reader, 0, sizeof(reader));
    reader.read = read;
    reader.ctx = ctx;
    reader.crc = 0xffffffffu;
    reader.remaining = payload_length;

    while (reader.remaining >= 5u) {

        uint8_t tag = _rd_u8(&reader);
        uint32_t length = _rd_u32(&reader);
        uint32_t before = reader.remaining;

        if (tag == EOS_TAG_SONG) {
            seen_song = true;
            _read_song(&reader, song);
        }

        if (reader.bad) {
            eos_song_init(song);
            return EOS_PATCH_E_INVALID;
        }

        if (reader.status != 0) {
            break;
        }

        if (before >= length) {

            uint32_t consumed = before - reader.remaining;

            if (consumed < length) {
                uint8_t scratch[32];
                uint32_t skip = length - consumed;

                while ((skip > 0) && (reader.status == 0)) {
                    uint32_t chunk = (skip > sizeof(scratch)) ? sizeof(scratch)
                                                              : skip;
                    _rd(&reader, scratch, chunk);
                    skip -= chunk;
                }
            }
        } else if (length > 0) {
            reader.status = -6;
        }
    }

    if (reader.status != 0) {
        eos_song_init(song);
        return -7;
    }

    if (reader.remaining != 0) {
        eos_song_init(song);
        return -8;
    }

    if (!seen_song) {
        eos_song_init(song);
        return EOS_PATCH_E_INVALID;
    }

    if ((reader.crc ^ 0xffffffffu) != expected_crc) {
        eos_song_init(song);
        return -9;
    }

    if (!eos_song_valid(song)) {
        eos_song_init(song);
        return EOS_PATCH_E_INVALID;
    }

    return 0;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _crc32_update(uint32_t crc, const uint8_t *data, uint32_t len) {

    uint32_t value = crc;

    while (len--) {

        value ^= *data++;

        value = (value >> 4) ^ g_crc_table[value & 0x0f];
        value = (value >> 4) ^ g_crc_table[value & 0x0f];
    }

    return value;
}

static void _wr(t_writer *w, const uint8_t *data, uint32_t len) {

    w->crc = _crc32_update(w->crc, data, len);
    w->length += len;

    if ((!w->counting) && (w->write != NULL)) {
        w->write(w->ctx, data, len);
    }
}

static void _wr_u8(t_writer *w, uint8_t value) { _wr(w, &value, 1); }

static void _wr_u16(t_writer *w, uint16_t value) {

    uint8_t bytes[2];

    bytes[0] = (uint8_t)(value & 0xff);
    bytes[1] = (uint8_t)((value >> 8) & 0xff);

    _wr(w, bytes, sizeof(bytes));
}

static void _wr_u32(t_writer *w, uint32_t value) {

    uint8_t bytes[4];

    bytes[0] = (uint8_t)(value & 0xff);
    bytes[1] = (uint8_t)((value >> 8) & 0xff);
    bytes[2] = (uint8_t)((value >> 16) & 0xff);
    bytes[3] = (uint8_t)((value >> 24) & 0xff);

    _wr(w, bytes, sizeof(bytes));
}

static void _wr_bytes(t_writer *w, const void *data, uint32_t len) {

    _wr(w, (const uint8_t *)data, len);
}

static int _rd(t_reader *r, uint8_t *data, uint32_t len) {

    if (r->status != 0) {
        return -1;
    }

    if (len > r->remaining) {
        r->status = -1;
        return -1;
    }

    if (r->read(r->ctx, data, len) != 0) {
        r->status = -2;
        return -1;
    }

    r->crc = _crc32_update(r->crc, data, len);
    r->remaining -= len;

    return 0;
}

static uint8_t _rd_u8(t_reader *r) {

    uint8_t value = 0;
    _rd(r, &value, 1);
    return value;
}

static uint16_t _rd_u16(t_reader *r) {

    uint8_t bytes[2] = {0, 0};

    if (_rd(r, bytes, sizeof(bytes)) != 0) {
        return 0;
    }

    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}

static uint32_t _rd_u32(t_reader *r) {

    uint8_t bytes[4] = {0, 0, 0, 0};

    if (_rd(r, bytes, sizeof(bytes)) != 0) {
        return 0;
    }

    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static void _rd_bytes(t_reader *r, void *data, uint32_t len) {

    _rd(r, (uint8_t *)data, len);
}

static uint32_t _step_bytes(const t_eos_step *step) {

    uint8_t locks = step->lock_count;

    if (locks > EOS_STEP_LOCK_COUNT) {
        locks = EOS_STEP_LOCK_COUNT;
    }

    return EOS_STEP_BYTES_FIXED + ((uint32_t)locks * EOS_STEP_LOCK_BYTES);
}

static uint32_t _pattern_bytes(const t_eos_part_pattern *pattern) {

    uint32_t length = 8u;
    uint8_t i;

    for (i = 0; i < EOS_MAX_STEPS; i++) {
        length += _step_bytes(&pattern->steps[i]);
    }

    return length;
}

static void _write_section_header(t_writer *w, uint8_t tag, uint32_t length) {

    _wr_u8(w, tag);
    _wr_u32(w, length);
}

static void _write_meta(t_writer *w, const t_eos_pattern *pattern) {

    uint32_t length = EOS_PATTERN_NAME_LEN + 10u;

    _write_section_header(w, EOS_TAG_META, length);

    _wr_bytes(w, pattern->name, EOS_PATTERN_NAME_LEN);
    _wr_u16(w, pattern->bpm);
    _wr_u8(w, pattern->swing);
    _wr_u8(w, pattern->root);
    _wr_u8(w, pattern->scale);
    _wr_u8(w, pattern->flags);
    _wr_u8(w, 0);
    _wr_u8(w, 0);
    _wr_u8(w, 0);
    _wr_u8(w, 0);
}

static void _write_master(t_writer *w, const t_eos_pattern *pattern) {

    uint8_t i;

    _write_section_header(w, EOS_TAG_MASTER, EOS_MASTER_PARAM_COUNT * 2u);

    for (i = 0; i < EOS_MASTER_PARAM_COUNT; i++) {
        _wr_u16(w, pattern->master[i]);
    }
}

static void _write_parts(t_writer *w, const t_eos_pattern *pattern) {

    uint8_t i;
    uint16_t p;
    uint8_t s;

    uint32_t part_length = 8u + EOS_PART_NAME_LEN + (EOS_PART_PARAM_COUNT * 2) +
                           (EOS_MOD_SLOT_COUNT * 4);

    _write_section_header(w, EOS_TAG_PARTS, part_length * EOS_PART_COUNT);

    for (i = 0; i < EOS_PART_COUNT; i++) {

        const t_eos_part_patch *part = &pattern->part[i];

        _wr_u8(w, part->engine);
        _wr_u8(w, part->midi_ch);
        _wr_u8(w, part->flags);
        _wr_u8(w, part->pad);
        _wr_u8(w, part->scale);
        _wr_u8(w, part->root);
        _wr_u8(w, 0);
        _wr_u8(w, 0);

        _wr_bytes(w, part->name, EOS_PART_NAME_LEN);

        for (p = 0; p < EOS_PART_PARAM_COUNT; p++) {
            _wr_u16(w, part->p[p]);
        }

        for (s = 0; s < EOS_MOD_SLOT_COUNT; s++) {
            _wr_u8(w, part->mod.slot[s].source);
            _wr_u8(w, part->mod.slot[s].dest);
            _wr_u16(w, (uint16_t)part->mod.slot[s].depth);
        }
    }
}

static void _write_patterns(t_writer *w, const t_eos_pattern *pattern) {

    uint32_t total = 0;
    uint8_t part;
    uint8_t i;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        total += _pattern_bytes(&pattern->pattern[part]);
    }

    _write_section_header(w, EOS_TAG_PATTERNS, total);

    for (part = 0; part < EOS_PART_COUNT; part++) {

        const t_eos_part_pattern *pat = &pattern->pattern[part];

        _wr_u8(w, pat->length);
        _wr_u8(w, pat->play_mode);
        _wr_u8(w, pat->shuffle);
        _wr_u8(w, pat->root_note);
        _wr_u8(w, pat->scale);
        _wr_u8(w, pat->flags);
        _wr_u8(w, 0);
        _wr_u8(w, 0);

        for (i = 0; i < EOS_MAX_STEPS; i++) {

            const t_eos_step *step = &pat->steps[i];
            uint8_t locks = step->lock_count;
            uint8_t l;

            if (locks > EOS_STEP_LOCK_COUNT) {
                locks = EOS_STEP_LOCK_COUNT;
            }

            _wr_u8(w, step->note);
            _wr_u8(w, step->vel);
            _wr_u8(w, step->gate);
            _wr_u8(w, step->flags);
            _wr_u8(w, step->prob);
            _wr_u8(w, (uint8_t)step->micro);
            _wr_u8(w, step->ratchet);
            _wr_u8(w, locks);

            for (l = 0; l < locks; l++) {
                _wr_u8(w, step->locks[l].param);
                _wr_u16(w, step->locks[l].value);
            }
        }
    }
}

static void _write_scenes(t_writer *w, const t_eos_pattern *pattern) {

    uint8_t i;

    uint32_t scene_length = 4u + EOS_PART_COUNT + EOS_SCENE_NAME_LEN;

    _write_section_header(w, EOS_TAG_SCENES, scene_length * EOS_SCENE_COUNT);

    for (i = 0; i < EOS_SCENE_COUNT; i++) {

        const t_eos_scene *scene = &pattern->scene[i];

        _wr_u16(w, scene->mute);
        _wr_u16(w, scene->solo);
        _wr_bytes(w, scene->trim, EOS_PART_COUNT);
        _wr_bytes(w, scene->name, EOS_SCENE_NAME_LEN);
    }
}

static void _write_chain(t_writer *w, const t_eos_pattern *pattern) {

    uint8_t length = pattern->chain_length;
    uint8_t i;

    uint32_t section = 2u + ((uint32_t)length * 2u);

    _write_section_header(w, EOS_TAG_CHAIN, section);

    _wr_u8(w, length);
    _wr_u8(w, pattern->chain_active);

    for (i = 0; i < length; i++) {
        _wr_u8(w, pattern->chain[i].pattern);
        _wr_u8(w, pattern->chain[i].bars);
    }
}


static void _write_song_payload(t_writer *w, const t_eos_song *song) {

    uint8_t length = song->length;
    uint8_t i;

    if (length > EOS_SONG_ENTRIES) {
        length = EOS_SONG_ENTRIES;
    }

    _write_section_header(w, EOS_TAG_SONG,
                          2u + EOS_PATTERN_NAME_LEN +
                              ((uint32_t)length * 5u));

    _wr_u8(w, length);
    _wr_u8(w, song->loop ? 1u : 0u);
    _wr_bytes(w, song->name, EOS_PATTERN_NAME_LEN);

    for (i = 0; i < length; i++) {
        _wr_u8(w, song->entry[i].pattern);
        _wr_u8(w, song->entry[i].repeats);
        _wr_u8(w, (uint8_t)song->entry[i].transpose);
        _wr_u8(w, song->entry[i].scene);
        _wr_u8(w, song->entry[i].bars);
    }
}

static void _write_payload(t_writer *w, const t_eos_pattern *pattern) {

    _write_meta(w, pattern);
    _write_master(w, pattern);
    _write_parts(w, pattern);
    _write_patterns(w, pattern);
    _write_scenes(w, pattern);
    _write_chain(w, pattern);
}

static void _read_meta(t_reader *r, t_eos_pattern *pattern) {

    _rd_bytes(r, pattern->name, EOS_PATTERN_NAME_LEN);
    pattern->bpm = _rd_u16(r);
    pattern->swing = _rd_u8(r);
    pattern->root = _rd_u8(r);
    pattern->scale = _rd_u8(r);
    pattern->flags = _rd_u8(r);
    _rd_u8(r);
    _rd_u8(r);
    _rd_u8(r);
    _rd_u8(r);

    pattern->name[EOS_PATTERN_NAME_LEN - 1] = '\0';

    if ((pattern->bpm < 20) || (pattern->bpm > 300)) {
        pattern->bpm = 120;
    }
}

static void _read_master(t_reader *r, t_eos_pattern *pattern) {

    uint8_t i;

    for (i = 0; i < EOS_MASTER_PARAM_COUNT; i++) {
        pattern->master[i] = _rd_u16(r);
    }
}

static void _read_parts(t_reader *r, t_eos_pattern *pattern) {

    uint8_t i;
    uint16_t p;
    uint8_t s;

    for (i = 0; i < EOS_PART_COUNT; i++) {

        t_eos_part_patch *part = &pattern->part[i];

        part->engine = _rd_u8(r);
        part->midi_ch = _rd_u8(r);
        part->flags = _rd_u8(r);
        part->pad = _rd_u8(r);
        part->scale = _rd_u8(r);
        part->root = _rd_u8(r);
        _rd_u8(r);
        _rd_u8(r);

        _rd_bytes(r, part->name, EOS_PART_NAME_LEN);
        part->name[EOS_PART_NAME_LEN - 1] = '\0';

        for (p = 0; p < EOS_PART_PARAM_COUNT; p++) {
            part->p[p] = eos_param_clamp(p, _rd_u16(r));
        }

        for (s = 0; s < EOS_MOD_SLOT_COUNT; s++) {

            uint8_t source = _rd_u8(r);
            uint8_t dest = _rd_u8(r);
            int16_t depth = (int16_t)_rd_u16(r);

            if (!eos_mod_set_slot(&part->mod, s, source, dest, depth)) {
                part->mod.slot[s].source = EOS_SRC_NONE;
                part->mod.slot[s].dest = 0;
                part->mod.slot[s].depth = 0;
            }
        }

        if (part->engine >= EOS_ENGINE_COUNT) {
            part->engine = EOS_ENGINE_SYNTH;
        }
    }
}

static void _read_patterns(t_reader *r, t_eos_pattern *pattern) {

    uint8_t part;
    uint8_t i;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        t_eos_part_pattern *pat = &pattern->pattern[part];

        pat->length = _rd_u8(r);
        pat->play_mode = _rd_u8(r);
        pat->shuffle = _rd_u8(r);
        pat->root_note = _rd_u8(r);
        pat->scale = _rd_u8(r);
        pat->flags = _rd_u8(r);
        _rd_u8(r);
        _rd_u8(r);

        if (pat->length < 1) {
            pat->length = 1;
        }

        if (pat->length > EOS_MAX_STEPS) {
            pat->length = EOS_MAX_STEPS;
        }

        if (pat->play_mode >= EOS_PLAY_MODE_COUNT) {
            pat->play_mode = EOS_PLAY_FORWARD;
        }

        for (i = 0; i < EOS_MAX_STEPS; i++) {

            t_eos_step *step = &pat->steps[i];
            uint8_t locks;
            uint8_t l;

            step->note = _rd_u8(r);
            step->vel = _rd_u8(r);
            step->gate = _rd_u8(r);
            step->flags = _rd_u8(r);
            step->prob = _rd_u8(r);
            step->micro = (int8_t)_rd_u8(r);
            step->ratchet = _rd_u8(r);
            locks = _rd_u8(r);

            if (locks > EOS_STEP_LOCK_COUNT) {
                r->bad = true;
                return;
            }

            step->lock_count = locks;

            uint8_t valid = 0;

            for (l = 0; l < locks; l++) {

                uint8_t param = _rd_u8(r);
                uint16_t value = _rd_u16(r);

                if (param >= EOS_PART_PARAM_COUNT) {
                    continue;
                }

                step->locks[valid].param = param;
                step->locks[valid].value = eos_param_clamp(param, value);
                valid++;
            }

            step->lock_count = valid;
        }
    }
}

static void _read_scenes(t_reader *r, t_eos_pattern *pattern) {

    uint16_t part_mask = _part_mask();
    uint8_t i;

    for (i = 0; i < EOS_SCENE_COUNT; i++) {

        t_eos_scene *scene = &pattern->scene[i];

        scene->mute = (uint16_t)(_rd_u16(r) & part_mask);
        scene->solo = (uint16_t)(_rd_u16(r) & part_mask);
        _rd_bytes(r, scene->trim, EOS_PART_COUNT);
        _rd_bytes(r, scene->name, EOS_SCENE_NAME_LEN);
        scene->name[EOS_SCENE_NAME_LEN - 1] = '\0';
    }
}

static void _read_chain(t_reader *r, t_eos_pattern *pattern) {

    uint8_t length = _rd_u8(r);
    uint8_t active = _rd_u8(r);
    uint8_t i;

    if (length > EOS_CHAIN_MAX) {
        length = EOS_CHAIN_MAX;
    }

    pattern->chain_length = length;
    pattern->chain_active = active;

    for (i = 0; i < length; i++) {
        pattern->chain[i].pattern = _rd_u8(r);
        pattern->chain[i].bars = _rd_u8(r);
    }
}


static void _read_song(t_reader *r, t_eos_song *song) {

    uint8_t length = _rd_u8(r);
    uint8_t loop = _rd_u8(r);
    uint8_t i;

    if (length > EOS_SONG_ENTRIES) {
        r->bad = true;
        return;
    }

    song->length = length;
    song->loop = loop ? 1u : 0u;

    _rd_bytes(r, song->name, EOS_PATTERN_NAME_LEN);
    song->name[EOS_PATTERN_NAME_LEN - 1] = '\0';

    for (i = 0; i < length; i++) {
        song->entry[i].pattern = _rd_u8(r);
        song->entry[i].repeats = _rd_u8(r);
        song->entry[i].transpose = (int8_t)_rd_u8(r);
        song->entry[i].scene = _rd_u8(r);
        song->entry[i].bars = _rd_u8(r);
    }
}

/** Low bits of a scene word that name a real part. */
static uint16_t _part_mask(void) {

    return (EOS_PART_COUNT >= 16u) ? 0xffffu
                                   : (uint16_t)((1u << EOS_PART_COUNT) - 1u);
}

static void _copy_name(char *dest, uint32_t size, const char *src) {

    uint32_t i;

    for (i = 0; (i + 1) < size; i++) {
        dest[i] = src[i];
        if (src[i] == '\0') {
            break;
        }
    }

    for (; i < size; i++) {
        dest[i] = '\0';
    }
}

/*----- End of file --------------------------------------------------*/
