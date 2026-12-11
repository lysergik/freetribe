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
 * @file    boot_log.h
 *
 * @brief   Append-only SD-card boot log for the second-stage bootloader.
 */

#ifndef BOOT_LOG_H
#define BOOT_LOG_H

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

/*----- Macros -------------------------------------------------------*/

#define BOOT_LOG_FILE "EOSBOOT.LOG"

/*----- Extern function prototypes -----------------------------------*/

void boot_log_init(void);
void boot_log_event(const char *stage, const char *detail);
void boot_log_hex(const char *stage, u32 value);
void boot_log_status(const char *stage, int status);
void boot_log_close(void);

#endif

/*----- End of file --------------------------------------------------*/
