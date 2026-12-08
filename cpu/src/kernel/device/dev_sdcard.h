/*----------------------------------------------------------------------

                     This file is part of Freetribe

                https://github.com/bangcorrupt/freetribe

                                License

                   GNU AFFERO GENERAL PUBLIC LICENSE
                      Version 3, 19 November 2007

                           AGPL-3.0-or-later

 Freetribe is free software: you can redistribute it and/or modify it
under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

     Freetribe is distributed in the hope that it will be useful,
      but WITHOUT ANY WARRANTY; without even the implied warranty
        of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
          See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

                       Copyright bangcorrupt 2023

----------------------------------------------------------------------*/

/**
 * @file    dev_sdcard.h
 *
 * @brief   Public API for SD card device.
 */

#ifndef DEV_SDCARD_H
#define DEV_SDCARD_H

#ifdef __cplusplus
extern "C" {
#endif

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/* u32 in this board's vocabulary; the driver and FatFS both use it. */
#include "ft_types.h"

/*----- Macros -------------------------------------------------------*/

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
	SDCARD_OK = 0,
	SDCARD_NO_RESPONSE = -1,
	SDCARD_CRC_ERROR = -2,
	SDCARD_UNSUPPORTED = -3,
	SDCARD_ERROR = -4,
} t_sdcard_status;

/*----- Extern function prototypes -----------------------------------*/

t_sdcard_status dev_sdcard_init(void);
t_sdcard_status dev_sdcard_terminate(void);
bool dev_sdcard_present(void);
u32 dev_sdcard_get_sector_count(void);
t_sdcard_status dev_sdcard_read(u32 blk_nr, u32 blk_cnt, u32* buf);
t_sdcard_status dev_sdcard_write(u32 blk_nr, u32 blk_cnt, const u32* buf);
const char* dev_sdcard_err_string(int rt);

#ifdef __cplusplus
}
#endif
#endif

/*----- End of file --------------------------------------------------*/
