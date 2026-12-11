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
 * @file    eos_app_panel.c
 *
 * @brief   Panel events into UI calls, and the state back onto the panel.
 *
 * The callbacks keep no state of their own. They read and write the live
 * pattern and the layer state owned by `electribeos.c`, through `eos_app.h`,
 * and every edit marks the state dirty so the next publish picks it up.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>
#include <string.h>

#include "svc_display.h"
#include "svc_panel.h"
#include "freetribe.h"

#include "eos_app.h"
#include "eos_app_midi.h"
#include "eos_chain.h"
#include "eos_display.h"
#include "eos_gfx.h"
#include "eos_panel_actions.h"
#include "eos_panel_nav.h"
#include "eos_scene.h"
#include "eos_screen.h"
#include "eos_live.h"
#include "eos_param.h"
#include "eos_patch.h"
#include "eos_publish.h"
#include "eos_sample_bank.h"
#include "eos_shared.h"
#include "eos_storage_fatfs.h"
#include "eos_ui.h"

/*----- Macros -------------------------------------------------------*/

/* 30 Hz: fast enough to see, slow enough to leave the loop alone. */
#define EOS_PANEL_PAINT_HALF_MS 66u

/* The SYSTEM list: the project page is the last of six. The boot load retries
 * for ten seconds; a card that arrives later than that needs a power cycle. */
#define EOS_MIDI_PAGE 1u
#define EOS_PROJECT_PAGE 5u
#define EOS_PROJECT_BOOT_TRIES 300u

/*----- Static function prototypes -----------------------------------*/

static void _paint_leds(uint16_t elapsed_ms);
static uint8_t _part_sample_slot(void);
static void _refresh_sample_info(void);
static void _paint_display(uint16_t elapsed_ms);
static void _paint_text_display(const t_eos_screen_status *status);
static void _flush_gfx(void);
static void _display_pixel(uint16_t x, uint16_t y, bool lit);
static void _button_callback(uint8_t index, bool state);
static void _trigger_callback(uint8_t pad, uint8_t vel, bool state);
static uint8_t _record_pad(uint8_t pad, uint8_t vel, bool playing);
static void _record_result(uint8_t step);
static void _knob_callback(uint8_t index, uint8_t value);
static void _encoder_callback(uint8_t index, uint8_t value);
static void _mark_unsaved(void);
static void _scan_bank(void);
static void _load_pattern(void);
static void _save_slot(uint8_t slot);
static bool _factory_project(void);
static bool _project_boot_try(void);
static void _project_apply(const t_eos_project *project);
static void _project_name(void);
static void _project_load(void);
static void _project_save(bool collect);
static void _system_button(uint8_t index, bool state);
static void _paste_slot(uint8_t slot);
static void _erase_slot(uint8_t slot);
static bool _slot_occupied(uint8_t slot);


/*----- Static variable definitions ----------------------------------*/

static uint32_t g_last_paint;
static bool g_painted_once;
static t_eos_gfx g_gfx;
static t_eos_gfx g_gfx_shown;
static bool g_gfx_valid;
static bool g_clear_pending;
static uint8_t g_painted_layer = 0xffu;
static bool g_load_pending;
static uint8_t g_bank_map[EOS_UI_BANK_MAP_BYTES];
static bool g_bank_map_valid;
static bool g_sample_audition;
static uint8_t g_sample_audition_note;

/* The pattern lifecycle: a RAM snapshot, a clipboard and the dialogs that
 * ask before a slot is overwritten or lost. */
static bool g_temp_valid;
static t_eos_pattern g_temp_pattern;
static bool g_clip_valid;
static t_eos_pattern g_clip_pattern;
static bool g_save_as_pending;
static bool g_paste_pending;
static bool g_slot_clear_pending;
static bool g_init_pending;

/* The project page works on one loaded project, and the boot load retries
 * while the card is not ready at attach. */
static t_eos_project g_project;
static bool g_project_loaded;
static uint8_t g_project_slot;
static bool g_project_boot_pending;
static uint16_t g_project_boot_tries;

/* The browser chain edits this song; the live pattern no longer owns it. */
t_eos_song g_chain_song;
static t_eos_chain_run g_chain_run;
static bool g_chain_on;

/* The snapshot and the clipboard are two full patterns in external RAM. The
 * budget keeps a future change from growing them without a decision. */
typedef char eos_app_history_fits_budget[
    ((2u * sizeof(t_eos_pattern)) <= EOS_APP_HISTORY_BUDGET) ? 1 : -1];

/*----- Extern function implementations ------------------------------*/

void eos_app_panel_attach(void) {

    g_ui.chain = &g_chain_song;
    eos_song_init(&g_chain_song);

    ft_register_panel_callback(BUTTON_EVENT, _button_callback);
    ft_register_panel_callback(TRIGGER_EVENT, _trigger_callback);
    ft_register_panel_callback(KNOB_EVENT, _knob_callback);
    ft_register_panel_callback(ENCODER_EVENT, _encoder_callback);

    g_painted_once = false;
    g_gfx_valid = false;
    g_painted_layer = 0xffu;
    g_clear_pending = false;

    eos_display_init(_display_pixel);

    eos_project_init(&g_project);
    g_project_loaded = false;
    g_project_slot = 0xffu;
    g_project_boot_pending = true;
    g_project_boot_tries = 0u;

    if (_project_boot_try()) {
        g_project_boot_pending = false;
    }
}

void eos_app_project_restore(void) {

    g_project_boot_pending = false;
    g_project_boot_tries = 0u;
    (void)_project_boot_try();
}

void eos_app_panel_paint(uint32_t now_half_ms) {

    uint32_t elapsed_half;
    uint32_t tick_ms;

    if (g_painted_once &&
        ((uint32_t)(now_half_ms - g_last_paint) <
         EOS_PANEL_PAINT_HALF_MS)) {
        return;
    }

    elapsed_half = g_painted_once
                       ? (uint32_t)(now_half_ms - g_last_paint)
                       : 0u;

    g_last_paint = now_half_ms;
    g_painted_once = true;

    /* A card can finish mounting after attach. Retry at 30 Hz, then give up
     * so a missing card costs nothing after the window. */
    if (g_project_boot_pending) {

        if (_project_boot_try()) {
            g_project_boot_pending = false;
        } else if (++g_project_boot_tries >= EOS_PROJECT_BOOT_TRIES) {
            g_project_boot_pending = false;
        }
    }

    tick_ms = elapsed_half / 2u;

    if (tick_ms > 0xffffu) {
        tick_ms = 0xffffu;
    }

    _paint_leds((uint16_t)tick_ms);
}

