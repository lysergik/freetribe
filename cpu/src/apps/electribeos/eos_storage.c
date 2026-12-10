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
 * @file    eos_storage.c
 *
 * @brief   Pattern load and save over a streaming file backend.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_storage.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STORAGE_PREFIX "/EOS/PAT_"
#define EOS_STORAGE_SAMPLE_PREFIX "/EOS/SMP_"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const t_eos_storage *storage;
    t_eos_file *file;
    int status;
} t_file_stream;

/* One backup and one temporary per slot, so the directory the saver writes
 * cannot exceed the arrays. */
#define EOS_STORAGE_RECOVER_MAX EOS_STORAGE_PATTERN_SLOTS

typedef struct {
    const t_eos_storage *storage;
    void *ctx;
    int status;
    uint8_t backups[EOS_STORAGE_RECOVER_MAX];
    uint8_t temps[EOS_STORAGE_RECOVER_MAX];
    uint8_t backup_count;
    uint8_t temp_count;
} t_recover;

/*----- Static function prototypes -----------------------------------*/

static int _stream_write(void *ctx, const uint8_t *data, uint32_t length);
static int _stream_read(void *ctx, uint8_t *data, uint32_t length);
static void _path(char *buffer, uint32_t size, uint8_t slot,
                  const char *prefix, const char *suffix);
static int _slot_of_suffixed(const char *name, const char *suffix);
static int _slot_of_name(const char *name);
static void _map_visit(void *user, const char *name);
static void _recover_visit(void *user, const char *name);

/*----- Extern function implementations ------------------------------*/

void eos_storage_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_PREFIX, EOS_PATTERN_FILE_EXT);
}

void eos_storage_temp_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_PREFIX, ".tmp");
}

void eos_storage_backup_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_PREFIX, ".bak");
}

void eos_storage_sample_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_SAMPLE_PREFIX, ".wav");
}

bool eos_storage_is_atomic(const t_eos_storage *storage) {

    return (storage != NULL) && (storage->rename != NULL);
}

bool eos_storage_free_space(const t_eos_storage *storage, void *ctx,
                            uint64_t *bytes) {

    uint64_t value = 0;

    if ((storage == NULL) || (storage->free_space == NULL)) {
        return false;
    }

    if (storage->free_space(ctx, &value) != 0) {
        return false;
    }

    if (bytes != NULL) {
        *bytes = value;
    }

    return true;
}

t_eos_storage_mount eos_storage_mount_status(bool present, int result) {

    if (!present) {
        return EOS_STORAGE_MOUNT_NO_CARD;
    }

    if (result == 0) {
        return EOS_STORAGE_MOUNT_OK;
    }

    if (result == EOS_STORAGE_MOUNT_RESULT_NO_FILESYSTEM) {
        return EOS_STORAGE_MOUNT_NOT_FAT;
    }

    return EOS_STORAGE_MOUNT_FAILED;
}

