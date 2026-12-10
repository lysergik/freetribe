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
 * @file    eos_app_sample.c
 *
 * @brief   Card WAVs into the sample arena in DSP memory.
 *
 * The card holds source WAVs next to the patterns (`/EOS/SMP_nnn.wav`).
 * The header is read once to size the arena allocation, then the file is
 * streamed straight into DSP memory and the registry entry is published.
 *
 * Nothing here runs on the render path: import happens on a panel press or
 * a pattern load, never inside a block.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>
#include <string.h>

#include "freetribe.h"

#include "dev_dsp_ipc.h"

#include "eos_app.h"
#include "eos_panel_actions.h"
#include "eos_patch.h"
#include "eos_sample_arena.h"
#include "eos_sample_bank.h"
#include "eos_shared.h"
#include "eos_storage_fatfs.h"
#include "eos_wav.h"

/*----- Static function prototypes -----------------------------------*/

static bool _ipc_send(void *ctx, uint32_t address, const uint32_t *words,
                      uint16_t count);
static int _file_read(void *ctx, uint8_t *data, uint32_t length);
static void _import_sample_slot(uint8_t slot, bool quiet);
static uint8_t g_sample_missing;

/*----- Extern function implementations ------------------------------*/

void eos_app_sample_import_slot(uint8_t slot) {

    _import_sample_slot((uint8_t)(slot & (EOS_SAMPLE_BANK_SLOTS - 1u)),
                        false);
}

bool eos_app_sample_set_root(uint8_t slot, uint8_t root) {

    return eos_sample_set_root((t_eos_sample_registry *)&eos_shared_cpu()->samples,
                               slot, root);
}

void eos_app_sample_import(void) {

    uint8_t slot = (uint8_t)(eos_patch_get(&g_pattern.part[g_ui.part],
                                           EOS_P_SAMPLE_SLOT) &
                             (EOS_SAMPLE_BANK_SLOTS - 1u));

    eos_app_sample_import_slot(slot);
}

void eos_app_sample_import_pattern(void) {

    const volatile t_eos_sample_registry *registry =
        &eos_shared_cpu()->samples;
    uint8_t part;

    g_sample_missing = 0;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        uint8_t slot;

        if (eos_patch_get(&g_pattern.part[part], EOS_P_OSC1_TYPE) !=
            EOS_OSC_SAMPLE) {
            continue;
        }

        slot = (uint8_t)(eos_patch_get(&g_pattern.part[part],
                                       EOS_P_SAMPLE_SLOT) &
                         (EOS_SAMPLE_BANK_SLOTS - 1u));

        if (registry->entry[slot].used) {
            continue;
        }

        _import_sample_slot(slot, true);

        if (!registry->entry[slot].used) {
            g_sample_missing++;
        }
    }
}

uint8_t eos_app_sample_missing(void) {

    return g_sample_missing;
}

/*----- Static function implementations ------------------------------*/

static bool _ipc_send(void *ctx, uint32_t address, const uint32_t *words,
                      uint16_t count) {

    (void)ctx;

    return dev_dsp_ipc_transfer(address, words, count, 0, 0) == IPC_SUCCESS;
}

static int _file_read(void *ctx, uint8_t *data, uint32_t length) {

    const t_eos_storage *storage = eos_storage_fatfs();

    if ((storage == 0) || (storage->read == 0)) {
        return -1;
    }

    return storage->read((t_eos_file *)ctx, data, length);
}

/**
 * @brief   Load one WAV from the card into a sample slot.
 *
 * The header is read once to size the arena allocation, then the file is
 * streamed straight into DSP memory and the registry entry is published.
 *
 * `quiet` keeps a boot or pattern load from filling the console with the
 * slots a pattern names but never stored on the card.
 */