/*----- Static function implementations ------------------------------*/

static void _mark_unsaved(void) {

    g_dirty = 1;
    g_unsaved = 1;
}

static void _scan_bank(void) {

    const t_eos_storage *storage = eos_storage_fatfs();
    int result;

    memset(g_bank_map, 0, sizeof(g_bank_map));
    g_bank_map_valid = false;

    if (storage != 0) {
        result = eos_storage_pattern_map(storage, 0, g_bank_map,
                                         sizeof(g_bank_map));
        if (result == EOS_STORAGE_OK) {
            g_bank_map_valid = true;
        } else {
            memset(g_bank_map, 0, sizeof(g_bank_map));
        }
    }

    memcpy(g_ui.bank_map, g_bank_map, sizeof(g_bank_map));
    g_ui.bank_map_valid = g_bank_map_valid;
}

static void _refresh_sample_map(void) {

    const volatile t_eos_sample_registry *registry =
        &eos_shared_cpu()->samples;
    uint8_t slot;

    memset(g_screen.sample_map, 0, sizeof(g_screen.sample_map));
    g_screen.sample_map_valid = true;

    for (slot = 0; slot < EOS_SAMPLE_BANK_SLOTS; slot++) {
        if (registry->entry[slot].used != 0) {
            g_screen.sample_map[slot >> 3] |= (uint8_t)(1u << (slot & 7u));
        }
    }
}

static uint8_t _part_sample_slot(void) {

    uint16_t slot = eos_patch_get(&g_pattern.part[g_ui.part],
                                  EOS_P_SAMPLE_SLOT);

    return (uint8_t)(slot & (EOS_SAMPLE_BANK_SLOTS - 1u));
}

static void _refresh_sample_info(void) {

    const volatile t_eos_sample_entry *entry =
        &eos_shared_cpu()->samples.entry[g_screen.slot];

    g_screen.sample_valid = entry->used != 0;
    g_screen.sample_pcm = 0;

    if (g_screen.sample_valid) {
        g_screen.sample_frames = entry->frames;
        g_screen.sample_rate = entry->rate;
        g_screen.sample_loop_start = entry->loop_start;
        g_screen.sample_loop_end = entry->loop_end;
        g_screen.sample_channels = entry->channels;
        g_screen.sample_root = entry->root;
        g_screen.sample_pcm =
            (const int16_t *)(uintptr_t)(EOS_SAMPLE_ARENA_CPU_BASE +
                                         entry->offset);
    }

    g_screen.sample_editable =
        (g_screen.slot == _part_sample_slot()) &&
        (eos_patch_get(&g_pattern.part[g_ui.part], EOS_P_OSC1_TYPE) ==
         EOS_OSC_SAMPLE);

    g_screen.sample_start = eos_patch_get(&g_pattern.part[g_ui.part],
                                          EOS_P_SAMPLE_START);
    g_screen.sample_end = eos_patch_get(&g_pattern.part[g_ui.part],
                                        EOS_P_SAMPLE_END);
    g_screen.sample_loop = eos_patch_get(&g_pattern.part[g_ui.part],
                                         EOS_P_SAMPLE_LOOP);
    g_screen.sample_tune = eos_patch_get(&g_pattern.part[g_ui.part],
                                         EOS_P_SAMPLE_TUNE);
}

static void _load_pattern(void) {
    const t_eos_storage *storage = eos_storage_fatfs();
    uint8_t slot = eos_ui_slot_of(&g_ui);
    int result;

    if (storage == 0) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    if (!eos_storage_has_pattern(storage, 0, slot)) {
        eos_screen_dialog(&g_screen, "NO FILE", "CHOOSE A SLOT");
        return;
    }

    result = eos_storage_load_pattern(storage, 0, slot, &g_pattern);

    if (result == 0) {
        g_dirty = 1;
        g_unsaved = 0;
        eos_app_sample_import_pattern();
    }

    eos_panel_storage_message(&g_screen, result, false);

    if ((result == 0) && (eos_app_sample_missing() > 0u)) {
        eos_panel_sample_message(&g_screen, EOS_PANEL_SAMPLE_MISSING);
    }
}

static bool _slot_occupied(uint8_t slot) {

    const t_eos_storage *storage = eos_storage_fatfs();

    return (storage != 0) && eos_storage_has_pattern(storage, 0, slot);
}

/** Write the live pattern to one slot, and say what happened. */
static void _refresh_song_map(void) {

    const t_eos_storage *storage = eos_storage_fatfs();

    memset(g_screen.song_map, 0, sizeof(g_screen.song_map));
    g_screen.song_map_valid = (storage != NULL) &&
        (eos_storage_song_map(storage, 0, g_screen.song_map,
                              sizeof(g_screen.song_map)) == 0);
}

static void _load_song(uint8_t slot) {

    const t_eos_storage *storage = eos_storage_fatfs();
    int result = EOS_STORAGE_E_OPEN;

    if (storage != NULL) {
        result = eos_storage_load_song(storage, 0, slot, &g_chain_song);
    }

    if (result != 0) {
        eos_song_init(&g_chain_song);
    }

    g_screen.song = slot;
    eos_screen_open(&g_screen, EOS_SCREEN_SONG);
    eos_screen_toast(&g_screen, (result == 0) ? "SONG LOADED" : "NEW SONG");
}

static void _save_song(uint8_t slot) {

    const t_eos_storage *storage = eos_storage_fatfs();

    if (storage == NULL) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    if (eos_storage_save_song(storage, 0, slot, &g_chain_song) == 0) {
        g_screen.song = slot;
        g_screen.song_map_valid = false;
        eos_screen_toast(&g_screen, "SONG SAVED");
    } else {
        eos_screen_toast(&g_screen, "SONG SAVE FAILED");
    }
}

static void _erase_song(uint8_t slot) {

    const t_eos_storage *storage = eos_storage_fatfs();

    if (storage == NULL) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    if (eos_storage_erase_song(storage, 0, slot) == 0) {
        g_screen.song_map_valid = false;
        eos_screen_toast(&g_screen, "SONG ERASED");
    } else {
        eos_screen_toast(&g_screen, "SONG ERASE FAILED");
    }
}

static void _save_slot(uint8_t slot) {

    const t_eos_storage *storage = eos_storage_fatfs();
    int result;

    if (storage == 0) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    result = eos_storage_save_pattern(storage, 0, slot, &g_pattern);

    if (result == 0) {
        g_unsaved = 0;
        _scan_bank();
    }

    eos_panel_storage_message(&g_screen, result, true);
}

