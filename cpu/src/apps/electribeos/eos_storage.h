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
 * @file    eos_storage.h
 *
 * @brief   Streaming pattern storage on a pluggable file backend.
 *
 * The kernel has no SD card driver yet, so the backend is injected. On the
 * device it will wrap the SD driver once it lands; in tests it is a memory
 * backend. Nothing here buffers a whole pattern.
 */

#ifndef EOS_STORAGE_H
#define EOS_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STORAGE_PATH_LEN 32
#define EOS_STORAGE_PATTERN_SLOTS 250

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
} t_eos_storage;

/*----- Extern function prototypes -----------------------------------*/

void eos_storage_path(char *buffer, uint32_t size, uint8_t slot);

/** Path of a sample source WAV, e.g. "/EOS/SMP_007.wav". */
void eos_storage_sample_path(char *buffer, uint32_t size, uint8_t slot);

int eos_storage_save_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, const t_eos_pattern *pattern);
int eos_storage_load_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot, t_eos_pattern *pattern);
bool eos_storage_has_pattern(const t_eos_storage *storage, void *ctx,
                             uint8_t slot);
int eos_storage_erase_pattern(const t_eos_storage *storage, void *ctx,
                              uint8_t slot);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_STORAGE_H */
