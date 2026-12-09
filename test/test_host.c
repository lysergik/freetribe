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
 * @file    test_host.c
 *
 * @brief   The check counter shared by every host suite file.
 */

#include "test_host.h"

int g_checks;
int g_failures;

void check_report(const char *file, int condition, const char *what, int line) {

    g_checks++;

    if (!condition) {
        printf("FAIL %s:%d: %s\n", file, line, what);
        g_failures++;
    }
}

/*----- End of file --------------------------------------------------*/
