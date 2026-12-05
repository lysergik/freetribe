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
 * @file    eos_storage_fatfs.c
 *
 * @brief   FatFS binding for the pattern storage backend.
 *
 * Patterns are streamed, never buffered whole, so saving a 128 step pattern
 * costs one file handle and a 512 byte sector at a time.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "ff.h"

#include "eos_storage_fatfs.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STORAGE_HANDLES 2

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    FIL fil;
    bool in_use;
} t_eos_fatfs_file;

/*----- Static variable definitions ----------------------------------*/

static FATFS g_fatfs;
static bool g_mounted;
static t_eos_fatfs_file g_files[EOS_STORAGE_HANDLES];

/*----- Static function prototypes -----------------------------------*/

static t_eos_file *_open(void *ctx, const char *path, bool write);
static int _read(t_eos_file *file, uint8_t *data, uint32_t length);
static int _write(t_eos_file *file, const uint8_t *data, uint32_t length);
static int _close(t_eos_file *file);
static bool _exists(void *ctx, const char *path);
static int _remove(void *ctx, const char *path);

/*----- Static variable definitions ----------------------------------*/

static const t_eos_storage g_storage = {
    "fatfs",
    _open,
    _read,
    _write,
    _close,
    _exists,
    _remove,
};

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Mount the card and make sure the pattern directory exists.
 *
 * A missing card is not fatal: the UI can still run, it just cannot save.
 */
int eos_storage_fatfs_mount(void) {

    FRESULT result;

    if (g_mounted) {
        return 0;
    }

    result = f_mount(&g_fatfs, "", 1);

    if (result != FR_OK) {
        return -(int)result;
    }

    result = f_mkdir(EOS_STORAGE_DIR);

    if ((result != FR_OK) && (result != FR_EXIST)) {
        return -(int)result;
    }

    memset(g_files, 0, sizeof(g_files));
    g_mounted = true;

    return 0;
}

const t_eos_storage *eos_storage_fatfs(void) {

    if (!g_mounted) {
        if (eos_storage_fatfs_mount() != 0) {
            return NULL;
        }
    }

    return &g_storage;
}

/*----- Static function implementations ------------------------------*/

static t_eos_file *_open(void *ctx, const char *path, bool write) {

    t_eos_fatfs_file *file = NULL;
    FRESULT result;
    BYTE mode = FA_READ;
    uint8_t i;

    (void)ctx;

    if (!g_mounted) {
        return NULL;
    }

    for (i = 0; i < EOS_STORAGE_HANDLES; i++) {

        if (!g_files[i].in_use) {
            file = &g_files[i];
            break;
        }
    }

    if (file == NULL) {
        return NULL;
    }

    if (write) {
        mode = FA_WRITE | FA_CREATE_ALWAYS;
    }

    result = f_open(&file->fil, path, mode);

    if (result != FR_OK) {
        return NULL;
    }

    file->in_use = true;

    return (t_eos_file *)file;
}

static int _read(t_eos_file *file, uint8_t *data, uint32_t length) {

    t_eos_fatfs_file *handle = (t_eos_fatfs_file *)file;
    UINT read = 0;

    if ((handle == NULL) || (!handle->in_use)) {
        return -1;
    }

    if (f_read(&handle->fil, data, (UINT)length, &read) != FR_OK) {
        return -1;
    }

    /* A short read is a truncated file, not a success. */
    return (read == (UINT)length) ? 0 : -1;
}

static int _write(t_eos_file *file, const uint8_t *data, uint32_t length) {

    t_eos_fatfs_file *handle = (t_eos_fatfs_file *)file;
    UINT written = 0;

    if ((handle == NULL) || (!handle->in_use)) {
        return -1;
    }

    if (f_write(&handle->fil, data, (UINT)length, &written) != FR_OK) {
        return -1;
    }

    return (written == (UINT)length) ? 0 : -1;
}

static int _close(t_eos_file *file) {

    t_eos_fatfs_file *handle = (t_eos_fatfs_file *)file;
    FRESULT result;

    if ((handle == NULL) || (!handle->in_use)) {
        return -1;
    }

    result = f_close(&handle->fil);
    handle->in_use = false;

    return (result == FR_OK) ? 0 : -1;
}

static bool _exists(void *ctx, const char *path) {

    FILINFO info;

    (void)ctx;

    if (!g_mounted) {
        return false;
    }

    return (f_stat(path, &info) == FR_OK);
}

static int _remove(void *ctx, const char *path) {

    (void)ctx;

    if (!g_mounted) {
        return -1;
    }

    return (f_unlink(path) == FR_OK) ? 0 : -1;
}

/*----- End of file --------------------------------------------------*/