/** Write the clipboard pattern into one slot. */
static void _paste_slot(uint8_t slot) {
    const t_eos_storage *storage = eos_storage_fatfs();
    int result;

    if (storage == 0) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    result = eos_storage_save_pattern(storage, 0, slot, &g_clip_pattern);

    if (result == 0) {
        _scan_bank();
        eos_screen_toast(&g_screen, "PASTED");
    } else {
        eos_panel_storage_message(&g_screen, result, true);
    }
}

/** Erase one slot and its backup. */
static void _erase_slot(uint8_t slot) {
    const t_eos_storage *storage = eos_storage_fatfs();
    int result;

    if (storage == 0) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    result = eos_storage_erase_pattern(storage, 0, slot);

    if (result == 0) {
        _scan_bank();
        eos_screen_toast(&g_screen, "SLOT CLEARED");
    } else {
        eos_panel_storage_message(&g_screen, result, false);
    }
}

/** Put a loaded project on the live pattern: settings and first pattern. */
static void _project_apply(const t_eos_project *project) {

    const t_eos_storage *storage = eos_storage_fatfs();

    if (storage == 0) {
        return;
    }

    if ((project != 0) && (project->pattern_count > 0u)) {
        if (eos_storage_load_pattern(storage, 0, project->patterns[0],
                                     &g_pattern) == 0) {
            g_dirty = 1;
            g_unsaved = 0;
        }
    }

    if (project != 0) {
        g_pattern.bpm = project->bpm;
        g_pattern.root = project->root;
        g_pattern.scale = project->scale;
    }

    eos_app_sample_import_pattern();
}

/** The project name follows the live pattern name on a new save. */
static void _project_name(void) {

    size_t i;

    memset(g_project.name, 0, sizeof(g_project.name));

    for (i = 0u; (i + 1u < sizeof(g_project.name)) &&
                 (g_pattern.name[i] != '\0'); i++) {
        g_project.name[i] = g_pattern.name[i];
    }

    if (g_project.name[0] == '\0') {
        memcpy(g_project.name, "PROJECT", 8u);
    }
}

/**
 * Create the first-run project on an empty mounted card.
 *
 * Slot 0 holds the default pattern and project; the project save sets
 * PRJ.LAST, so the next boot takes the normal load path. An existing
 * pattern or project in slot 0 is never overwritten, and a failed project
 * save removes the pattern this function just wrote so the next boot can
 * retry cleanly.
 */
static bool _factory_project(void) {

    const t_eos_storage *storage = eos_storage_fatfs();
    t_eos_project project;
    char old_name[EOS_PATTERN_NAME_LEN];

    if ((storage == NULL) || eos_storage_has_pattern(storage, 0, 0u) ||
        eos_storage_has_project(storage, 0, 0u)) {
        return false;
    }

    memcpy(old_name, g_pattern.name, sizeof(old_name));
    memcpy(g_pattern.name, "FACTORY", 8u);

    if (eos_storage_save_pattern(storage, 0, 0u, &g_pattern) != 0) {
        memcpy(g_pattern.name, old_name, sizeof(old_name));
        return false;
    }

    eos_project_init(&project);
    memcpy(project.name, "FACTORY", 8u);
    project.bpm = g_pattern.bpm;
    project.root = g_pattern.root;
    project.scale = g_pattern.scale;
    (void)eos_project_add_pattern(&project, 0u);

    if (eos_storage_save_project(storage, 0, 0u, &project) != 0) {
        (void)eos_storage_erase_pattern(storage, 0, 0u);
        memcpy(g_pattern.name, old_name, sizeof(old_name));
        return false;
    }

    g_project = project;
    g_project_loaded = true;
    g_project_slot = 0u;
    g_screen.project = 0u;
    g_dirty = 1;
    g_unsaved = 0;

    return true;
}

/** Boot load: the last saved project, its settings and its first pattern.
 *
 * @return true when the card is ready, or when there is nothing to load.
 *         false asks the paint path to try again.
 */
static bool _project_boot_try(void) {

    const t_eos_storage *storage = eos_storage_fatfs();
    uint8_t slot;

    if (storage == 0) {
        return false;
    }

    if (eos_storage_fatfs_status() != EOS_STORAGE_MOUNT_OK) {
        return false;
    }

    if (!eos_storage_last_project(storage, 0, &slot)) {
        (void)_factory_project();
        return true;
    }

    /* A bad file does not get better; keep the defaults and stop. */
    if (eos_storage_load_project(storage, 0, slot, &g_project) != 0) {
        return true;
    }

    g_project_loaded = true;
    g_project_slot = slot;
    g_screen.project = slot;
    _project_apply(&g_project);

    return true;
}

/** ENTER on the project page: load the selected slot into the live state. */
static void _project_load(void) {

    const t_eos_storage *storage = eos_storage_fatfs();
    t_eos_project project;
    int result;

    if (storage == 0) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    result = eos_storage_load_project(storage, 0, g_screen.project, &project);

    if (result != EOS_STORAGE_OK) {
        eos_panel_storage_message(&g_screen, result, false);
        return;
    }

    g_project = project;
    g_project_loaded = true;
    g_project_slot = g_screen.project;
    g_project_boot_pending = false;
    _project_apply(&g_project);
    eos_screen_toast(&g_screen, "PROJECT LOADED");
}

/** WRITE saves the working project; SHIFT + WRITE collects first. */
static void _project_save(bool collect) {

    const t_eos_storage *storage = eos_storage_fatfs();
    int result;

    if (storage == 0) {
        eos_panel_storage_mount_message(&g_screen, eos_storage_fatfs_status());
        return;
    }

    if (collect || !g_project_loaded) {
        eos_project_init(&g_project);
        _project_name();
    }

    if (collect) {
        result = eos_storage_collect_project(storage, 0, &g_project);

        if (result != EOS_STORAGE_OK) {
            eos_project_init(&g_project);
            g_project_loaded = false;
            g_project_slot = 0xffu;
            eos_panel_storage_message(&g_screen, result, false);
            return;
        }
    }

    g_project.bpm = g_pattern.bpm;
    g_project.root = g_pattern.root;
    g_project.scale = g_pattern.scale;

    result = eos_storage_save_project(storage, 0, g_screen.project, &g_project);

    if (result != EOS_STORAGE_OK) {
        eos_panel_storage_message(&g_screen, result, true);
        return;
    }

    g_project_loaded = true;
    g_project_slot = g_screen.project;
    g_project_boot_pending = false;
    eos_screen_toast(&g_screen, collect ? "PROJECT COLLECTED"
                                       : "PROJECT SAVED");
}