int eos_storage_save_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_pattern *pattern) {

    t_file_stream stream;
    char path[EOS_STORAGE_PATH_LEN];
    char temp[EOS_STORAGE_PATH_LEN];
    char backup[EOS_STORAGE_PATH_LEN];
    const char *target;
    uint64_t free_bytes;
    bool atomic;
    bool had_old = false;
    int result;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->write == NULL) || (storage->close == NULL) ||
        (pattern == NULL) || (slot >= EOS_STORAGE_PATTERN_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    /* Refuse before touching the card: a full card should not cost the file
     * that is already there. A backend that cannot report space is trusted,
     * which is what every backend did before this existed. */
    if (eos_storage_free_space(storage, ctx, &free_bytes) &&
        (free_bytes < EOS_STORAGE_MIN_FREE)) {
        return EOS_STORAGE_E_NOSPACE;
    }

    atomic = eos_storage_is_atomic(storage);

    eos_storage_path(path, sizeof(path), slot);

    if (atomic) {
        eos_storage_temp_path(temp, sizeof(temp), slot);
        target = temp;
    } else {
        target = path;
    }

    /* One save is one transaction: without this, two tasks saving different
     * slots would share PAT_007.tmp and neither would be atomic. */
    if (storage->lock != NULL) {
        storage->lock(ctx);
    }

    stream.storage = storage;
    stream.file = storage->open(ctx, target, true);
    stream.status = 0;

    if (stream.file == NULL) {
        if (storage->unlock != NULL) {
            storage->unlock(ctx);
        }
        return EOS_STORAGE_E_OPEN;
    }

    result = eos_patch_write(pattern, _stream_write, &stream);

    if (storage->close(stream.file) != 0) {
        result = EOS_STORAGE_E_CLOSE;
    }

    if (stream.status != 0) {
        result = EOS_STORAGE_E_IO;
    }

    if (result != 0) {
        if (atomic && (storage->remove != NULL)) {
            (void)storage->remove(ctx, temp);
        }
        if (storage->unlock != NULL) {
            storage->unlock(ctx);
        }
        return result;
    }

    if (atomic) {

        /* f_rename refuses to overwrite (FR_EXIST), so the old file has to
         * move aside first. The order leaves a recoverable state at every
         * point: if the power goes after the backup rename the backup is the
         * pattern; if it goes after the second rename both exist and the
         * backup is stale. eos_storage_recover() sorts out either. */
        eos_storage_backup_path(backup, sizeof(backup), slot);

        if ((storage->exists != NULL) && storage->exists(ctx, path)) {

            /* A backup next to a live pattern is stale; an unused one from
             * a save whose remove failed would make the rename below return
             * FR_EXIST and block this slot. Clear it here, never when the
             * pattern is missing: that backup is the only copy. */
            if (storage->remove != NULL) {

                (void)storage->remove(ctx, backup);

                if (storage->exists(ctx, backup)) {
                    (void)storage->remove(ctx, temp);
                    if (storage->unlock != NULL) {
                        storage->unlock(ctx);
                    }
                    return EOS_STORAGE_E_IO;
                }
            }

            if (storage->rename(ctx, path, backup) != 0) {
                (void)storage->remove(ctx, temp);
                if (storage->unlock != NULL) {
                    storage->unlock(ctx);
                }
                return EOS_STORAGE_E_IO;
            }

            had_old = true;
        }

        if (storage->rename(ctx, temp, path) != 0) {

            if (had_old) {
                (void)storage->rename(ctx, backup, path);
            }

            if (storage->remove != NULL) {
                (void)storage->remove(ctx, temp);
            }

            if (storage->unlock != NULL) {
                storage->unlock(ctx);
            }

            return EOS_STORAGE_E_IO;
        }

        if (had_old && (storage->remove != NULL)) {
            (void)storage->remove(ctx, backup);
        }
    }

    if (storage->unlock != NULL) {
        storage->unlock(ctx);
    }

    return EOS_STORAGE_OK;
}

int eos_storage_load_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_pattern *pattern) {

    /* Parse into a scratch copy, so a bad file cannot replace the live
     * pattern with defaults. The filesystem lock serialises loaders. */
    static t_eos_pattern scratch;
    t_file_stream stream;
    char path[EOS_STORAGE_PATH_LEN];
    int result;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->read == NULL) || (storage->close == NULL) ||
        (pattern == NULL) || (slot >= EOS_STORAGE_PATTERN_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_path(path, sizeof(path), slot);

    stream.storage = storage;
    stream.file = storage->open(ctx, path, false);
    stream.status = 0;

    if (stream.file == NULL) {
        return EOS_STORAGE_E_OPEN;
    }

    result = eos_patch_read(&scratch, _stream_read, &stream);

    if (storage->close(stream.file) != 0) {
        result = EOS_STORAGE_E_CLOSE;
    }

    if (stream.status != 0) {
        return EOS_STORAGE_E_IO;
    }

    if (result != 0) {
        return result;
    }

    *pattern = scratch;

    return EOS_STORAGE_OK;
}

