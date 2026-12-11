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
 along with this program.  If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    eos_project.c
 *
 * @brief   Project model and its fixed-layout, CRC checked file.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_project.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_PROJECT_MAGIC0 'E'
#define EOS_PROJECT_MAGIC1 'O'
#define EOS_PROJECT_MAGIC2 'S'
#define EOS_PROJECT_MAGIC3 'P'
#define EOS_PROJECT_MAGIC4 'R'
#define EOS_PROJECT_MAGIC5 'O'
#define EOS_PROJECT_MAGIC6 'J'
#define EOS_PROJECT_MAGIC7 '1'

#define EOS_PROJECT_BPM_MIN 20u
#define EOS_PROJECT_BPM_MAX 300u
#define EOS_PROJECT_ROOT_MAX 12u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    t_eos_write_fn write;
    void *ctx;
    uint32_t crc;
    int status;
} t_project_writer;

typedef struct {
    t_eos_read_fn read;
    void *ctx;
    uint32_t crc;
    bool bad;
} t_project_reader;

/*----- Static function prototypes -----------------------------------*/

static uint32_t _crc32_byte(uint32_t crc, uint8_t byte);
static void _write_raw(t_project_writer *writer, uint8_t byte);
static void _write_raw16(t_project_writer *writer, uint16_t value);
static void _write_raw32(t_project_writer *writer, uint32_t value);
static void _write8(t_project_writer *writer, uint8_t value);
static void _write16(t_project_writer *writer, uint16_t value);
static void _write_bytes(t_project_writer *writer, const uint8_t *data,
                         uint32_t length);
static uint8_t _read_raw(t_project_reader *reader);
static uint16_t _read_raw16(t_project_reader *reader);
static uint32_t _read_raw32(t_project_reader *reader);
static uint8_t _read8(t_project_reader *reader);
static uint16_t _read16(t_project_reader *reader);
static void _read_bytes(t_project_reader *reader, uint8_t *data,
                        uint32_t length);

/*----- Extern function implementations ------------------------------*/

void eos_project_init(t_eos_project *project) {

    if (project == NULL) {
        return;
    }

    memset(project, 0, sizeof(*project));
    memcpy(project->name, "PROJECT", 7u);
    project->bpm = 120u;
}

bool eos_project_add_pattern(t_eos_project *project, uint8_t slot) {

    uint16_t i;

    if ((project == NULL) || (slot >= EOS_PROJECT_PATTERN_MAX)) {
        return false;
    }

    for (i = 0; i < project->pattern_count; i++) {
        if (project->patterns[i] == slot) {
            return true;
        }
    }

    if (project->pattern_count >= EOS_PROJECT_PATTERN_MAX) {
        return false;
    }

    project->patterns[project->pattern_count++] = slot;

    return true;
}

bool eos_project_add_song(t_eos_project *project, uint8_t slot) {

    uint8_t i;

    if ((project == NULL) || (slot >= EOS_PROJECT_SONG_MAX)) {
        return false;
    }

    for (i = 0; i < project->song_count; i++) {
        if (project->songs[i] == slot) {
            return true;
        }
    }

    if (project->song_count >= EOS_PROJECT_SONG_MAX) {
        return false;
    }

    project->songs[project->song_count++] = slot;

    return true;
}

bool eos_project_add_sample(t_eos_project *project, uint8_t slot) {

    uint8_t i;

    if ((project == NULL) || (slot >= EOS_PROJECT_SAMPLE_MAX)) {
        return false;
    }

    for (i = 0; i < project->sample_count; i++) {
        if (project->samples[i] == slot) {
            return true;
        }
    }

    if (project->sample_count >= EOS_PROJECT_SAMPLE_MAX) {
        return false;
    }

    project->samples[project->sample_count++] = slot;

    return true;
}

