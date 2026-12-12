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
 * @file    knl_sdlog.c
 *
 * @brief   Append kernel boot stages to EOSBOOT.LOG on the SD card.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#ifndef FREETRIBE_EMULATOR

#include <ff.h>
#include <string.h>

#include "dev_sdcard.h"
#include "knl_sdlog.h"

/*----- Macros -------------------------------------------------------*/

#define KNL_SDLOG_FILE "EOSBOOT.LOG"
#define KNL_SDLOG_LINE_SIZE 96u

/*----- Static variable definitions ----------------------------------*/

static FATFS s_fs;
static FIL s_file;

/*----- Static function prototypes -----------------------------------*/

static void _append(char *line, u32 *used, const char *text);

/*----- Extern function implementations ------------------------------*/

void knl_sdlog_line(const char *stage, const char *detail)
{
        char line[KNL_SDLOG_LINE_SIZE];
        u32 used = 0;
        UINT written = 0;
        FRESULT result;

        if (stage == NULL) {
                return;
        }

        result = f_mount(&s_fs, "", 1);
        if (result != FR_OK) {
                return;
        }

        result = f_open(&s_file, KNL_SDLOG_FILE, FA_OPEN_ALWAYS | FA_WRITE);
        if (result == FR_OK) {
                (void)f_lseek(&s_file, f_size(&s_file));

                _append(line, &used, "kernel ");
                _append(line, &used, stage);
                if ((detail != NULL) && (detail[0] != '\0')) {
                        _append(line, &used, " ");
                        _append(line, &used, detail);
                }
                _append(line, &used, "\n");

                (void)f_write(&s_file, line, (UINT)used, &written);
                (void)f_sync(&s_file);
                (void)f_close(&s_file);
        }

        (void)f_mount(NULL, "", 0);
        (void)dev_sdcard_terminate();
}

/*----- Static function implementations ------------------------------*/

static void _append(char *line, u32 *used, const char *text)
{
        while ((*text != '\0') && (*used < (KNL_SDLOG_LINE_SIZE - 1u))) {
                line[*used] = *text;
                (*used)++;
                text++;
        }

        line[*used] = '\0';
}

#endif /* FREETRIBE_EMULATOR */

/*----- End of file --------------------------------------------------*/
