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
 * @file    eos_storage.c
 *
 * @brief   Pattern load and save over a streaming file backend.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "eos_storage.h"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const t_eos_storage *storage;
    t_eos_file *file;
    int status;
} t_file_stream;

/*----- Static function prototypes -----------------------------------*/

static int _stream_write(void *ctx, const uint8_t *data, uint32_t length);
static int _stream_read(void *ctx, uint8_t *data, uint32_t length);

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Build the path for a pattern slot, e.g. "/EOS/PAT_007.eospat".
 */
void eos_storage_path(char *buffer, uint32_t size, uint8_t slot) {

    static const char prefix[] = "/EOS/PAT_";
    static const char suffix[] = EOS_PATTERN_FILE_EXT;
    uint32_t i;
    uint8_t digits[3];

    if ((buffer == NULL) || (size == 0)) {
        return;
    }

    digits[0] = (uint8_t)((slot / 100) % 10);
    digits[1] = (uint8_t)((slot / 10) % 10);
    digits[2] = (uint8_t)(slot % 10);

    i = 0;

    while ((prefix[i] != '\0') && ((i + 1) < size)) {
        buffer[i] = prefix[i];
        i++;
    }

    for (uint32_t d = 0; (d < 3) && ((i + 1) < size); d++) {
        buffer[i++] = (char)('0' + digits[d]);
    }

    for (uint32_t s = 0; (suffix[s] != '\0') && ((i + 1) < size); s++) {
        buffer[i++] = suffix[s];
    }

    buffer[i] = '\0';
}

/**
 * @brief   Build the path of a sample WAV to import.
 */
void eos_storage_sample_path(char *buffer, uint32_t size, uint8_t slot) {

    static const char prefix[] = "/EOS/SMP_";
    static const char suffix[] = ".wav";
    uint32_t i = 0;
    uint8_t digits[3];

    if ((buffer == 0) || (size == 0)) {
        return;
    }

    digits[0] = (uint8_t)((slot / 100) % 10);
    digits[1] = (uint8_t)((slot / 10) % 10);
    digits[2] = (uint8_t)(slot % 10);

    while ((prefix[i] != '\0') && ((i + 1) < size)) {
        buffer[i] = prefix[i];
        i++;
    }

    for (uint32_t d = 0; (d < 3) && ((i + 1) < size); d++) {
        buffer[i++] = (char)('0' + digits[d]);
    }

    for (uint32_t s = 0; (suffix[s] != '\0') && ((i + 1) < size); s++) {
        buffer[i++] = suffix[s];
    }

    buffer[i] = '\0';
}

int eos_storage_save_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_pattern *pattern) {

    t_file_stream stream;
    char path[EOS_STORAGE_PATH_LEN];
    int result;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->write == NULL) || (storage->close == NULL)) {
        return -1;
    }

    eos_storage_path(path, sizeof(path), slot);

    stream.storage = storage;
    stream.file = storage->open(ctx, path, true);
    stream.status = 0;

    if (stream.file == NULL) {
        return -2;
    }

    result = eos_patch_write(pattern, _stream_write, &stream);

    if (storage->close(stream.file) != 0) {
        result = -5;
    }

    if (stream.status != 0) {
        return -3;
    }

    return result;
}

int eos_storage_load_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_pattern *pattern) {

    t_file_stream stream;
    char path[EOS_STORAGE_PATH_LEN];
    int result;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->read == NULL) || (storage->close == NULL)) {
        return -1;
    }

    eos_storage_path(path, sizeof(path), slot);

    stream.storage = storage;
    stream.file = storage->open(ctx, path, false);
    stream.status = 0;

    if (stream.file == NULL) {
        return -2;
    }

    result = eos_patch_read(pattern, _stream_read, &stream);

    if (storage->close(stream.file) != 0) {
        result = -5;
    }

    if (stream.status != 0) {
        return -3;
    }

    return result;
}

bool eos_storage_has_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];

    if ((storage == NULL) || (storage->exists == NULL)) {
        return false;
    }

    eos_storage_path(path, sizeof(path), slot);

    return storage->exists(ctx, path);
}

int eos_storage_erase_pattern(const t_eos_storage *storage, void *ctx,
                              uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];

    if ((storage == NULL) || (storage->remove == NULL)) {
        return -1;
    }

    eos_storage_path(path, sizeof(path), slot);

    return storage->remove(ctx, path);
}

/*----- Static function implementations ------------------------------*/

static int _stream_write(void *ctx, const uint8_t *data, uint32_t length) {

    t_file_stream *stream = (t_file_stream *)ctx;

    if ((stream == NULL) || (stream->file == NULL)) {
        return -1;
    }

    if (stream->storage->write(stream->file, data, length) != 0) {
        stream->status = -1;
        return -1;
    }

    return 0;
}

static int _stream_read(void *ctx, uint8_t *data, uint32_t length) {

    t_file_stream *stream = (t_file_stream *)ctx;

    if ((stream == NULL) || (stream->file == NULL)) {
        return -1;
    }

    if (stream->storage->read(stream->file, data, length) != 0) {
        stream->status = -1;
        return -1;
    }

    return 0;
}

/*----- End of file --------------------------------------------------*/