bool eos_project_valid(const t_eos_project *project) {

    uint16_t i;

    if (project == NULL) {
        return false;
    }

    if (memchr(project->name, '\0', sizeof(project->name)) == NULL) {
        return false;
    }

    if (project->name[0] == '\0') {
        return false;
    }

    if ((project->bpm < EOS_PROJECT_BPM_MIN) ||
        (project->bpm > EOS_PROJECT_BPM_MAX)) {
        return false;
    }

    if ((project->root >= EOS_PROJECT_ROOT_MAX) ||
        (project->scale >= EOS_PROJECT_SCALE_MAX)) {
        return false;
    }

    if (project->pattern_count > EOS_PROJECT_PATTERN_MAX) {
        return false;
    }

    for (i = 0; i < project->pattern_count; i++) {
        if (project->patterns[i] >= EOS_PROJECT_PATTERN_MAX) {
            return false;
        }
    }

    if (project->song_count > EOS_PROJECT_SONG_MAX) {
        return false;
    }

    for (i = 0; i < project->song_count; i++) {
        if (project->songs[i] >= EOS_PROJECT_SONG_MAX) {
            return false;
        }
    }

    if (project->sample_count > EOS_PROJECT_SAMPLE_MAX) {
        return false;
    }

    for (i = 0; i < project->sample_count; i++) {
        if (project->samples[i] >= EOS_PROJECT_SAMPLE_MAX) {
            return false;
        }
    }

    return true;
}

int eos_project_write(const t_eos_project *project, t_eos_write_fn write,
                      void *ctx) {

    static const uint8_t magic[8] = {
        EOS_PROJECT_MAGIC0, EOS_PROJECT_MAGIC1, EOS_PROJECT_MAGIC2,
        EOS_PROJECT_MAGIC3, EOS_PROJECT_MAGIC4, EOS_PROJECT_MAGIC5,
        EOS_PROJECT_MAGIC6, EOS_PROJECT_MAGIC7
    };
    t_project_writer writer;
    char name[EOS_PATTERN_NAME_LEN];
    uint8_t i;

    if ((project == NULL) || (write == NULL)) {
        return -1;
    }

    if (!eos_project_valid(project)) {
        return EOS_PATCH_E_INVALID;
    }

    memset(&writer, 0, sizeof(writer));
    writer.write = write;
    writer.ctx = ctx;
    writer.crc = 0xffffffffu;

    for (i = 0; i < sizeof(magic); i++) {
        _write_raw(&writer, magic[i]);
    }

    _write_raw16(&writer, (uint16_t)EOS_PROJECT_FORMAT_VERSION);
    _write_raw16(&writer, (uint16_t)EOS_PROJECT_PAYLOAD_LEN);

    memcpy(name, project->name, sizeof(name));
    name[sizeof(name) - 1u] = '\0';
    _write_bytes(&writer, (const uint8_t *)name, sizeof(name));

    _write16(&writer, project->bpm);
    _write8(&writer, project->root);
    _write8(&writer, project->scale);
    _write16(&writer, project->pattern_count);
    _write_bytes(&writer, project->patterns, EOS_PROJECT_PATTERN_MAX);
    _write8(&writer, project->song_count);
    _write_bytes(&writer, project->songs, EOS_PROJECT_SONG_MAX);
    _write8(&writer, project->sample_count);
    _write_bytes(&writer, project->samples, EOS_PROJECT_SAMPLE_MAX);

    _write_raw32(&writer, writer.crc ^ 0xffffffffu);

    return writer.status;
}

