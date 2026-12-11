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
#define EOS_STORAGE_SONG_PREFIX "/EOS/SONG_"
#define EOS_STORAGE_PROJECT_PREFIX "/EOS/PRJ_"
#define EOS_STORAGE_SAMPLE_PREFIX "/EOS/SMP_"
#define EOS_STORAGE_LAST_PROJECT_PATH "/EOS/PRJ.LAST"
#define EOS_STORAGE_SONG_SLOTS EOS_SONG_MAX

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const t_eos_storage *storage;
    t_eos_file *file;
    int status;
} t_file_stream;

typedef int (*t_storage_write)(const void *object, t_eos_write_fn write,
                               void *ctx);
typedef int (*t_storage_read)(void *object, t_eos_read_fn read, void *ctx);

/* One pass repairs at most this many of each; a directory with more is
 * listed again after the first batch is repaired. */
#define EOS_STORAGE_RECOVER_MAX 8

/* At eight per pass, 64 passes cover a backup and a temporary in every one
 * of the 250 slots. */
#define EOS_STORAGE_RECOVER_PASSES 64

typedef enum {
    RECOVER_PATTERN = 0,
    RECOVER_SONG,
    RECOVER_PROJECT
} t_recover_kind;

typedef struct {
    uint8_t backups[EOS_STORAGE_RECOVER_MAX];
    uint8_t temps[EOS_STORAGE_RECOVER_MAX];
    uint8_t backup_count;
    uint8_t temp_count;
    t_recover_kind kind;
} t_recover;

typedef struct {
    t_eos_project *project;
} t_collect;

/*----- Static function prototypes -----------------------------------*/

static int _stream_write(void *ctx, const uint8_t *data, uint32_t length);
static int _stream_read(void *ctx, uint8_t *data, uint32_t length);
static void _path(char *buffer, uint32_t size, uint8_t slot,
                  const char *prefix, const char *suffix);
static int _slot_of_suffixed(const char *name, const char *prefix,
                             const char *suffix);
static int _slot_of_name(const char *name);
static int _song_slot_of_name(const char *name);
static void _map_visit(void *user, const char *name);
static void _song_map_visit(void *user, const char *name);
static void _recover_visit(void *user, const char *name);
static int _recover_kind(const t_eos_storage *storage, void *ctx,
                         t_recover_kind kind);
static int _save_stream(const t_eos_storage *storage, void *ctx,
                        const char *path, const char *temp,
                        const char *backup, t_storage_write writer,
                        const void *object);
static int _load_stream(const t_eos_storage *storage, void *ctx,
                        const char *path, t_storage_read reader,
                        void *scratch, size_t size, void *object);
static int _write_pattern(const void *object, t_eos_write_fn write,
                          void *ctx);
static int _write_song(const void *object, t_eos_write_fn write, void *ctx);
static int _read_pattern(void *object, t_eos_read_fn read, void *ctx);
static int _read_song(void *object, t_eos_read_fn read, void *ctx);
static int _write_project(const void *object, t_eos_write_fn write,
                          void *ctx);
static int _read_project(void *object, t_eos_read_fn read, void *ctx);
static void _project_sample_visit(void *user, const char *name);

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

void eos_storage_song_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_SONG_PREFIX, EOS_SONG_FILE_EXT);
}

void eos_storage_song_temp_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_SONG_PREFIX, ".tmp");
}

void eos_storage_song_backup_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_SONG_PREFIX, ".bak");
}

void eos_storage_project_path(char *buffer, uint32_t size, uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_PROJECT_PREFIX,
          EOS_PROJECT_FILE_EXT);
}

void eos_storage_project_temp_path(char *buffer, uint32_t size,
                                   uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_PROJECT_PREFIX, ".tmp");
}