/** The SYSTEM overlay: page keys, and the project page actions. */
static void _system_button(uint8_t index, bool state) {

    /* SHIFT is a held modifier; its release must reach the latch. */
    if (index == EOS_BTN_SHIFT) {
        (void)eos_ui_button(&g_ui, &g_pattern, index, state);
        return;
    }

    if (!state) {
        return;
    }

    if (index == EOS_BTN_EXIT) {
        (void)eos_screen_back(&g_screen);
        return;
    }

    if (index == EOS_BTN_LEFT) {
        g_screen.system_page = (uint8_t)((g_screen.system_page + 5u) % 6u);
        return;
    }

    if (index == EOS_BTN_RIGHT) {
        g_screen.system_page = (uint8_t)((g_screen.system_page + 1u) % 6u);
        return;
    }

    if (g_screen.system_page == EOS_MIDI_PAGE) {

        if (index == EOS_BTN_ENTER) {
            eos_app_midi_set_clock_source(
                (eos_app_midi_clock_source() == EOS_MIDI_CLOCK_SOURCE_EXTERNAL)
                    ? EOS_MIDI_CLOCK_SOURCE_INTERNAL
                    : EOS_MIDI_CLOCK_SOURCE_EXTERNAL);
            eos_screen_toast(&g_screen,
                             (eos_app_midi_clock_source() ==
                              EOS_MIDI_CLOCK_SOURCE_EXTERNAL)
                                 ? "CLOCK MIDI"
                                 : "CLOCK INT");
            return;
        }

        if (index == EOS_BTN_WRITE) {
            eos_app_midi_set_clock_send(!eos_app_midi_clock_send());
            eos_screen_toast(&g_screen,
                             eos_app_midi_clock_send() ? "CLOCK SEND ON"
                                                       : "CLOCK SEND OFF");
            return;
        }

        return;
    }

    if (g_screen.system_page != EOS_PROJECT_PAGE) {
        return;
    }

    if (index == EOS_BTN_ENTER) {
        _project_load();
        return;
    }

    if (index == EOS_BTN_WRITE) {
        _project_save(g_ui.shift);
    }
}

static void _paint_leds(uint16_t elapsed_ms) {

    t_eos_ui_leds leds;
    uint8_t pad;
    uint8_t bar;

    if ((g_ui.layer == EOS_LAYER_PATTERN) && (!g_ui.bank_map_valid)) {
        _scan_bank();
    }

    eos_ui_refresh_leds(&g_ui, &g_pattern, &leds);

    ft_set_led(LED_SEQUENCER, g_ui.layer == EOS_LAYER_SEQUENCER);
    ft_set_led(LED_KEYBOARD, g_ui.layer == EOS_LAYER_PART);
    ft_set_led(LED_PATTERN_SET, g_ui.layer == EOS_LAYER_PATTERN);

    for (pad = 0; pad < EOS_PAD_COUNT; pad++) {
        ft_set_led((t_led_index)(LED_PAD_0_RED + (pad * 2)),
                   leds.pad_red[pad]);
        ft_set_led((t_led_index)(LED_PAD_0_BLUE + (pad * 2)),
                   leds.pad_blue[pad]);
    }

    /* The sample list shows occupancy on the pad LEDs, not the keyboard. */
    if ((g_screen.kind == EOS_SCREEN_SAMPLES) && g_screen.sample_map_valid) {
        uint8_t page = (uint8_t)(g_screen.slot / EOS_PAD_COUNT);

        if (page > 3u) {
            page = 3u;
        }

        for (pad = 0; pad < EOS_PAD_COUNT; pad++) {
            uint8_t slot = (uint8_t)((page * EOS_PAD_COUNT) + pad);
            bool used = ((g_screen.sample_map[slot >> 3] >>
                          (slot & 7u)) & 1u) != 0;

            ft_set_led((t_led_index)(LED_PAD_0_RED + (pad * 2)), used);
            ft_set_led((t_led_index)(LED_PAD_0_BLUE + (pad * 2)),
                       slot == g_screen.slot);
        }
    }

    for (bar = 0; bar < EOS_BAR_COUNT; bar++) {
        ft_set_led((t_led_index)(LED_BAR_0_RED + bar), leds.bar_red[bar]);
    }

    ft_set_led(LED_BAR_0_BLUE, leds.bar_blue[0]);
    ft_set_led(LED_BAR_1_BLUE, leds.bar_blue[1]);
    ft_set_led(LED_BAR_2_BLUE, leds.bar_blue[2]);
    ft_set_led(LED_BAR_3_BLUE, leds.bar_blue[3]);

    ft_set_led(LED_PLAY, g_playing);
    ft_set_led(LED_REC, g_ui.recording);
    ft_set_led(LED_PART_MUTE, g_ui.mute_armed);
    ft_set_led(LED_TOUCH_SCALE, leds.touch_led);

    _paint_display(elapsed_ms);
}

/**
 * @brief   Draw the scene number and its name on the panel.
 *
 * While the name editor is open the second line is what has been typed so
 * far plus a cursor, and the rest of the panel is the key legend, because
 * the pads type letters rather than play.
 */
