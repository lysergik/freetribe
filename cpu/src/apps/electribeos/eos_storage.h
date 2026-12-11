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
 * @file    eos_storage.h
 *
 * @brief   Streaming pattern storage on a pluggable file backend.
 *
 * The kernel has no SD card driver yet, so the backend is injected. On the
 * device it wraps FatFS; in tests it is a memory backend. Nothing here
 * buffers a whole pattern.
 *
 * A save is atomic when the backend can rename: the pattern is written to
 * `PAT_nnn.tmp`, closed, and only then renamed over `PAT_nnn.eospat`. A
 * failure at any point leaves the old file in place and removes the
 * temporary, so a card pulled mid-save costs the new pattern and not the one
 * that was already there. Backends without rename (the RAM backend in the
 * suite before this was written) still work, they are just not atomic, and
 * eos_storage_is_atomic() says so.
 */

#ifndef EOS_STORAGE_H
#define EOS_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "eos_patch.h"
#include "eos_project.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STORAGE_PATH_LEN 32
#define EOS_STORAGE_PATTERN_SLOTS EOS_PATTERN_SLOTS
#define EOS_STORAGE_PROJECT_SLOTS EOS_PROJECT_SLOTS
#define EOS_STORAGE_DIR "/EOS"

/**
 * @brief   Free space a save refuses to go below, in bytes.
 *
 * A pattern is a few kilobytes and a FAT cluster is at most 32. It is not a
 * size measurement: it is the line below which the card is full enough that
 * writing another file is a bad idea, and it exists so the caller gets a
 * clean refusal instead of a half written file.
 */
#define EOS_STORAGE_MIN_FREE 65536u

/*----- Typedefs -----------------------------------------------------*/

typedef struct t_eos_file t_eos_file;

typedef struct {
    const char *name;
    t_eos_file *(*open)(void *ctx, const char *path, bool write);
    int (*read)(t_eos_file *file, uint8_t *data, uint32_t length);
    int (*write)(t_eos_file *file, const uint8_t *data, uint32_t length);
    int (*close)(t_eos_file *file);
    bool (*exists)(void *ctx, const char *path);
    int (*remove)(void *ctx, const char *path);
    /** Optional: rename `from` over `to`, replacing it. NULL disables atomic
     *  saves. */
    int (*rename)(void *ctx, const char *from, const char *to);
    /** Optional: report free bytes. Returns 0 and fills `bytes`, or -1 when
     *  the backend cannot tell. */
    int (*free_space)(void *ctx, uint64_t *bytes);
    /** Optional: call `visit` for every file in the storage directory. */
    int (*list)(void *ctx, void (*visit)(void *user, const char *name),
                void *user);
    /** Optional: hold the medium for a whole transaction. Both or neither. */
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
} t_eos_storage;

/** What a storage call returns. Negative on failure, as before, but named. */
typedef enum {
    EOS_STORAGE_OK = 0,
    EOS_STORAGE_E_ARG = -1,
    EOS_STORAGE_E_OPEN = -2,
    EOS_STORAGE_E_IO = -3,
    EOS_STORAGE_E_FORMAT = -4,
    EOS_STORAGE_E_CLOSE = -5,
    EOS_STORAGE_E_NOSPACE = -6,
} t_eos_storage_status;

/** Why the storage medium cannot be used. */
typedef enum {
    EOS_STORAGE_MOUNT_OK = 0,
    EOS_STORAGE_MOUNT_NO_CARD,
    EOS_STORAGE_MOUNT_NOT_FAT,
    EOS_STORAGE_MOUNT_FAILED
} t_eos_storage_mount;

/**
 * A medium without a FAT volume. The FatFS wrapper passes `-FRESULT`, so this
 * is `-FR_NO_FILESYSTEM`; the wrapper asserts the two values stay equal.
 */
#define EOS_STORAGE_MOUNT_RESULT_NO_FILESYSTEM (-13)

/** Called once per file name found by the backend. */
typedef void (*t_eos_storage_visit)(void *user, const char *name);

/*----- Extern function prototypes -----------------------------------*/

/** Path of a pattern, e.g. "/EOS/PAT_007.eospat". */
void eos_storage_path(char *buffer, uint32_t size, uint8_t slot);

/** Path the temporary a save writes before renaming it into place. */
void eos_storage_temp_path(char *buffer, uint32_t size, uint8_t slot);

/** Path the previous pattern is moved to while a new one takes its place. */
void eos_storage_backup_path(char *buffer, uint32_t size, uint8_t slot);

/** Path of a sample source WAV, e.g. "/EOS/SMP_007.wav". */
void eos_storage_sample_path(char *buffer, uint32_t size, uint8_t slot);

/** Path of a song, e.g. "/EOS/SONG_007.eosong". */
void eos_storage_song_path(char *buffer, uint32_t size, uint8_t slot);

/** Temporary path a song save writes before renaming it into place. */
void eos_storage_song_temp_path(char *buffer, uint32_t size, uint8_t slot);

/** Path the previous song is moved to while a new one takes its place. */
void eos_storage_song_backup_path(char *buffer, uint32_t size, uint8_t slot);