static void _import_sample_slot(uint8_t slot, bool quiet) {

    const t_eos_storage *storage = eos_storage_fatfs();
    volatile t_eos_shared *shared = eos_shared_cpu();
    t_eos_wav_info info;
    t_eos_sample_header header;
    t_eos_file *file;
    char path[EOS_STORAGE_PATH_LEN];
    uint32_t bytes;
    uint32_t offset;
    uint32_t expected;
    bool had_old;
    int uploaded;

    if (storage == 0) {
        if (!quiet) {
            eos_panel_storage_mount_message(&g_screen,
                                            eos_storage_fatfs_status());
            ft_print("sample: storage unavailable");
        }
        return;
    }

    if ((storage->open == 0) || (storage->close == 0)) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_NO_CARD);
            ft_print("sample: no card backend");
        }
        return;
    }

    eos_storage_sample_path(path, sizeof(path), slot);

    file = storage->open(0, path, false);

    if (file == 0) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_NO_FILE);
            ft_printf("sample: no %s", path);
        }
        return;
    }

    memset(&info, 0, sizeof(info));

    if (eos_wav_parse(_file_read, file, &info) != 0) {
        storage->close(file);
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_BAD_WAV);
            ft_print("sample: bad wav");
        }
        return;
    }

    storage->close(file);

    /* Refuse geometry the bank cannot play before the old sample is touched.
     * A file that needs more room than the arena has must not unregister the
     * sample it was going to replace. */
    if ((info.frames == 0) ||
        (info.frames > EOS_SAMPLE_MAX_FRAMES) ||
        ((info.channels != 1) && (info.channels != 2)) ||
        (info.rate == 0)) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_BAD_WAV);
            ft_print("sample: wav too long");
        }
        return;
    }

    bytes = (uint32_t)info.frames * info.channels * 2u;
    bytes = (bytes + 3u) & ~3u;

    if (bytes > (EOS_SAMPLE_ARENA_BYTES - 4u)) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen,
                                     EOS_PANEL_SAMPLE_NO_MEMORY);
            ft_print("sample: arena full");
        }
        return;
    }

    /* Allocate beside the old block first, so a failed upload leaves the
     * current sample usable. Only when the arena has no room do we give up
     * the old block to make room for the replacement. */
    had_old = shared->samples.entry[slot].used != 0;
    offset = eos_sample_arena_alloc(
        (const t_eos_sample_registry *)&shared->samples, bytes);

    if ((offset == 0) && had_old) {
        eos_sample_unregister((t_eos_sample_registry *)&shared->samples, slot);
        had_old = false;
        offset = eos_sample_arena_alloc(
            (const t_eos_sample_registry *)&shared->samples, bytes);
    }

    if (offset == 0) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen,
                                     EOS_PANEL_SAMPLE_NO_MEMORY);
            ft_print("sample: arena full");
        }
        return;
    }

    file = storage->open(0, path, false);

    if (file == 0) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_READ);
            ft_print("sample: reopen failed");
        }
        return;
    }

    expected = info.data_bytes;

    uploaded = eos_wav_import(_file_read, file, _ipc_send, 0,
                              EOS_SAMPLE_ARENA_DSP_BASE + offset, 0,
                              &path[9], &header);

    storage->close(file);

    if ((uploaded <= 0) || ((uint32_t)uploaded != expected)) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_IMPORT);
            ft_printf("sample: import %d of %u", uploaded,
                      (unsigned)expected);
        }
        return;
    }

    (void)had_old;

    /* The header must describe exactly the bytes the link accepted. A short,
     * odd or over-long upload is not registered. */
    if ((eos_sample_bytes(&header) != bytes) ||
        (header.frames != info.frames) ||
        (header.channels != info.channels) ||
        (header.rate != info.rate)) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_REGISTER);
            ft_print("sample: header mismatch");
        }
        return;
    }

    if (!eos_sample_register((t_eos_sample_registry *)&shared->samples, slot,
                             &header, offset)) {
        if (!quiet) {
            eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_REGISTER);
            ft_print("sample: register failed");
        }
        return;
    }

    if (!quiet) {

        eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_OK);
        ft_printf("sample %d: %d bytes", (int)slot, uploaded);
    }
}

/*----- End of file --------------------------------------------------*/