static void _paint_display(uint16_t elapsed_ms) {

    t_eos_screen_status status;
    const volatile t_eos_playhead_state *playhead;

    eos_screen_tick(&g_screen, elapsed_ms);

    playhead = eos_publish_playhead(&g_publish);
    status.bpm = g_pattern.bpm;
    status.scene = g_ui.scene;
    status.part = g_ui.part;
    status.bar = (playhead != 0) ? (uint8_t)(playhead->step / 16u) : 0u;
    status.step = (playhead != 0) ? (uint8_t)(playhead->step % 16u) : 0u;
    status.playing = g_playing;
    status.recording = g_ui.recording;
    status.dirty = (g_unsaved != 0);
    status.swing = g_pattern.swing;
    status.card_ready = (eos_storage_fatfs() != NULL);
    status.version = EOS_SHARED_VERSION;
    status.project = g_project_loaded ? &g_project : NULL;
    status.project_loaded = g_project_loaded;
    status.project_slot = g_project_slot;
    status.song = &g_chain_song;
    status.song_map_valid = g_screen.song_map_valid;
    status.clock_external =
        (eos_app_midi_clock_source() == EOS_MIDI_CLOCK_SOURCE_EXTERNAL);
    status.clock_send = eos_app_midi_clock_send();
    memcpy(status.song_map, g_screen.song_map, sizeof(status.song_map));

    if (eos_ui_naming(&g_ui)) {
        g_gfx_valid = false;
        eos_display_init(_display_pixel);
        _paint_text_display(&status);
        return;
    }

    /* The performance overlay is text, but a dialog must stay visible. */
    if (g_ui.perform_mod && (!g_screen.dialog_open)) {
        g_gfx_valid = false;
        eos_display_init(_display_pixel);
        _paint_text_display(&status);
        return;
    }

    if (g_ui.layer != g_painted_layer) {
        g_painted_layer = g_ui.layer;
        eos_panel_follow_layer(&g_screen, g_ui.layer);

        if (g_ui.layer == EOS_LAYER_PATTERN) {
            _scan_bank();
        }
    }

    memcpy(status.bank_map, g_ui.bank_map, sizeof(status.bank_map));
    status.bank_map_valid = g_ui.bank_map_valid;

    if (g_screen.kind == EOS_SCREEN_SAMPLE) {
        g_screen.slot = _part_sample_slot();
        _refresh_sample_info();
    } else {
        g_screen.slot = g_ui.browse_slot;
    }
    if (g_screen.kind == EOS_SCREEN_SAMPLE) {
        _refresh_sample_info();
    } else if (g_screen.kind == EOS_SCREEN_SAMPLES) {
        g_screen.slot = eos_ui_sample_slot_of(&g_ui);
        _refresh_sample_map();
    } else {
        g_screen.slot = g_ui.browse_slot;
    }

    if ((g_ui.layer == EOS_LAYER_SEQUENCER) && g_ui.lock_focus) {
        g_screen.step = g_ui.lock_step;
    }

    eos_screen_draw(&g_screen, &g_pattern, &g_ui, &status, &g_gfx);
    _flush_gfx();
}

static void _paint_text_display(const t_eos_screen_status *status) {

    char line[EOS_DISPLAY_LINE_LEN];

    eos_screen_status_line(status, line, EOS_DISPLAY_LINE_LEN);
    eos_display_show(0, line);

    /* The pattern name editor has its own two lines and legend. */
    if (g_ui.pattern_name_edit) {

        eos_display_scene_name(line, g_pattern.name, true);
        eos_display_show(1, line);
        eos_display_chars_title(line, g_ui.name_page);
        eos_display_show(2, line);
        eos_display_show(3, "BARS PICK PAGE");
        eos_display_show(4, "ENTER OK EXIT NO");
        eos_display_show(5, "ERASE DELETES");
        return;
    }

    if (g_ui.scene >= EOS_SCENE_COUNT) {
        return;
    }

    eos_display_scene_name(line, g_pattern.scene[g_ui.scene].name,
                           g_ui.name_edit);
    eos_display_show(1, line);

    if (g_ui.name_edit) {

        eos_display_chars_title(line, g_ui.name_page);
        eos_display_show(2, line);
        eos_display_show(3, "BARS PICK PAGE");
        eos_display_show(4, "ENTER OK EXIT NO");
        eos_display_show(5, "ERASE DELETES");
        return;
    }

    /* Armed performance controls say which knobs they took, and where the
     * wheel and aftertouch are, so nothing goes quiet. */
    if (g_ui.perform_mod) {

        eos_display_perf_title(line);
        eos_display_show(2, line);
        eos_display_perf_line(line, 0, g_ui.modwheel);
        eos_display_show(3, line);
        eos_display_perf_line(line, 1, g_ui.aftertouch);
        eos_display_show(4, line);
        eos_display_show(5, "EXIT LEAVES");
        return;
    }

    /* The editor legend goes away with the editor. */
    eos_display_show(2, "");
    eos_display_show(3, "");
    eos_display_show(4, "");
    eos_display_show(5, "");
}

/** Send only the pixels that changed since the last shell paint. */
static void _flush_gfx(void) {

    uint8_t y;
    uint8_t x;

    for (y = 0; y < EOS_GFX_HEIGHT; y++) {
        for (x = 0; x < EOS_GFX_WIDTH; x++) {

            bool lit = eos_gfx_get(&g_gfx, (int16_t)x, (int16_t)y);

            if (g_gfx_valid &&
                (lit == eos_gfx_get(&g_gfx_shown, (int16_t)x, (int16_t)y))) {
                continue;
            }

            _display_pixel(x, y, lit);
        }
    }

    memcpy(&g_gfx_shown, &g_gfx, sizeof(g_gfx_shown));
    g_gfx_valid = true;
}

/**
 * @brief   Where a display pixel goes: the panel, lit or dark.
 *
 * The display service sends the bit as it is stored in the LCD, where a set
 * bit is a dark pixel, so `lit` is inverted here. The demo app does the same.
 */
static void _display_pixel(uint16_t x, uint16_t y, bool lit) {

    svc_display_put_pixel(x, y, !lit);
}