bool eos_storage_has_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];

    if ((storage == NULL) || (storage->exists == NULL) ||
        (slot >= EOS_STORAGE_PATTERN_SLOTS)) {
        return false;
    }

    eos_storage_path(path, sizeof(path), slot);

    return storage->exists(ctx, path);
}

int eos_storage_erase_pattern(const t_eos_storage *storage, void *ctx,
                              uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];
    bool locked = false;

    if ((storage == NULL) || (storage->remove == NULL) ||
        (slot >= EOS_STORAGE_PATTERN_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    /* An atomic erase has to know whether a backup exists. A backend that
     * cannot say would let the backup restore the erased pattern. */
    if (eos_storage_is_atomic(storage) && (storage->exists == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_path(path, sizeof(path), slot);

    /* Erase is one transaction, like save: a concurrent save must not create
     * a backup after this checks for one. */
    if (storage->lock != NULL) {
        storage->lock(ctx);
        locked = true;
    }

    if (eos_storage_is_atomic(storage)) {

        char temp[EOS_STORAGE_PATH_LEN];
        char backup[EOS_STORAGE_PATH_LEN];

        eos_storage_temp_path(temp, sizeof(temp), slot);
        eos_storage_backup_path(backup, sizeof(backup), slot);

        /* Remove the backup first. If it cannot go, the live pattern is
         * still there and the erase has not half happened. A backup left
         * behind would be restored by the next recovery. */
        if ((storage->exists != NULL) && storage->exists(ctx, backup) &&
            (storage->remove(ctx, backup) != 0)) {
            if (locked && (storage->unlock != NULL)) {
                storage->unlock(ctx);
            }
            return EOS_STORAGE_E_IO;
        }

        /* A temporary is never restored; recovery only removes it. */
        (void)storage->remove(ctx, temp);
    }

    /* A slot with only a backup has no pattern file to remove. Treat a
     * missing pattern as already erased, but keep a real I/O error. */
    if ((storage->remove(ctx, path) != 0) &&
        ((storage->exists == NULL) || storage->exists(ctx, path))) {
        if (locked && (storage->unlock != NULL)) {
            storage->unlock(ctx);
        }
        return EOS_STORAGE_E_IO;
    }

    if (locked && (storage->unlock != NULL)) {
        storage->unlock(ctx);
    }

    return EOS_STORAGE_OK;
}

int eos_storage_pattern_map(const t_eos_storage *storage, void *ctx,
                            uint8_t *map, size_t bytes) {

    if ((storage == NULL) || (storage->list == NULL) || (map == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    if (bytes < ((EOS_STORAGE_PATTERN_SLOTS + 7u) / 8u)) {
        return EOS_STORAGE_E_ARG;
    }

    memset(map, 0, bytes);

    return (storage->list(ctx, _map_visit, map) == 0) ? EOS_STORAGE_OK
                                                      : EOS_STORAGE_E_IO;
}

int eos_storage_recover(const t_eos_storage *storage, void *ctx) {

    /* One recovery runs under the storage lock; keep the table off the task
     * stack. */
    static t_recover state;
    char path[EOS_STORAGE_PATH_LEN];
    char other[EOS_STORAGE_PATH_LEN];
    uint8_t i;

    if ((storage == NULL) || (storage->list == NULL) ||
        (storage->rename == NULL) || (storage->remove == NULL) ||
        (storage->exists == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    state.storage = storage;
    state.ctx = ctx;
    state.status = 0;
    state.backup_count = 0;
    state.temp_count = 0;

    /* One pass to collect, then repair with the directory closed: renaming
     * or unlinking while f_readdir walks the same directory is not
     * something FatFS promises anything about. */
    if (storage->list(ctx, _recover_visit, &state) != 0) {
        return EOS_STORAGE_E_IO;
    }

    for (i = 0; i < state.temp_count; i++) {

        eos_storage_temp_path(other, sizeof(other), state.temps[i]);

        if (storage->exists(ctx, other) &&
            (storage->remove(ctx, other) != 0)) {
            state.status = EOS_STORAGE_E_IO;
        }
    }

    for (i = 0; i < state.backup_count; i++) {

        eos_storage_path(path, sizeof(path), state.backups[i]);
        eos_storage_backup_path(other, sizeof(other), state.backups[i]);

        if (!storage->exists(ctx, path)) {

            if (storage->rename(ctx, other, path) != 0) {
                state.status = EOS_STORAGE_E_IO;
            }

        } else if (storage->remove(ctx, other) != 0) {
            state.status = EOS_STORAGE_E_IO;
        }
    }

    return state.status;
}

/*----- Static function implementations ------------------------------*/

static void _path(char *buffer, uint32_t size, uint8_t slot,
                  const char *prefix, const char *suffix) {

    uint32_t i = 0;
    uint32_t p;
    uint8_t digits[3];

    if ((buffer == NULL) || (size == 0) || (prefix == NULL) ||
        (suffix == NULL)) {
        return;
    }

    digits[0] = (uint8_t)((slot / 100) % 10);
    digits[1] = (uint8_t)((slot / 10) % 10);
    digits[2] = (uint8_t)(slot % 10);

    for (p = 0; (prefix[p] != '\0') && ((i + 1) < size); p++) {
        buffer[i++] = prefix[p];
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
 * @brief   Parse "PAT_007<suffix>" into 7, or -1.
 *
 * Only the exact shape the saver writes is accepted, so a stray
 * "PAT_07.eospat" cannot claim slot 7 by accident.
 */
static int _slot_of_suffixed(const char *name, const char *suffix) {

    size_t length;
    size_t tail;

    if ((name == NULL) || (suffix == NULL)) {
        return -1;
    }

    length = strlen(name);
    tail = strlen(suffix);

    if (length != (7u + tail)) {
        return -1;
    }

    if (strncmp(name, "PAT_", 4) != 0) {
        return -1;
    }

    if ((name[4] < '0') || (name[4] > '9') ||
        (name[5] < '0') || (name[5] > '9') ||
        (name[6] < '0') || (name[6] > '9')) {
        return -1;
    }

    if (strcmp(&name[7], suffix) != 0) {
        return -1;
    }

    return ((name[4] - '0') * 100) + ((name[5] - '0') * 10) + (name[6] - '0');
}

static int _slot_of_name(const char *name) {

    return _slot_of_suffixed(name, EOS_PATTERN_FILE_EXT);
}

static void _map_visit(void *user, const char *name) {

    uint8_t *map = (uint8_t *)user;
    int slot = _slot_of_name(name);

    if (slot < 0) {
        return;
    }

    if (slot >= EOS_STORAGE_PATTERN_SLOTS) {
        return;
    }

    map[slot >> 3] |= (uint8_t)(1u << (slot & 7u));
}

/**
 * @brief   Remember a backup or a temporary for eos_storage_recover().
 *
 * One backup and one temporary can exist per slot, so the array size is the
 * slot count. A directory that still exceeds it is reported as an I/O error
 * rather than half repaired.
 */
static void _recover_visit(void *user, const char *name) {

    t_recover *state = (t_recover *)user;
    int slot;

    if ((name == NULL) || (state == NULL)) {
        return;
    }

    slot = _slot_of_suffixed(name, ".bak");

    if (slot >= 0) {
        if (slot < EOS_STORAGE_PATTERN_SLOTS) {
            if (state->backup_count < EOS_STORAGE_RECOVER_MAX) {
                state->backups[state->backup_count++] = (uint8_t)slot;
            } else {
                state->status = EOS_STORAGE_E_IO;
            }
        }
        return;
    }

    slot = _slot_of_suffixed(name, ".tmp");

    if (slot >= 0) {
        if (slot < EOS_STORAGE_PATTERN_SLOTS) {
            if (state->temp_count < EOS_STORAGE_RECOVER_MAX) {
                state->temps[state->temp_count++] = (uint8_t)slot;
            } else {
                state->status = EOS_STORAGE_E_IO;
            }
        }
    }
}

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
