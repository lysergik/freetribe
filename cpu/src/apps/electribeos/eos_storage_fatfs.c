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
 * @file    eos_storage_fatfs.c
 *
 * @brief   FatFS binding for the pattern storage backend.
 *
 * Patterns are streamed, never buffered whole, so saving a 128 step pattern
 * costs one file handle and a 512 byte sector at a time.
 *
 * FatFS is built without its own reentrancy (FF_FS_REENTRANT 0), so every
 * call here is wrapped in the kernel filesystem lock. The lock is recursive:
 * a save calls open, write and close in turn and each takes it again.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "ff.h"

#include "knl_tasks.h"
#include "dev_sdcard.h"

#include "eos_storage_fatfs.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STORAGE_HANDLES 2

/* A failed mount is retried after this many polls, not every pass. Removing
 * the card resets it, so a reinserted card mounts at once. */
#define EOS_STORAGE_MOUNT_RETRY 250u

/* eos_storage_mount_status maps this exact result. Keep it equal to FatFS. */
typedef char eos_storage_no_filesystem_matches[
    (FR_NO_FILESYSTEM == -EOS_STORAGE_MOUNT_RESULT_NO_FILESYSTEM) ? 1 : -1];

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    FIL fil;
    bool in_use;
} t_eos_fatfs_file;

/*----- Static variable definitions ----------------------------------*/

static FATFS g_fatfs;
static bool g_mounted;
static uint16_t g_mount_retry;
static t_eos_storage_mount g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
static t_eos_fatfs_file g_files[EOS_STORAGE_HANDLES];

/*----- Static function prototypes -----------------------------------*/

static t_eos_file *_open(void *ctx, const char *path, bool write);
static int _read(t_eos_file *file, uint8_t *data, uint32_t length);
static int _write(t_eos_file *file, const uint8_t *data, uint32_t length);
static int _close(t_eos_file *file);
static bool _exists(void *ctx, const char *path);
static int _remove(void *ctx, const char *path);
static int _rename(void *ctx, const char *from, const char *to);
static int _free_space(void *ctx, uint64_t *bytes);
static int _list(void *ctx, void (*visit)(void *user, const char *name),
                 void *user);
static void _lock(void *ctx);
static void _unlock(void *ctx);

/*----- Static variable definitions ----------------------------------*/

static const t_eos_storage g_storage = {
    "fatfs",
    _open,
    _read,
    _write,
    _close,
    _exists,
    _remove,
    _rename,
    _free_space,
    _list,
    _lock,
    _unlock,
};

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Mount the card and make sure the pattern directory exists.
 *
 * A missing card is not fatal: the UI can still run, it just cannot save.
 */
int eos_storage_fatfs_mount(void) {

    FRESULT result;

    knl_fs_lock();

    if (g_mounted) {
        g_mount_status = EOS_STORAGE_MOUNT_OK;
        knl_fs_unlock();
        return 0;
    }

    if (!dev_sdcard_present()) {
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        knl_fs_unlock();
        return -(int)FR_NOT_READY;
    }

    result = f_mount(&g_fatfs, "", 1);

    if (result != FR_OK) {
        g_mount_status = eos_storage_mount_status(true, -(int)result);
        knl_fs_unlock();
        return -(int)result;
    }

    result = f_mkdir(EOS_STORAGE_DIR);

    if ((result != FR_OK) && (result != FR_EXIST)) {
        (void)f_mount(NULL, "", 0);
        g_mount_status = eos_storage_mount_status(true, -(int)result);
        knl_fs_unlock();
        return -(int)result;
    }

    memset(g_files, 0, sizeof(g_files));
    g_mounted = true;

    /* A save interrupted by a power cut leaves a backup behind: settle it
     * before anything reads the directory. A repair that fails makes the
     * card unreliable for this session, so report it as a mount failure. */
    if (eos_storage_recover(&g_storage, NULL) != EOS_STORAGE_OK) {
        (void)f_mount(NULL, "", 0);
        memset(g_files, 0, sizeof(g_files));
        g_mounted = false;
        g_mount_status = EOS_STORAGE_MOUNT_FAILED;
        knl_fs_unlock();
        return EOS_STORAGE_E_IO;
    }

    g_mount_status = EOS_STORAGE_MOUNT_OK;

    knl_fs_unlock();

    return 0;
}

/**
 * @brief   Notice the card being removed or put back.
 *
 * Call it from the task that owns storage, once a pass. FatFS keeps a
 * mounted volume and its file handles across a card swap unless it is told:
 * without this, every call after a removal returns FR_DISK_ERR until the
 * next reboot, and a reinserted card is never seen.
 */
void eos_storage_fatfs_poll(bool present) {

    knl_fs_lock();

    if (!present) {

        if (g_mounted) {
            (void)f_mount(NULL, "", 0);
            memset(g_files, 0, sizeof(g_files));
            g_mounted = false;
        }

        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        g_mount_retry = 0;

        knl_fs_unlock();
        return;
    }

    knl_fs_unlock();

    if (g_mounted) {
        g_mount_retry = 0;
        return;
    }

    if (g_mount_retry > 0) {
        g_mount_retry--;
        return;
    }

    if (eos_storage_fatfs_mount() != 0) {
        g_mount_retry = EOS_STORAGE_MOUNT_RETRY;
    } else {
        g_mount_retry = 0;
    }
}