/** True when this backend can save atomically (it has a rename). */
bool eos_storage_is_atomic(const t_eos_storage *storage);

/** Free bytes on the medium, or false when the backend cannot tell. */
bool eos_storage_free_space(const t_eos_storage *storage, void *ctx,
                            uint64_t *bytes);

/** Turn a mount result into the reason the panel shows. */
t_eos_storage_mount eos_storage_mount_status(bool present, int result);

int eos_storage_save_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_pattern *pattern);
int eos_storage_load_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_pattern *pattern);
bool eos_storage_has_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot);
/**
 * Erase a pattern and its backup. The call holds the storage lock for the
 * whole transaction. An atomic backend must also provide `exists`; erase
 * refuses one that cannot tell a backup from no file.
 */
int eos_storage_erase_pattern(const t_eos_storage *storage, void *ctx,
                              uint8_t slot);

/** Erase a song and its backup; the same transaction rules as a pattern. */
int eos_storage_erase_song(const t_eos_storage *storage, void *ctx,
                           uint8_t slot);

/**
 * @brief   Mark which slots hold a pattern.
 *
 * `map` is EOS_STORAGE_PATTERN_SLOTS bits, least significant bit of byte 0
 * is slot 0. Files that do not parse as a pattern name are ignored. Returns
 * EOS_STORAGE_OK, or EOS_STORAGE_E_ARG when the backend cannot list.
 */
int eos_storage_pattern_map(const t_eos_storage *storage, void *ctx,
                            uint8_t *map, size_t bytes);

int eos_storage_save_song(const t_eos_storage *storage, void *ctx,
                          uint8_t slot, const t_eos_song *song);
int eos_storage_load_song(const t_eos_storage *storage, void *ctx,
                          uint8_t slot, t_eos_song *song);
bool eos_storage_has_song(const t_eos_storage *storage, void *ctx,
                          uint8_t slot);

/**
 * @brief   Mark which slots hold a song.
 *
 * `map` is EOS_SONG_MAX bits, least significant bit of byte 0 is slot 0.
 * Files that do not parse as a song name are ignored. Returns
 * EOS_STORAGE_OK, or EOS_STORAGE_E_ARG when the backend cannot list or the
 * map is too small.
 */
int eos_storage_song_map(const t_eos_storage *storage, void *ctx,
                         uint8_t *map, size_t bytes);

/** Path of a project, e.g. "/EOS/PRJ_003.eosproj". */
void eos_storage_project_path(char *buffer, uint32_t size, uint8_t slot);

void eos_storage_project_temp_path(char *buffer, uint32_t size,
                                   uint8_t slot);
void eos_storage_project_backup_path(char *buffer, uint32_t size,
                                     uint8_t slot);

/** Save a project with the same temporary, backup and rename order as a
 *  pattern or a song. A successful save becomes the last project the next
 *  boot loads. */
int eos_storage_save_project(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_project *project);
int eos_storage_load_project(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_project *project);
bool eos_storage_has_project(const t_eos_storage *storage, void *ctx,
                             uint8_t slot);

/** Erase a project and its backup, with the same rules as a pattern. */
int eos_storage_erase_project(const t_eos_storage *storage, void *ctx,
                              uint8_t slot);

/**
 * @brief   Fill a project's lists from the card.
 *
 * Patterns come from eos_storage_pattern_map(), songs from
 * eos_storage_song_map(), and samples from the file names the backend lists
 * (SMP_nnn.wav). The name, tempo and key already in `project` are kept.
 * Returns EOS_STORAGE_OK, EOS_STORAGE_E_ARG when the backend cannot list, or
 * EOS_STORAGE_E_IO.
 */
int eos_storage_collect_project(const t_eos_storage *storage, void *ctx,
                                t_eos_project *project);

/** Remember the project the next boot loads, or read it back. The pointer
 *  is two bytes with a complement, so a torn write is refused. */
int eos_storage_set_last_project(const t_eos_storage *storage, void *ctx,
                                 uint8_t slot);
bool eos_storage_last_project(const t_eos_storage *storage, void *ctx,
                              uint8_t *slot);

/**
 * @brief   Finish or undo a save that a power cut interrupted.
 *
 * A pattern save moves the old file to `PAT_nnn.bak`; a song save does the
 * same with `SONG_nnn.bak`, and a project save with `PRJ_nnn.bak`. If the
 * power goes between the renames, the slot is left with a backup and no live
 * file, or with both. This lists the directory in batches of eight and
 * repairs what it finds: a backup with no live file takes its place, a
 * backup beside one is stale and goes. It repeats until neither remains, so
 * a ninth entry is repaired too. The pattern pass runs first, then the same
 * repair for songs and projects.
 *
 * Returns EOS_STORAGE_OK, EOS_STORAGE_E_ARG when the backend cannot list,
 * rename or remove, or EOS_STORAGE_E_IO if the directory could not be read
 * or a repair failed.
 */
int eos_storage_recover(const t_eos_storage *storage, void *ctx);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_STORAGE_H */
