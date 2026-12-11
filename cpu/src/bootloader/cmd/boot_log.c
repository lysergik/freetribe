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
 * @file    boot_log.c
 *
 * @brief   Append-only SD-card boot log for the second-stage bootloader.
 *
 * The log is opened after the file browser mounts the card. Every line is
 * synced so the last stage survives a reset or a jump that never returns.
 */

/*----- Includes -----------------------------------------------------*/

#include "bootloader/ffconf.h"
#include <ff.h>

#include <string.h>
#include <tinyprintf.h>

#include "ft.h"

#include "cmd/boot_log.h"

/*----- Macros -------------------------------------------------------*/

#define BOOT_LOG_LINE_SIZE 160

/*----- Typedefs -----------------------------------------------------*/

/*----- Static variable definitions ----------------------------------*/

extern FATFS g_fatfs;

static FIL  s_log;
static bool s_log_ready;
static char s_line[BOOT_LOG_LINE_SIZE];

/*----- Static function prototypes -----------------------------------*/

static void _write_line(void);
static void _close_on_error(void);

/*----- Extern function implementations ------------------------------*/

void boot_log_init(void)
{
        if (s_log_ready) {
                return;
        }

        FRESULT result = f_open(
                &s_log,
                BOOT_LOG_FILE,
                FA_OPEN_ALWAYS | FA_WRITE
        );
        if (FR_OK != result) {
                return;
        }

        result = f_lseek(&s_log, f_size(&s_log));
        if (FR_OK != result) {
                (void)f_close(&s_log);
                return;
        }

        s_log_ready = true;
}

void boot_log_event(const char *stage, const char *detail)
{
        if (!s_log_ready) {
                return;
        }

        (void)tfp_snprintf(s_line, sizeof(s_line), "%s: %s", stage, detail);
        _write_line();
}

void boot_log_hex(const char *stage, u32 value)
{
        if (!s_log_ready) {
                return;
        }

        (void)tfp_snprintf(
                s_line,
                sizeof(s_line),
                "%s: 0x%x",
                stage,
                (unsigned int)value
        );
        _write_line();
}

void boot_log_status(const char *stage, int status)
{
        if (!s_log_ready) {
                return;
        }

        (void)tfp_snprintf(s_line, sizeof(s_line), "%s: %d", stage, status);
        _write_line();
}

void boot_log_close(void)
{
        if (!s_log_ready) {
                return;
        }

        (void)f_sync(&s_log);
        (void)f_close(&s_log);
        s_log_ready = false;
}

/*----- Static function implementations ------------------------------*/

static void _write_line(void)
{
        UINT written = 0;
        FRESULT result;

        result = f_write(
                &s_log,
                s_line,
                (UINT)strlen(s_line),
                &written
        );
        if ((FR_OK != result) || (written != strlen(s_line))) {
                _close_on_error();
                return;
        }

        result = f_write(&s_log, "\r\n", 2, &written);
        if ((FR_OK != result) || (2 != written)) {
                _close_on_error();
                return;
        }

        result = f_sync(&s_log);
        if (FR_OK != result) {
                _close_on_error();
        }
}

static void _close_on_error(void)
{
        (void)f_close(&s_log);
        s_log_ready = false;
}

/*----- End of file --------------------------------------------------*/