int eos_project_read(t_eos_project *project, t_eos_read_fn read, void *ctx) {

    t_project_reader reader;
    t_eos_project scratch;
    uint8_t magic[8];
    uint8_t i;
    uint16_t version;
    uint16_t length;
    uint32_t expected;

    if ((project == NULL) || (read == NULL)) {
        return -1;
    }

    eos_project_init(project);

    memset(&reader, 0, sizeof(reader));
    reader.read = read;
    reader.ctx = ctx;
    reader.crc = 0xffffffffu;

    for (i = 0; i < sizeof(magic); i++) {
        magic[i] = _read_raw(&reader);
    }

    version = _read_raw16(&reader);
    length = _read_raw16(&reader);

    if (reader.bad) {
        return -2;
    }

    if ((magic[0] != EOS_PROJECT_MAGIC0) ||
        (magic[1] != EOS_PROJECT_MAGIC1) ||
        (magic[2] != EOS_PROJECT_MAGIC2) ||
        (magic[3] != EOS_PROJECT_MAGIC3) ||
        (magic[4] != EOS_PROJECT_MAGIC4) ||
        (magic[5] != EOS_PROJECT_MAGIC5) ||
        (magic[6] != EOS_PROJECT_MAGIC6) ||
        (magic[7] != EOS_PROJECT_MAGIC7)) {
        return -3;
    }

    if (version != EOS_PROJECT_FORMAT_VERSION) {
        return -4;
    }

    if (length != EOS_PROJECT_PAYLOAD_LEN) {
        return -5;
    }

    eos_project_init(&scratch);

    _read_bytes(&reader, (uint8_t *)scratch.name, sizeof(scratch.name));
    scratch.name[sizeof(scratch.name) - 1u] = '\0';
    scratch.bpm = _read16(&reader);
    scratch.root = _read8(&reader);
    scratch.scale = _read8(&reader);
    scratch.pattern_count = _read16(&reader);
    _read_bytes(&reader, scratch.patterns, EOS_PROJECT_PATTERN_MAX);
    scratch.song_count = _read8(&reader);
    _read_bytes(&reader, scratch.songs, EOS_PROJECT_SONG_MAX);
    scratch.sample_count = _read8(&reader);
    _read_bytes(&reader, scratch.samples, EOS_PROJECT_SAMPLE_MAX);

    if (reader.bad) {
        return -2;
    }

    expected = _read_raw32(&reader);

    if (reader.bad) {
        return -2;
    }

    if ((reader.crc ^ 0xffffffffu) != expected) {
        return -6;
    }

    if (!eos_project_valid(&scratch)) {
        return EOS_PATCH_E_INVALID;
    }

    *project = scratch;

    return 0;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _crc32_byte(uint32_t crc, uint8_t byte) {

    uint8_t bit;

    crc ^= byte;

    for (bit = 0; bit < 8u; bit++) {
        crc = (crc & 1u) ? ((crc >> 1) ^ 0xedb88320u) : (crc >> 1);
    }

    return crc;
}

static void _write_raw(t_project_writer *writer, uint8_t byte) {

    if ((writer->status != 0) || (writer->write == NULL)) {
        return;
    }

    if (writer->write(writer->ctx, &byte, 1u) != 0) {
        writer->status = -1;
    }
}

static void _write_raw16(t_project_writer *writer, uint16_t value) {

    _write_raw(writer, (uint8_t)(value & 0xffu));
    _write_raw(writer, (uint8_t)((value >> 8) & 0xffu));
}

static void _write_raw32(t_project_writer *writer, uint32_t value) {

    _write_raw(writer, (uint8_t)(value & 0xffu));
    _write_raw(writer, (uint8_t)((value >> 8) & 0xffu));
    _write_raw(writer, (uint8_t)((value >> 16) & 0xffu));
    _write_raw(writer, (uint8_t)((value >> 24) & 0xffu));
}

static void _write8(t_project_writer *writer, uint8_t value) {

    writer->crc = _crc32_byte(writer->crc, value);
    _write_raw(writer, value);
}

static void _write16(t_project_writer *writer, uint16_t value) {

    _write8(writer, (uint8_t)(value & 0xffu));
    _write8(writer, (uint8_t)((value >> 8) & 0xffu));
}

static void _write_bytes(t_project_writer *writer, const uint8_t *data,
                         uint32_t length) {

    uint32_t i;

    for (i = 0; i < length; i++) {
        _write8(writer, data[i]);
    }
}

static uint8_t _read_raw(t_project_reader *reader) {

    uint8_t byte = 0;

    if (reader->bad || (reader->read == NULL)) {
        reader->bad = true;
        return 0;
    }

    if (reader->read(reader->ctx, &byte, 1u) != 0) {
        reader->bad = true;
        return 0;
    }

    return byte;
}

static uint16_t _read_raw16(t_project_reader *reader) {

    uint16_t low = _read_raw(reader);
    uint16_t high = _read_raw(reader);

    return (uint16_t)(low | (high << 8));
}

static uint32_t _read_raw32(t_project_reader *reader) {

    uint32_t b0 = _read_raw(reader);
    uint32_t b1 = _read_raw(reader);
    uint32_t b2 = _read_raw(reader);
    uint32_t b3 = _read_raw(reader);

    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

static uint8_t _read8(t_project_reader *reader) {

    uint8_t value = _read_raw(reader);

    reader->crc = _crc32_byte(reader->crc, value);

    return value;
}

static uint16_t _read16(t_project_reader *reader) {

    uint16_t low = _read8(reader);
    uint16_t high = _read8(reader);

    return (uint16_t)(low | (high << 8));
}

static void _read_bytes(t_project_reader *reader, uint8_t *data,
                        uint32_t length) {

    uint32_t i;

    for (i = 0; i < length; i++) {
        data[i] = _read8(reader);
    }
}

/*----- End of file --------------------------------------------------*/