/**
 * @brief   Poll the card slot and mount or unmount to match.
 *
 * The product loop calls this; nothing else owns the card.
 */
void eos_storage_fatfs_poll_present(void) {

    eos_storage_fatfs_poll(dev_sdcard_present());
}

const t_eos_storage *eos_storage_fatfs(void) {

    if (!g_mounted) {
        if (eos_storage_fatfs_mount() != 0) {
            return NULL;
        }
    }

    return &g_storage;
}

t_eos_storage_mount eos_storage_fatfs_status(void) {

    return g_mount_status;
}

/*----- Static function implementations ------------------------------*/

static t_eos_file *_open(void *ctx, const char *path, bool write) {

    t_eos_fatfs_file *file = NULL;
    FRESULT result;
    BYTE mode = FA_READ;
    uint8_t i;

    (void)ctx;

    knl_fs_lock();

    if (!g_mounted) {
        knl_fs_unlock();
        return NULL;
    }

    for (i = 0; i < EOS_STORAGE_HANDLES; i++) {

        if (!g_files[i].in_use) {
            file = &g_files[i];
            break;
        }
    }

    if (file == NULL) {
        knl_fs_unlock();
        return NULL;
    }

    if (write) {
        mode = FA_WRITE | FA_CREATE_ALWAYS;
    }

    result = f_open(&file->fil, path, mode);

    if (result != FR_OK) {
        knl_fs_unlock();
        return NULL;
    }

    file->in_use = true;

    knl_fs_unlock();

    return (t_eos_file *)file;
}

static int _read(t_eos_file *file, uint8_t *data, uint32_t length) {

    t_eos_fatfs_file *handle = (t_eos_fatfs_file *)file;
    UINT read = 0;
    int result;

    if ((handle == NULL) || (!handle->in_use)) {
        return -1;
    }

    knl_fs_lock();

    result = (f_read(&handle->fil, data, (UINT)length, &read) == FR_OK)
                 ? ((read == (UINT)length) ? 0 : -1)
                 : -1;

    knl_fs_unlock();

    /* A short read is a truncated file, not a success. */
    return result;
}

static int _write(t_eos_file *file, const uint8_t *data, uint32_t length) {

    t_eos_fatfs_file *handle = (t_eos_fatfs_file *)file;
    UINT written = 0;
    int result;

    if ((handle == NULL) || (!handle->in_use)) {
        return -1;
    }

    knl_fs_lock();

    result = (f_write(&handle->fil, data, (UINT)length, &written) == FR_OK)
                 ? ((written == (UINT)length) ? 0 : -1)
                 : -1;

    knl_fs_unlock();

    return result;
}

static int _close(t_eos_file *file) {

    t_eos_fatfs_file *handle = (t_eos_fatfs_file *)file;
    FRESULT result;

    if ((handle == NULL) || (!handle->in_use)) {
        return -1;
    }

    knl_fs_lock();

    result = f_close(&handle->fil);
    handle->in_use = false;

    knl_fs_unlock();

    return (result == FR_OK) ? 0 : -1;
}

static bool _exists(void *ctx, const char *path) {

    FILINFO info;
    bool found;

    (void)ctx;

    knl_fs_lock();

    found = g_mounted && (f_stat(path, &info) == FR_OK);

    knl_fs_unlock();

    return found;
}

static int _remove(void *ctx, const char *path) {

    int result;

    (void)ctx;

    knl_fs_lock();

    result = (g_mounted && (f_unlink(path) == FR_OK)) ? 0 : -1;

    knl_fs_unlock();

    return result;
}

static int _rename(void *ctx, const char *from, const char *to) {

    int result;

    (void)ctx;

    knl_fs_lock();

    result = (g_mounted && (f_rename(from, to) == FR_OK)) ? 0 : -1;

    knl_fs_unlock();

    return result;
}

static int _free_space(void *ctx, uint64_t *bytes) {

    DWORD clusters = 0;
    FATFS *fs = NULL;
    int result = -1;

    (void)ctx;

    if (bytes == NULL) {
        return -1;
    }

    knl_fs_lock();

    if (g_mounted && (f_getfree("", &clusters, &fs) == FR_OK) && (fs != NULL)) {
        *bytes = (uint64_t)clusters * (uint64_t)fs->csize * 512u;
        result = 0;
    }

    knl_fs_unlock();

    return result;
}

static void _lock(void *ctx) {

    (void)ctx;
    knl_fs_lock();
}

static void _unlock(void *ctx) {

    (void)ctx;
    knl_fs_unlock();
}

static int _list(void *ctx, void (*visit)(void *user, const char *name),
                 void *user) {

    DIR dir;
    FILINFO info;
    FRESULT result;
    int status = 0;

    (void)ctx;

    if (visit == NULL) {
        return -1;
    }

    knl_fs_lock();

    if (!g_mounted) {
        knl_fs_unlock();
        return -1;
    }

    result = f_opendir(&dir, EOS_STORAGE_DIR);

    if (result != FR_OK) {
        knl_fs_unlock();
        return -1;
    }

    for (;;) {

        result = f_readdir(&dir, &info);

        if (result != FR_OK) {
            status = -1;
            break;
        }

        if (info.fname[0] == '\0') {
            break;
        }

        if ((info.fattrib & AM_DIR) != 0) {
            continue;
        }

        visit(user, info.fname);
    }

    (void)f_closedir(&dir);

    knl_fs_unlock();

    return status;
}

/*----- End of file --------------------------------------------------*/
