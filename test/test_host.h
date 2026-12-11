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
 * @file    test_host.h
 *
 * @brief   The shared check harness and the headers every host suite uses.
 *
 * A failure names its file and line, because the suite is split by concern.
 * The counters live in test_host.c so one total covers every file.
 */

#ifndef TEST_HOST_H
#define TEST_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <math.h>

#include "eos_fx.h"
#include "eos_fx_engine.h"
#include "eos_live.h"
#include "eos_sample.h"
#include "eos_sample_arena.h"
#include "eos_sample_bank.h"
#include "eos_wav.h"
#include "eos_lock.h"
#include "eos_chain.h"
#include "eos_display.h"
#include "eos_env.h"
#include "eos_glide.h"
#include "eos_mod.h"
#include "eos_sync.h"
#include "eos_ui.h"
#include "eos_param.h"
#include "eos_patch.h"
#include "eos_pattern.h"
#include "eos_playhead.h"
#include "eos_publish.h"
#include "eos_scene.h"
#include "eos_shared.h"
#include "eos_storage.h"

#include "dev_dsp_boot.h"
#include "dev_dsp_guard.h"

#define FRAMES_PER_STEP_120 6000u

extern int g_checks;
extern int g_failures;

void check_report(const char *file, int condition, const char *what, int line);

#define check(condition, what, line)                                          \
    check_report(__FILE__, (condition), (what), (line))
#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_SIZE(type, want)                                                \
    check(sizeof(type) == (size_t)(want), "sizeof " #type, __LINE__)
#define CHECK_OFFSET(type, field, want)                                       \
    check(offsetof(type, field) == (size_t)(want),                            \
          "offsetof " #type "." #field, __LINE__)

#endif /* TEST_HOST_H */
