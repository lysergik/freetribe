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
 * @file    knl_sdlog.h
 *
 * @brief   Append kernel boot stages to EOSBOOT.LOG on the SD card.
 */

#ifndef KNL_SDLOG_H
#define KNL_SDLOG_H

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Append one "kernel <stage> [detail]" line and sync it.
 *
 * The function is safe to call before the scheduler: it mounts the card,
 * appends the line, closes the file and unmounts again. A missing card or a
 * failed mount simply drops the line; it never blocks the boot. Calls from
 * tasks are serialised; a line that arrives while the card is busy is
 * dropped rather than corrupting the FatFS state.
 */
void knl_sdlog_line(const char *stage, const char *detail);

#endif /* KNL_SDLOG_H */

/*----- End of file --------------------------------------------------*/