static void _button_callback(uint8_t index, bool state) {

    bool answered = false;
    bool yes = false;

    /* Leaving the sample detail stops an audition that is still held. */
    if (g_sample_audition && (g_screen.kind != EOS_SCREEN_SAMPLE)) {
        eos_live_note_off(&eos_shared_cpu()->live, g_ui.part,
                          g_sample_audition_note);
        g_sample_audition = false;
    }

    /* A name editor takes every key until it closes. */
    if (eos_ui_naming(&g_ui)) {
        if (eos_ui_button(&g_ui, &g_pattern, index, state)) {
            _mark_unsaved();
        }
        return;
    }

    /* In the song editor EXIT returns to the song list. */
    if (state && (index == EOS_BTN_EXIT) && (g_screen.kind == EOS_SCREEN_SONG)) {
        eos_screen_open(&g_screen, EOS_SCREEN_PATTERN);
        return;
    }

    /* SHIFT + EXIT in the browser puts the temporary snapshot back. */
    if (state && (index == EOS_BTN_EXIT) && g_ui.shift && g_temp_valid &&
        (!g_screen.dialog_open) && (g_screen.kind == EOS_SCREEN_PATTERN)) {
        g_pattern = g_temp_pattern;
        _mark_unsaved();
        eos_screen_toast(&g_screen, "RELOADED");
        return;
    }

    /* The SYSTEM overlay owns its keys while no dialog waits. */
    if ((g_screen.kind == EOS_SCREEN_SYSTEM) && (!g_screen.dialog_open)) {
        _system_button(index, state);
        return;
    }

    /* The screen gets EXIT and dialog keys before the layer does. */
    if (eos_panel_button(&g_screen, &g_ui, index, state, &answered, &yes)) {

        if (answered) {

            if (yes && g_clear_pending &&
                (g_ui.scene < EOS_SCENE_COUNT)) {
                eos_scene_clear(&g_pattern.scene[g_ui.scene]);
                _mark_unsaved();
                eos_screen_toast(&g_screen, "SCENE CLEARED");
            }

            if (yes && g_load_pending) {
                _load_pattern();
            }

            if (yes && g_save_as_pending) {
                _save_slot(eos_ui_slot_of(&g_ui));
            }

            if (yes && g_paste_pending) {
                _paste_slot(eos_ui_slot_of(&g_ui));
            }

            if (yes && g_slot_clear_pending) {
                _erase_slot(eos_ui_slot_of(&g_ui));
            }

            if (yes && g_init_pending) {
                eos_patch_defaults(&g_pattern);
                _mark_unsaved();
                eos_screen_toast(&g_screen, "NEW PATTERN");
            }

            g_clear_pending = false;
            g_load_pending = false;
            g_save_as_pending = false;
            g_paste_pending = false;
            g_slot_clear_pending = false;
            g_init_pending = false;
        }
        return;
    }

    switch (index) {

    case EOS_BTN_KEYBOARD:

        /* SHIFT + KEYBOARD opens the sample list from any workspace. */
        if (state && g_ui.shift) {
            g_ui.layer = EOS_LAYER_PART;
            g_screen.slot = eos_ui_sample_slot_of(&g_ui);
            eos_screen_open(&g_screen, EOS_SCREEN_SAMPLES);
            return;
        }
        break;

    case EOS_BTN_LEFT:
    case EOS_BTN_RIGHT:

        if (g_screen.kind == EOS_SCREEN_SAMPLES) {
            if (state) {
                uint8_t step = (index == EOS_BTN_RIGHT) ? 1u : 3u;

                g_ui.sample_page = (uint8_t)((g_ui.sample_page + step) & 0x03u);
                g_screen.slot = eos_ui_sample_slot_of(&g_ui);
            }
            return;
        }
        break;

    case EOS_BTN_BAR_0:
    case EOS_BTN_BAR_1:
    case EOS_BTN_BAR_2:
    case EOS_BTN_BAR_3:

        if (g_screen.kind == EOS_SCREEN_SAMPLES) {
            if (state) {
                g_ui.sample_page = (uint8_t)(index - EOS_BTN_BAR_0);
                g_screen.slot = eos_ui_sample_slot_of(&g_ui);
            }
            return;
        }
        break;

    case EOS_BTN_PLAY:
        if (state) {
            g_playing = true;
        }
        return;

    case EOS_BTN_STOP:

        /* SHIFT + STOP starts a new pattern, after a confirm. */
        if (state && g_ui.shift && (g_screen.kind == EOS_SCREEN_PATTERN)) {
            eos_screen_dialog(&g_screen, "NEW PATTERN", "ENTER YES EXIT NO");
            g_init_pending = true;
            return;
        }

        if (state) {
            g_playing = false;
        }
        return;

    case EOS_BTN_TAP: {

        uint16_t bpm;

        if (!state) {
            return;
        }

        /* clock_get() counts half milliseconds. */
        bpm = eos_ui_tap_tempo(&g_ui, clock_get() / 2u);

        if (bpm != 0u) {
            g_pattern.bpm = bpm;
            _mark_unsaved();
            eos_screen_toast(&g_screen, "TAP TEMPO");
            ft_printf("tap %d bpm", (int)bpm);
        }
        return;
    }

    case EOS_BTN_STEP_JUMP: {

        const volatile t_eos_playhead_state *state =
            eos_publish_playhead(&g_publish);

        if (state != 0) {
            eos_publish_seek(&g_publish, ((state->step / 16u) + 1u) * 16u);
        }
        return;
    }

    case EOS_BTN_WRITE: {

        const t_eos_storage *storage = eos_storage_fatfs();
        uint8_t slot = eos_ui_slot_of(&g_ui);
        int result;

        if (!state) {
            return;
        }

        if (g_screen.kind == EOS_SCREEN_SONG) {
            _save_song(g_screen.song);
            return;
        }

        if (g_ui.browse_songs && (g_screen.kind == EOS_SCREEN_PATTERN)) {
            _save_song(eos_ui_song_slot_of(&g_ui));
            return;
        }

        /* In the sample list WRITE imports the selected slot. */
        if (g_screen.kind == EOS_SCREEN_SAMPLES) {
            eos_app_sample_import_slot(eos_ui_sample_slot_of(&g_ui));
            return;
        }

        /* In the browser WRITE saves; SHIFT + WRITE saves a copy. Both ask
         * before a slot with a pattern in it is replaced. */
        if (g_screen.kind == EOS_SCREEN_PATTERN) {

            if (_slot_occupied(slot)) {
                eos_screen_dialog(&g_screen, "OVERWRITE PATTERN",
                                  "ENTER YES EXIT NO");
                g_save_as_pending = true;
                return;
            }

            _save_slot(slot);
            return;
        }

        /* SHIFT + WRITE imports the part's WAV instead of saving a pattern. */
        if (g_ui.shift) {
            eos_app_sample_import();
            return;
        }

        if (storage == 0) {
            eos_panel_storage_mount_message(&g_screen,
                                            eos_storage_fatfs_status());
            ft_print("save: storage unavailable");
            return;
        }

        result = eos_storage_save_pattern(storage, 0, slot, &g_pattern);

        if (result == 0) {
            g_unsaved = 0;
            _scan_bank();
        }

        eos_panel_storage_message(&g_screen, result, true);

        ft_printf("save %d slot %d", result, (int)slot + 1);
        return;
    }

    case EOS_BTN_GATE_ARP:

        /* In the browser the key runs the song chain; SHIFT clears it. */
        if (state && (g_screen.kind == EOS_SCREEN_PATTERN)) {

            if (g_ui.shift) {

                g_chain_song.length = 0;
                eos_chain_stop(&g_chain_run);
                g_chain_on = false;
                eos_screen_toast(&g_screen, "CHAIN CLEARED");
            } else if (g_chain_on) {

                eos_chain_stop(&g_chain_run);
                g_chain_on = false;
                eos_screen_toast(&g_screen, "CHAIN OFF");
            } else if (g_chain_song.length > 0u) {

                eos_chain_start(&g_chain_run);
                g_chain_on = true;
                eos_screen_toast(&g_screen, "CHAIN ON");
            } else {
                eos_screen_toast(&g_screen, "NO ENTRIES");
            }
            return;
        }
        break;

    case EOS_BTN_MFX_HOLD:

        /* In the browser MFX_HOLD copies the live pattern and SHIFT pastes
         * it into the selected slot. */
        if (state && (g_screen.kind == EOS_SCREEN_PATTERN)) {

            uint8_t slot = eos_ui_slot_of(&g_ui);

            if (g_ui.shift) {

                if (!g_clip_valid) {
                    eos_screen_toast(&g_screen, "NOTHING COPIED");
                    return;
                }

                if (_slot_occupied(slot)) {
                    eos_screen_dialog(&g_screen, "PASTE PATTERN",
                                      "ENTER YES EXIT NO");
                    g_paste_pending = true;
                    return;
                }

                _paste_slot(slot);
                return;
            }

            g_clip_pattern = g_pattern;
            g_clip_valid = true;
            eos_screen_toast(&g_screen, "COPIED");
            return;
        }
        break;

    case EOS_BTN_PART_ERASE:

        if (state && (g_screen.kind == EOS_SCREEN_SONG)) {
            if (eos_song_remove(&g_chain_song, g_screen.entry)) {
                if (g_screen.entry >= g_chain_song.length) {
                    g_screen.entry = (g_chain_song.length > 0u)
                                         ? (uint8_t)(g_chain_song.length - 1u)
                                         : 0u;
                }
                eos_screen_toast(&g_screen, "ENTRY REMOVED");
            }
            return;
        }

        if (state && (g_screen.kind == EOS_SCREEN_PATTERN) && g_ui.browse_songs) {
            _erase_song(eos_ui_song_slot_of(&g_ui));
            return;
        }

        /* In the browser PART_ERASE clears the slot; SHIFT renames. */
        if (state && (g_screen.kind == EOS_SCREEN_PATTERN)) {

            if (g_ui.shift) {
                eos_ui_pattern_name_begin(&g_ui, &g_pattern);
            } else {
                eos_screen_dialog(&g_screen, "CLEAR SLOT",
                                  "ENTER YES EXIT NO");
                g_slot_clear_pending = true;
            }
            return;
        }

        /* Clearing a scene loses its mutes and name, so ask first. */
        if (state && (g_ui.layer == EOS_LAYER_PERFORM) && g_ui.mute_armed &&
            (!g_ui.shift) && (g_ui.scene < EOS_SCENE_COUNT)) {
            eos_screen_dialog(&g_screen, "CLEAR SCENE", "ENTER YES EXIT NO");
            g_clear_pending = true;
            return;
        }
        break;

    case EOS_BTN_ENTER: {

        if (state && (g_screen.kind == EOS_SCREEN_PATTERN) && g_ui.browse_songs) {
            _load_song(eos_ui_song_slot_of(&g_ui));
            return;
        }

        /* The sample detail auditions its sample while ENTER is held. */
        if (g_screen.kind == EOS_SCREEN_SAMPLE) {

            volatile t_eos_live_ring *live = &eos_shared_cpu()->live;

            if (state && g_ui.shift) {
                eos_patch_set(&g_pattern.part[g_ui.part],
                              EOS_P_SAMPLE_SLOT, g_screen.slot);
                eos_patch_set(&g_pattern.part[g_ui.part],
                              EOS_P_OSC1_TYPE, EOS_OSC_SAMPLE);
                g_screen.sample_editable = true;
                _mark_unsaved();
                eos_screen_toast(&g_screen, "SAMPLE ASSIGNED");
                return;
            }

            if (!state) {
                if (g_sample_audition) {
                    eos_live_note_off(live, g_ui.part, g_sample_audition_note);
                    g_sample_audition = false;
                }
            } else if (g_screen.sample_valid) {
                g_sample_audition_note = g_screen.sample_root;
                g_sample_audition = eos_live_note_on(live, g_ui.part,
                                                     g_sample_audition_note,
                                                     100);
            }
            return;
        }

        /* ENTER opens the selected slot; SHIFT + ENTER assigns it to the part. */
        if (g_screen.kind == EOS_SCREEN_SAMPLES) {
            if (state) {
                uint8_t slot = eos_ui_sample_slot_of(&g_ui);

                if (g_ui.shift) {
                    eos_patch_set(&g_pattern.part[g_ui.part],
                                  EOS_P_SAMPLE_SLOT, slot);
                    eos_patch_set(&g_pattern.part[g_ui.part],
                                  EOS_P_OSC1_TYPE, EOS_OSC_SAMPLE);
                    _mark_unsaved();
                    eos_screen_toast(&g_screen, "SAMPLE ASSIGNED");
                } else {
                    g_screen.slot = slot;
                    eos_screen_open(&g_screen, EOS_SCREEN_SAMPLE);
                }
            }
            return;
        }

        /* ENTER on the sampler page opens the selected part's sample detail. */
        if (state && (g_ui.layer == EOS_LAYER_PART) &&
            (g_ui.part_page == EOS_PAGE_SAMPLER)) {
            g_screen.slot = _part_sample_slot();
            eos_screen_open(&g_screen, EOS_SCREEN_SAMPLE);
            return;
        }

        if ((!state) || (g_ui.layer != EOS_LAYER_PATTERN) ||
            (g_screen.kind != EOS_SCREEN_PATTERN)) {
            return;
        }

        /* SHIFT + ENTER takes the RAM snapshot; it costs no card write. */
        if (g_ui.shift) {
            g_temp_pattern = g_pattern;
            g_temp_valid = true;
            eos_screen_toast(&g_screen, "TEMP SAVED");
            return;
        }

        if (g_unsaved) {
            eos_screen_dialog(&g_screen, "LOAD PATTERN", "ENTER YES EXIT NO");
            g_load_pending = true;
            return;
        }

        _load_pattern();
        return;
    }

    case EOS_BTN_MASTER_FX:

        /* SHIFT + MASTER_FX opens the utility pages; the plain key stays
         * with the layer (slide marking in the sequencer). */
        if (state && g_ui.shift && (g_screen.kind != EOS_SCREEN_SYSTEM)) {
            g_screen.system_page = 0u;
            eos_screen_open(&g_screen, EOS_SCREEN_SYSTEM);
            return;
        }
        break;

    default:
        break;
    }

    if (eos_ui_button(&g_ui, &g_pattern, index, state)) {

        /* The panel just edited part or master parameters, so hand them
         * to the DSP instead of waiting for the next part switch. */
        _mark_unsaved();
    }

    if (g_ui.browse_songs && !g_screen.song_map_valid) {
        _refresh_song_map();
    } else if (!g_ui.browse_songs) {
        g_screen.song_map_valid = false;
    }

    /* The performance overlay belongs to PERFORM only. */
    if (g_ui.layer != EOS_LAYER_PERFORM) {
        g_ui.perform_mod = false;
    }

    /* A layer key pushes its screen; PERFORM backs out to home. */
    eos_panel_follow_layer(&g_screen, g_ui.layer);
}

