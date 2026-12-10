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
 * @file    eos_storage_fatfs.h
 *
 * @brief   The SD card backend for eos_storage.
 *
 * Patterns live in /EOS as PAT_nnn.eospat. Only one file is open at a time,
 * so the adapter uses a small static pool instead of the heap.
 */

#ifndef EOS_STORAGE_FATFS_H
#define EOS_STORAGE_FATFS_H

#include <stdbool.h>

/* EOS_STORAGE_DIR comes from here. */
#include "eos_storage.h"

/*----- Macros -------------------------------------------------------*/

/*----- Extern function prototypes -----------------------------------*/

int eos_storage_fatfs_mount(void);

/**
 * @brief   Follow the card in and out.
 *
 * `present` is what the SD driver reports. Removing a card unmounts the
 * volume and drops the open file handles; reinserting it mounts again, so a
 * session can outlive a card swap.
 */
void eos_storage_fatfs_poll(bool present);

/** Poll dev_sdcard_present() and mount or unmount to match. */
void eos_storage_fatfs_poll_present(void);

const t_eos_storage *eos_storage_fatfs(void);

/** Why the last mount attempt failed, for the panel. */
t_eos_storage_mount eos_storage_fatfs_status(void);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_STORAGE_FATFS_H */