void eos_storage_project_backup_path(char *buffer, uint32_t size,
                                     uint8_t slot) {

    _path(buffer, size, slot, EOS_STORAGE_PROJECT_PREFIX, ".bak");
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

static int _write_pattern(const void *object, t_eos_write_fn write,
                          void *ctx) {

    return eos_patch_write((const t_eos_pattern *)object, write, ctx);
}

static int _write_song(const void *object, t_eos_write_fn write, void *ctx) {

    return eos_song_write((const t_eos_song *)object, write, ctx);
}

static int _read_pattern(void *object, t_eos_read_fn read, void *ctx) {

    return eos_patch_read((t_eos_pattern *)object, read, ctx);
}

static int _read_song(void *object, t_eos_read_fn read, void *ctx) {

    return eos_song_read((t_eos_song *)object, read, ctx);
}

static int _write_project(const void *object, t_eos_write_fn write,
                          void *ctx) {

    return eos_project_write((const t_eos_project *)object, write, ctx);
}

static int _read_project(void *object, t_eos_read_fn read, void *ctx) {

    return eos_project_read((t_eos_project *)object, read, ctx);
}

/**
 * @brief   Write an object through a temporary and rename it into place.
 *
 * The caller supplies the three paths and a writer. The sequence is the one
 * the pattern path has always used: write the temporary, move the old file
 * to the backup, rename the temporary over the live name and remove the
 * backup. A power cut between the renames leaves the backup as the only
 * copy; eos_storage_recover() repairs that for patterns, songs and projects.
 */
static int _save_stream(const t_eos_storage *storage, void *ctx,
                        const char *path, const char *temp,
                        const char *backup, t_storage_write writer,
                        const void *object) {

    t_file_stream stream;
    const char *target;
    uint64_t free_bytes;
    bool atomic;
    bool had_old = false;
    int result;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->write == NULL) || (storage->close == NULL) ||
        (path == NULL) || (temp == NULL) || (backup == NULL) ||
        (writer == NULL) || (object == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    if (eos_storage_free_space(storage, ctx, &free_bytes) &&
        (free_bytes < EOS_STORAGE_MIN_FREE)) {
        return EOS_STORAGE_E_NOSPACE;
    }

    atomic = eos_storage_is_atomic(storage);
    target = atomic ? temp : path;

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

    result = writer(object, _stream_write, &stream);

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

        if ((storage->exists != NULL) && storage->exists(ctx, path)) {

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

static int _load_stream(const t_eos_storage *storage, void *ctx,
                        const char *path, t_storage_read reader,
                        void *scratch, size_t size, void *object) {

    t_file_stream stream;
    int result;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->read == NULL) || (storage->close == NULL) ||
        (path == NULL) || (reader == NULL) || (scratch == NULL) ||
        (object == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    stream.storage = storage;
    stream.file = storage->open(ctx, path, false);
    stream.status = 0;

    if (stream.file == NULL) {
        return EOS_STORAGE_E_OPEN;
    }

    result = reader(scratch, _stream_read, &stream);

    if (storage->close(stream.file) != 0) {
        result = EOS_STORAGE_E_CLOSE;
    }

    if (stream.status != 0) {
        return EOS_STORAGE_E_IO;
    }

    if (result != 0) {
        return (result == EOS_PATCH_E_INVALID) ? EOS_STORAGE_E_FORMAT : result;
    }

    memcpy(object, scratch, size);

    return EOS_STORAGE_OK;
}

int eos_storage_save_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_pattern *pattern) {

    char path[EOS_STORAGE_PATH_LEN];
    char temp[EOS_STORAGE_PATH_LEN];
    char backup[EOS_STORAGE_PATH_LEN];

    if ((pattern == NULL) || (slot >= EOS_STORAGE_PATTERN_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_path(path, sizeof(path), slot);
    eos_storage_temp_path(temp, sizeof(temp), slot);
    eos_storage_backup_path(backup, sizeof(backup), slot);

    return _save_stream(storage, ctx, path, temp, backup, _write_pattern,
                        pattern);
}

int eos_storage_load_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_pattern *pattern) {

    static t_eos_pattern scratch;
    char path[EOS_STORAGE_PATH_LEN];

    if ((pattern == NULL) || (slot >= EOS_STORAGE_PATTERN_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_path(path, sizeof(path), slot);

    return _load_stream(storage, ctx, path, _read_pattern, &scratch,
                        sizeof(scratch), pattern);
}

int eos_storage_save_song(const t_eos_storage *storage, void *ctx,
                          uint8_t slot, const t_eos_song *song) {

    char path[EOS_STORAGE_PATH_LEN];
    char temp[EOS_STORAGE_PATH_LEN];
    char backup[EOS_STORAGE_PATH_LEN];

    if ((song == NULL) || (slot >= EOS_STORAGE_SONG_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_song_path(path, sizeof(path), slot);
    eos_storage_song_temp_path(temp, sizeof(temp), slot);
    eos_storage_song_backup_path(backup, sizeof(backup), slot);

    return _save_stream(storage, ctx, path, temp, backup, _write_song, song);
}

int eos_storage_load_song(const t_eos_storage *storage, void *ctx,
                          uint8_t slot, t_eos_song *song) {

    static t_eos_song scratch;
    char path[EOS_STORAGE_PATH_LEN];

    if ((song == NULL) || (slot >= EOS_STORAGE_SONG_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_song_path(path, sizeof(path), slot);

    return _load_stream(storage, ctx, path, _read_song, &scratch,
                        sizeof(scratch), song);
}

bool eos_storage_has_song(const t_eos_storage *storage, void *ctx,
                          uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];

    if ((storage == NULL) || (storage->exists == NULL) ||
        (slot >= EOS_STORAGE_SONG_SLOTS)) {
        return false;
    }

    eos_storage_song_path(path, sizeof(path), slot);

    return storage->exists(ctx, path);
}

int eos_storage_song_map(const t_eos_storage *storage, void *ctx,
                         uint8_t *map, size_t bytes) {

    if ((storage == NULL) || (storage->list == NULL) || (map == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    if (bytes < ((EOS_STORAGE_SONG_SLOTS + 7u) / 8u)) {
        return EOS_STORAGE_E_ARG;
    }

    memset(map, 0, bytes);

    return (storage->list(ctx, _song_map_visit, map) == 0) ? EOS_STORAGE_OK
                                                           : EOS_STORAGE_E_IO;
}

int eos_storage_save_project(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_project *project) {

    char path[EOS_STORAGE_PATH_LEN];
    char temp[EOS_STORAGE_PATH_LEN];
    char backup[EOS_STORAGE_PATH_LEN];
    int result;

    if ((project == NULL) || (slot >= EOS_STORAGE_PROJECT_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_project_path(path, sizeof(path), slot);
    _path(temp, sizeof(temp), slot, EOS_STORAGE_PROJECT_PREFIX, ".tmp");
    _path(backup, sizeof(backup), slot, EOS_STORAGE_PROJECT_PREFIX, ".bak");

    result = _save_stream(storage, ctx, path, temp, backup, _write_project,
                          project);

    if (result != EOS_STORAGE_OK) {
        return result;
    }

    return eos_storage_set_last_project(storage, ctx, slot);
}

int eos_storage_load_project(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_project *project) {

    static t_eos_project scratch;
    char path[EOS_STORAGE_PATH_LEN];

    if ((project == NULL) || (slot >= EOS_STORAGE_PROJECT_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_project_path(path, sizeof(path), slot);

    return _load_stream(storage, ctx, path, _read_project, &scratch,
                        sizeof(scratch), project);
}

bool eos_storage_has_project(const t_eos_storage *storage, void *ctx,
                             uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];

    if ((storage == NULL) || (storage->exists == NULL) ||
        (slot >= EOS_STORAGE_PROJECT_SLOTS)) {
        return false;
    }

    eos_storage_project_path(path, sizeof(path), slot);

    return storage->exists(ctx, path);
}

int eos_storage_erase_project(const t_eos_storage *storage, void *ctx,
                              uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];
    bool locked = false;

    if ((storage == NULL) || (storage->remove == NULL) ||
        (slot >= EOS_STORAGE_PROJECT_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    if (eos_storage_is_atomic(storage) && (storage->exists == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_project_path(path, sizeof(path), slot);

    if (storage->lock != NULL) {
        storage->lock(ctx);
        locked = true;
    }

    if (eos_storage_is_atomic(storage)) {

        char temp[EOS_STORAGE_PATH_LEN];
        char backup[EOS_STORAGE_PATH_LEN];

        _path(temp, sizeof(temp), slot, EOS_STORAGE_PROJECT_PREFIX, ".tmp");
        _path(backup, sizeof(backup), slot, EOS_STORAGE_PROJECT_PREFIX,
              ".bak");

        if (storage->exists(ctx, backup) &&
            (storage->remove(ctx, backup) != 0)) {
            if (locked && (storage->unlock != NULL)) {
                storage->unlock(ctx);
            }
            return EOS_STORAGE_E_IO;
        }

        (void)storage->remove(ctx, temp);
    }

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

int eos_storage_collect_project(const t_eos_storage *storage, void *ctx,
                                t_eos_project *project) {

    uint8_t patterns[(EOS_STORAGE_PATTERN_SLOTS + 7u) / 8u];
    uint8_t songs[(EOS_STORAGE_SONG_SLOTS + 7u) / 8u];
    t_collect collect;
    uint16_t slot;
    int result;

    if ((storage == NULL) || (storage->list == NULL) || (project == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    project->pattern_count = 0;
    project->song_count = 0;
    project->sample_count = 0;

    result = eos_storage_pattern_map(storage, ctx, patterns, sizeof(patterns));

    if (result != EOS_STORAGE_OK) {
        return result;
    }

    result = eos_storage_song_map(storage, ctx, songs, sizeof(songs));

    if (result != EOS_STORAGE_OK) {
        return result;
    }

    for (slot = 0; slot < EOS_STORAGE_PATTERN_SLOTS; slot++) {
        if ((patterns[slot >> 3] & (uint8_t)(1u << (slot & 7u))) != 0u) {
            (void)eos_project_add_pattern(project, (uint8_t)slot);
        }
    }

    for (slot = 0; slot < EOS_STORAGE_SONG_SLOTS; slot++) {
        if ((songs[slot >> 3] & (uint8_t)(1u << (slot & 7u))) != 0u) {
            (void)eos_project_add_song(project, (uint8_t)slot);
        }
    }

    collect.project = project;

    if (storage->list(ctx, _project_sample_visit, &collect) != 0) {
        return EOS_STORAGE_E_IO;
    }

    return EOS_STORAGE_OK;
}

int eos_storage_set_last_project(const t_eos_storage *storage, void *ctx,
                                 uint8_t slot) {

    t_file_stream stream;
    uint8_t data[2];

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->write == NULL) || (storage->close == NULL) ||
        (slot >= EOS_STORAGE_PROJECT_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    data[0] = slot;
    data[1] = (uint8_t)~slot;

    stream.storage = storage;
    stream.file = storage->open(ctx, EOS_STORAGE_LAST_PROJECT_PATH, true);
    stream.status = 0;

    if (stream.file == NULL) {
        return EOS_STORAGE_E_OPEN;
    }

    if (storage->write(stream.file, data, sizeof(data)) != 0) {
        (void)storage->close(stream.file);
        return EOS_STORAGE_E_IO;
    }

    return (storage->close(stream.file) == 0) ? EOS_STORAGE_OK
                                              : EOS_STORAGE_E_CLOSE;
}

bool eos_storage_last_project(const t_eos_storage *storage, void *ctx,
                              uint8_t *slot) {

    t_file_stream stream;
    uint8_t data[2];
    bool ok = false;

    if ((storage == NULL) || (storage->open == NULL) ||
        (storage->read == NULL) || (storage->close == NULL) ||
        (slot == NULL)) {
        return false;
    }

    stream.storage = storage;
    stream.file = storage->open(ctx, EOS_STORAGE_LAST_PROJECT_PATH, false);
    stream.status = 0;

    if (stream.file == NULL) {
        return false;
    }

    if ((storage->read(stream.file, data, sizeof(data)) == 0) &&
        (data[1] == (uint8_t)~data[0]) &&
        (data[0] < EOS_STORAGE_PROJECT_SLOTS)) {
        *slot = data[0];
        ok = true;
    }

    (void)storage->close(stream.file);

    return ok;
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

int eos_storage_erase_song(const t_eos_storage *storage, void *ctx,
                           uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];
    bool locked = false;

    if ((storage == NULL) || (storage->remove == NULL) ||
        (slot >= EOS_STORAGE_SONG_SLOTS)) {
        return EOS_STORAGE_E_ARG;
    }

    /* An atomic erase has to know whether a backup exists. A backend that
     * cannot say would let the backup restore the erased song. */
    if (eos_storage_is_atomic(storage) && (storage->exists == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    eos_storage_song_path(path, sizeof(path), slot);

    if (storage->lock != NULL) {
        storage->lock(ctx);
        locked = true;
    }

    if (eos_storage_is_atomic(storage)) {

        char temp[EOS_STORAGE_PATH_LEN];
        char backup[EOS_STORAGE_PATH_LEN];

        eos_storage_song_temp_path(temp, sizeof(temp), slot);
        eos_storage_song_backup_path(backup, sizeof(backup), slot);

        /* Remove the backup first. If it cannot go, the live song is still
         * there and the erase has not half happened. */
        if ((storage->exists != NULL) && storage->exists(ctx, backup) &&
            (storage->remove(ctx, backup) != 0)) {
            if (locked && (storage->unlock != NULL)) {
                storage->unlock(ctx);
            }
            return EOS_STORAGE_E_IO;
        }

        (void)storage->remove(ctx, temp);
    }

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

static void _recover_temp_path(char *buffer, uint32_t size,
                               t_recover_kind kind, uint8_t slot) {

    if (kind == RECOVER_SONG) {
        eos_storage_song_temp_path(buffer, size, slot);
    } else if (kind == RECOVER_PROJECT) {
        eos_storage_project_temp_path(buffer, size, slot);
    } else {
        eos_storage_temp_path(buffer, size, slot);
    }
}

static void _recover_live_path(char *buffer, uint32_t size,
                               t_recover_kind kind, uint8_t slot) {

    if (kind == RECOVER_SONG) {
        eos_storage_song_path(buffer, size, slot);
    } else if (kind == RECOVER_PROJECT) {
        eos_storage_project_path(buffer, size, slot);
    } else {
        eos_storage_path(buffer, size, slot);
    }
}

static void _recover_backup_path(char *buffer, uint32_t size,
                                 t_recover_kind kind, uint8_t slot) {

    if (kind == RECOVER_SONG) {
        eos_storage_song_backup_path(buffer, size, slot);
    } else if (kind == RECOVER_PROJECT) {
        eos_storage_project_backup_path(buffer, size, slot);
    } else {
        eos_storage_backup_path(buffer, size, slot);
    }
}

static int _recover_kind(const t_eos_storage *storage, void *ctx,
                         t_recover_kind kind) {

    char path[EOS_STORAGE_PATH_LEN];
    char other[EOS_STORAGE_PATH_LEN];
    uint8_t pass;

    /* Collect, repair, and repeat: more entries than one batch are listed
     * again after the first batch is repaired. Never rename or unlink while
     * f_readdir walks the same directory; FatFS promises nothing about it. */
    for (pass = 0; pass < EOS_STORAGE_RECOVER_PASSES; pass++) {

        t_recover state = {0};
        uint8_t i;

        state.kind = kind;

        if (storage->list(ctx, _recover_visit, &state) != 0) {
            return EOS_STORAGE_E_IO;
        }

        if ((state.backup_count == 0) && (state.temp_count == 0)) {
            return EOS_STORAGE_OK;
        }

        for (i = 0; i < state.temp_count; i++) {

            _recover_temp_path(other, sizeof(other), kind, state.temps[i]);

            if (storage->exists(ctx, other) &&
                (storage->remove(ctx, other) != 0)) {
                return EOS_STORAGE_E_IO;
            }
        }

        for (i = 0; i < state.backup_count; i++) {

            _recover_live_path(path, sizeof(path), kind, state.backups[i]);
            _recover_backup_path(other, sizeof(other), kind,
                                 state.backups[i]);

            if (!storage->exists(ctx, path)) {

                if (storage->rename(ctx, other, path) != 0) {
                    return EOS_STORAGE_E_IO;
                }

            } else if (storage->remove(ctx, other) != 0) {
                return EOS_STORAGE_E_IO;
            }
        }
    }

    return EOS_STORAGE_E_IO;
}

int eos_storage_recover(const t_eos_storage *storage, void *ctx) {

    int result;

    if ((storage == NULL) || (storage->list == NULL) ||
        (storage->rename == NULL) || (storage->remove == NULL) ||
        (storage->exists == NULL)) {
        return EOS_STORAGE_E_ARG;
    }

    result = _recover_kind(storage, ctx, RECOVER_PATTERN);

    if (result != EOS_STORAGE_OK) {
        return result;
    }

    result = _recover_kind(storage, ctx, RECOVER_SONG);

    if (result != EOS_STORAGE_OK) {
        return result;
    }

    return _recover_kind(storage, ctx, RECOVER_PROJECT);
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
 * @brief   Parse "<prefix>007<suffix>" into 7, or -1.
 *
 * Only the exact shape the saver writes is accepted, so a stray
 * "PAT_07.eospat" cannot claim slot 7 by accident.
 */
static int _slot_of_suffixed(const char *name, const char *prefix,
                             const char *suffix) {

    size_t length;
    size_t tail;
    size_t head;

    if ((name == NULL) || (prefix == NULL) || (suffix == NULL)) {
        return -1;
    }

    length = strlen(name);
    tail = strlen(suffix);
    head = strlen(prefix);

    if (length != (head + 3u + tail)) {
        return -1;
    }

    if (strncmp(name, prefix, head) != 0) {
        return -1;
    }

    if ((name[head] < '0') || (name[head] > '9') ||
        (name[head + 1u] < '0') || (name[head + 1u] > '9') ||
        (name[head + 2u] < '0') || (name[head + 2u] > '9')) {
        return -1;
    }

    if (strcmp(&name[head + 3u], suffix) != 0) {
        return -1;
    }

    return ((name[head] - '0') * 100) + ((name[head + 1u] - '0') * 10) +
           (name[head + 2u] - '0');
}

static int _slot_of_name(const char *name) {

    return _slot_of_suffixed(name, "PAT_", EOS_PATTERN_FILE_EXT);
}

static int _song_slot_of_name(const char *name) {

    return _slot_of_suffixed(name, "SONG_", EOS_SONG_FILE_EXT);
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

static void _project_sample_visit(void *user, const char *name) {

    t_collect *collect = (t_collect *)user;
    int slot;

    if ((collect == NULL) || (collect->project == NULL)) {
        return;
    }

    slot = _slot_of_suffixed(name, "SMP_", ".wav");

    if ((slot >= 0) && (slot < EOS_PROJECT_SAMPLE_MAX)) {
        (void)eos_project_add_sample(collect->project, (uint8_t)slot);
    }
}

static void _song_map_visit(void *user, const char *name) {

    uint8_t *map = (uint8_t *)user;
    int slot = _song_slot_of_name(name);

    if (slot < 0) {
        return;
    }

    if (slot >= EOS_STORAGE_SONG_SLOTS) {
        return;
    }

    map[slot >> 3] |= (uint8_t)(1u << (slot & 7u));
}

/**
 * @brief   Remember a backup or a temporary for eos_storage_recover().
 *
 * Remember up to EOS_STORAGE_RECOVER_MAX of each; the caller lists again
 * after repairing that batch, so more are not lost.
 */
static void _recover_visit(void *user, const char *name) {

    t_recover *state = (t_recover *)user;
    const char *prefix;
    uint8_t slots;
    int slot;

    if ((name == NULL) || (state == NULL)) {
        return;
    }

    if (state->kind == RECOVER_SONG) {
        prefix = "SONG_";
        slots = EOS_STORAGE_SONG_SLOTS;
    } else if (state->kind == RECOVER_PROJECT) {
        prefix = "PRJ_";
        slots = EOS_STORAGE_PROJECT_SLOTS;
    } else {
        prefix = "PAT_";
        slots = EOS_STORAGE_PATTERN_SLOTS;
    }

    slot = _slot_of_suffixed(name, prefix, ".bak");

    if (slot >= 0) {
        if ((slot < slots) && (state->backup_count < EOS_STORAGE_RECOVER_MAX)) {
            state->backups[state->backup_count++] = (uint8_t)slot;
        }
        return;
    }

    slot = _slot_of_suffixed(name, prefix, ".tmp");

    if (slot >= 0) {
        if ((slot < slots) && (state->temp_count < EOS_STORAGE_RECOVER_MAX)) {
            state->temps[state->temp_count++] = (uint8_t)slot;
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