static uint8_t _record_pad(uint8_t pad, uint8_t vel, bool playing) {

    const volatile t_eos_playhead_state *playhead;
    uint32_t global_step = 0;
    uint32_t frames_to_next = 0;
    uint32_t frames_per_step = 0;

    if (playing) {

        playhead = eos_publish_playhead(&g_publish);

        if ((playhead == 0) || (!playhead->playing)) {
            return 0xffu;
        }

        global_step = playhead->step;
        frames_to_next = playhead->frames_to_next;
        frames_per_step = playhead->frames_per_step;
    }

    return eos_ui_record(&g_ui, &g_pattern, g_ui.layer, pad, vel, playing,
                         global_step, frames_to_next, frames_per_step);
}

static void _record_result(uint8_t step) {

    if (step != 0xffu) {
        g_screen.step = step;
        _mark_unsaved();
    }
}

int16_t eos_app_chain_tick(uint32_t step) {

    if (!g_chain_on) {
        return -1;
    }

    return eos_chain_tick(&g_chain_run, &g_chain_song, step);
}

static void _trigger_callback(uint8_t pad, uint8_t vel, bool state) {

    /* The name editors take the pads as characters. */
    if (eos_ui_naming(&g_ui)) {
        if (eos_ui_pad(&g_ui, &g_pattern, pad, state)) {
            _mark_unsaved();
        }
        return;
    }

    /* On the project page a pad picks one of the sixteen slots. */
    if ((g_screen.kind == EOS_SCREEN_SYSTEM) &&
        (g_screen.system_page == EOS_PROJECT_PAGE)) {
        if (state) {
            g_screen.project = (uint8_t)(pad & 0x0fu);
            eos_screen_toast(&g_screen, "PROJECT SLOT");
        }
        return;
    }

    /* In the sample list the pads select a slot, they do not play. */
    if (g_screen.kind == EOS_SCREEN_SAMPLES) {
        if (state) {
            g_ui.sample_slot = (uint8_t)(pad & 0x0fu);
            g_screen.slot = eos_ui_sample_slot_of(&g_ui);
        }
        return;
    }

    /* In the step detail the pads set the note and audition it. */
    if (g_screen.kind == EOS_SCREEN_STEP) {

        volatile t_eos_live_ring *live = &eos_shared_cpu()->live;
        uint8_t note = 0;
        bool on = false;

        if (!eos_panel_step_pad(&g_screen, &g_ui, &g_pattern, pad, vel, state,
                                &note, &on)) {
            return;
        }

        if (on) {
            _mark_unsaved();
            eos_live_note_on(live, g_ui.part, note, (vel == 0) ? 100 : vel);
        } else {
            eos_live_note_off(live, g_ui.part, note);
        }

        return;
    }

    /* KEYBOARD plays; every other layer edits. */
    if (g_ui.layer == EOS_LAYER_PART) {

        volatile t_eos_live_ring *live = &eos_shared_cpu()->live;
        uint8_t note;
        bool on;

        if (!eos_ui_key(&g_ui, pad, state, &note, &on)) {
            return;
        }

        if (on) {
            _record_result(_record_pad(pad, vel, true));
            eos_live_note_on(live, g_ui.part, note, (vel == 0) ? 100 : vel);
        } else {
            eos_live_note_off(live, g_ui.part, note);
        }

        return;
    }

    /* RECORD turns the sequencer pads into step note entry. */
    if ((g_ui.layer == EOS_LAYER_SEQUENCER) && g_ui.recording &&
        (!g_ui.shift)) {

        if (state) {
            _record_result(_record_pad(pad, vel, g_playing));
        }
        return;
    }

    if (eos_ui_pad(&g_ui, &g_pattern, pad, state)) {
        _mark_unsaved();
    }

    if ((g_ui.layer == EOS_LAYER_SEQUENCER) && (!g_ui.shift)) {
        g_screen.step = eos_ui_step_of(&g_ui, pad);
    }

    if (g_ui.layer == EOS_LAYER_PATTERN) {
        g_screen.slot = g_ui.browse_slot;
    }
}

/**
 * @brief   The eleven knobs write the selected part's parameter.
 *
 * Values arrive as 0..255 and are scaled to the engine's 10 bit range. The
 * patch keeps a copy so a published pattern and the file agree with what
 * the DSP is playing.
 */
static void _knob_callback(uint8_t index, uint8_t value) {

    t_eos_panel_edit_result result;

    /* The fifth knob edits the selected slot's root note, not the part. */
    if ((g_screen.kind == EOS_SCREEN_SAMPLE) && (index == 4u)) {

        uint8_t root = (uint8_t)(((uint16_t)value * 127u + 127u) / 255u);

        if (eos_app_sample_set_root(g_screen.slot, root)) {
            g_screen.sample_root = root;
            eos_screen_overlay(&g_screen, "SAMPLE ROOT", root, 127u);
        }
        return;
    }

    /* Trim belongs to the part that plays this slot, not to a preview. */
    if ((g_screen.kind == EOS_SCREEN_SAMPLE) && (index < 4u) &&
        (!g_screen.sample_editable)) {
        eos_screen_toast(&g_screen, "ASSIGN TO EDIT");
        return;
    }

    eos_panel_knob(&g_screen, &g_ui, &g_pattern, index, value, &result);

    if (!result.handled) {
        return;
    }

    if (result.dirty) {
        _mark_unsaved();
    }
}

static void _encoder_callback(uint8_t index, uint8_t value) {

    t_eos_panel_edit_result result;

    eos_panel_encoder(&g_screen, &g_ui, &g_pattern, index, value, &result);

    if (!result.handled) {
        return;
    }

    if (result.dirty) {
        _mark_unsaved();
    }
}

/*----- End of file --------------------------------------------------*/
