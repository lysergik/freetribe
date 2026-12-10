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
 * @file    test_app_routes.c
 *
 * @brief   The real panel and sample routes with no storage.
 *
 * The dialog tests in test_actions drive the message functions. This file
 * links `eos_app_panel.c` and `eos_app_sample.c` and calls the routes that
 * use them: WRITE, ENTER and sample import. It checks that each route asks
 * the mount status for its reason and shows that dialog.
 */

/*----- Includes -----------------------------------------------------*/

#include <sys/mman.h>
#include <unistd.h>

#include "test_host.h"

#include "freetribe.h"

#include "dev_dsp_ipc.h"
#include "eos_app.h"
#include "eos_live.h"
#include "eos_shared.h"
#include "eos_patch.h"
#include "eos_storage_fatfs.h"

/*----- Macros -------------------------------------------------------*/

#define CHECK_DIALOG(screen, title, body)                                     \
    do {                                                                      \
        check((screen).dialog_open, "the route opens a dialog", __LINE__);    \
        check((screen).dialog_depth == 1u, "the route opens one dialog",      \
              __LINE__);                                                      \
        if ((screen).dialog_open) {                                           \
            check(strcmp((screen).dialog_title[(screen).dialog_depth - 1u],   \
                         (title)) == 0,                                       \
                  "the dialog title is exact", __LINE__);                     \
            check(strcmp((screen).dialog_body[(screen).dialog_depth - 1u],    \
                         (body)) == 0,                                        \
                  "the dialog body is exact", __LINE__);                      \
        }                                                                     \
        _clear_dialogs(&(screen));                                            \
    } while (0)

/*----- Static variable definitions ----------------------------------*/

/* The product file owns these on target; the linked app files read them. */
t_eos_pattern g_pattern;
t_eos_publish g_publish;
t_eos_ui g_ui;
t_eos_screen g_screen;
uint8_t g_dirty;
uint8_t g_unsaved;

static t_eos_shared g_shared;
bool g_playing;

static void (*g_button_callback)(uint8_t, bool);
static void (*g_trigger_callback)(uint8_t, uint8_t, bool);
static void (*g_knob_callback)(uint8_t, uint8_t);
static void (*g_encoder_callback)(uint8_t, uint8_t);
static t_eos_storage_mount g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
static uint32_t g_led_calls;
static uint32_t g_pixel_calls;

/*----- Static function implementations ------------------------------*/

static void _clear_dialogs(t_eos_screen *screen) {

    while (screen->dialog_depth > 0u) {
        (void)eos_screen_dialog_answer(screen, false);
    }
}

static volatile t_eos_shared *_map_cpu_shared(void) {

    long page = sysconf(_SC_PAGESIZE);
    size_t length;
    void *mapped;

    if (page <= 0) {
        return NULL;
    }

    length = (sizeof(t_eos_shared) + (size_t)page - 1u) & ~((size_t)page - 1u);

    mapped = mmap((void *)(uintptr_t)EOS_SHARED_CPU_BASE, length,
                  PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (mapped == MAP_FAILED) {
        return NULL;
    }

    memset(mapped, 0, length);

    return (volatile t_eos_shared *)mapped;
}

static void _reset_panel_state(void) {

    eos_screen_init(&g_screen);
    eos_ui_init(&g_ui);
    eos_patch_defaults(&g_pattern);

    g_ui.layer = EOS_LAYER_PERFORM;
    g_ui.part = 0;
    g_ui.browse_slot = 0;
    g_ui.shift = false;
    g_ui.recording = false;
    g_ui.mute_armed = false;
    g_dirty = 0;
    g_unsaved = 0;
    g_playing = false;
}

/*----- Extern function implementations ------------------------------*/

/* The target services, reduced to what these routes read or write. */

void ft_register_panel_callback(t_panel_event event, void *callback) {

    if (event == BUTTON_EVENT) {
        g_button_callback = (void (*)(uint8_t, bool))callback;
    } else if (event == TRIGGER_EVENT) {
        g_trigger_callback = (void (*)(uint8_t, uint8_t, bool))callback;
    } else if (event == KNOB_EVENT) {
        g_knob_callback = (void (*)(uint8_t, uint8_t))callback;
    } else if (event == ENCODER_EVENT) {
        g_encoder_callback = (void (*)(uint8_t, uint8_t))callback;
    }
}

void ft_set_led(t_led_index led_index, bool state) {

    (void)led_index;
    (void)state;

    g_led_calls++;
}

void ft_print(char *text) {

    (void)text;
}

void ft_printf(const char *format, ...) {

    (void)format;
}

u32 clock_get(void) {

    return 0;
}

void svc_display_put_pixel(u16 pos_x, u16 pos_y, bool state) {

    (void)pos_x;
    (void)pos_y;
    (void)state;

    g_pixel_calls++;
}

t_ipc_status dev_dsp_ipc_transfer(u32 dsp_address, const u32 *buffer,
                                  u16 count,
                                  void (*callback)(void *, t_ipc_status),
                                  void *user_ctx) {

    (void)dsp_address;
    (void)buffer;
    (void)count;
    (void)callback;
    (void)user_ctx;

    return IPC_SUCCESS;
}

const t_eos_storage *eos_storage_fatfs(void) {

    return NULL;
}

t_eos_storage_mount eos_storage_fatfs_status(void) {

    return g_mount_status;
}

void run_app_routes(void) {

    eos_screen_init(&g_screen);
    eos_ui_init(&g_ui);
    eos_patch_defaults(&g_pattern);

    g_ui.layer = EOS_LAYER_PATTERN;
    g_ui.part = 0;
    g_ui.browse_slot = 0;
    g_ui.shift = false;
    g_dirty = 0;
    g_playing = false;

    eos_app_panel_attach();

    check(g_button_callback != NULL,
          "the app registers its button callback", __LINE__);

    if (g_button_callback == NULL) {
        eos_display_init(NULL);
        return;
    }

    check(g_trigger_callback != NULL, "the app registers its pad callback",
          __LINE__);
    check(g_knob_callback != NULL, "the app registers its knob callback",
          __LINE__);
    check(g_encoder_callback != NULL, "the app registers its encoder callback",
          __LINE__);

    /* PLAY and STOP are the transport the main loop publishes to the DSP. */
    g_button_callback(EOS_BTN_PLAY, true);
    check(g_playing, "PLAY starts the transport", __LINE__);
    g_button_callback(EOS_BTN_PLAY, false);
    g_button_callback(EOS_BTN_STOP, true);
    check(!g_playing, "STOP stops the transport", __LINE__);
    g_button_callback(EOS_BTN_STOP, false);

    /* Every button reaches the app callback and leaves a valid screen. */
    {
        uint8_t button;

        for (button = 0; button <= EOS_BTN_IFX_ON; button++) {
            _reset_panel_state();
            g_button_callback(button, true);
            g_button_callback(button, false);
            _clear_dialogs(&g_screen);
            check(g_screen.kind < EOS_SCREEN_COUNT,
                  "every button route leaves a valid screen", __LINE__);
        }
    }

    _reset_panel_state();
    g_button_callback(EOS_BTN_SHIFT, true);
    check(g_ui.shift, "SHIFT is held", __LINE__);
    g_button_callback(EOS_BTN_SHIFT, false);
    check(!g_ui.shift, "SHIFT is released", __LINE__);

    _reset_panel_state();
    g_button_callback(EOS_BTN_PART_NEXT, true);
    check(g_ui.part == 1u, "PART_NEXT advances the part", __LINE__);
    g_button_callback(EOS_BTN_PART_NEXT, false);

    _reset_panel_state();
    g_button_callback(EOS_BTN_SEQUENCER, true);
    check((g_ui.layer == EOS_LAYER_SEQUENCER) &&
              (g_screen.kind == EOS_SCREEN_STEPS),
          "SEQUENCER opens the sequence screen", __LINE__);
    g_button_callback(EOS_BTN_SEQUENCER, false);

    _reset_panel_state();
    g_button_callback(EOS_BTN_KEYBOARD, true);
    check(g_ui.layer == EOS_LAYER_PART,
          "KEYBOARD opens the part layer", __LINE__);
    g_button_callback(EOS_BTN_KEYBOARD, false);

    /* Every pad reaches the pattern browser and the sequencer editor. */
    _reset_panel_state();
    g_ui.layer = EOS_LAYER_PATTERN;
    g_screen.kind = EOS_SCREEN_PATTERN;
    {
        uint8_t pad;

        for (pad = 0; pad < EOS_PAD_COUNT; pad++) {
            g_ui.browse_page = 0;
            g_trigger_callback(pad, 100, true);
            check(g_screen.slot == pad,
                  "a pattern pad selects its slot", __LINE__);
            g_trigger_callback(pad, 100, false);
        }
    }

    _reset_panel_state();
    g_ui.layer = EOS_LAYER_SEQUENCER;
    g_screen.kind = EOS_SCREEN_STEPS;
    {
        uint8_t pad;

        for (pad = 0; pad < EOS_PAD_COUNT; pad++) {
            g_trigger_callback(pad, 100, true);
            check(g_screen.step < EOS_MAX_STEPS,
                  "a sequence pad selects a step", __LINE__);
            g_trigger_callback(pad, 100, false);
        }
    }

    /* KEYBOARD pads publish live notes through the shared ring. */
    {
        volatile t_eos_shared *shared = _map_cpu_shared();

#if !defined(__SANITIZE_ADDRESS__)
        check(shared != NULL, "the CPU shared block maps for the live ring",
              __LINE__);
#endif

        if (shared != NULL) {
            _reset_panel_state();
            eos_live_init(&shared->live);
            g_ui.layer = EOS_LAYER_PART;
            g_screen.kind = EOS_SCREEN_PARAM;
            g_trigger_callback(0, 100, true);
            check(eos_live_pending(&shared->live) == 1u,
                  "a KEYBOARD pad publishes a note on", __LINE__);
            g_trigger_callback(0, 100, false);
            check(eos_live_pending(&shared->live) == 2u,
                  "a KEYBOARD pad publishes a note off", __LINE__);
        }
    }

    /* Every knob and encoder reaches its route on a sound page. */
    _reset_panel_state();
    g_ui.layer = EOS_LAYER_PART;
    g_screen.kind = EOS_SCREEN_PARAM;
    {
        uint8_t knob;

        for (knob = 0; knob < EOS_KNOB_COUNT; knob++) {
            g_knob_callback(knob, 255);
            check(g_screen.kind < EOS_SCREEN_COUNT,
                  "every knob route leaves a valid screen", __LINE__);
        }
    }

    _reset_panel_state();
    g_ui.layer = EOS_LAYER_PART;
    g_screen.kind = EOS_SCREEN_PARAM;
    {
        uint8_t encoder;

        for (encoder = 0; encoder <= 4u; encoder++) {
            g_encoder_callback(encoder, 255);
            check(g_screen.kind < EOS_SCREEN_COUNT,
                  "every encoder route leaves a valid screen", __LINE__);
        }
    }

    /* WRITE on a non-FAT card: the save route shows the mount reason. */
    eos_screen_init(&g_screen);
    g_mount_status = EOS_STORAGE_MOUNT_NOT_FAT;
    g_button_callback(EOS_BTN_WRITE, true);
    CHECK_DIALOG(g_screen, "CARD NOT FAT", "FORMAT ON A PC");

    /* ENTER with no card: the load route shows the mount reason. */
    eos_screen_init(&g_screen);
    g_ui.layer = EOS_LAYER_PATTERN;
    g_unsaved = 0;
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    g_button_callback(EOS_BTN_ENTER, true);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");

    /* SHIFT + WRITE imports a sample through the same mount gate. */
    eos_screen_init(&g_screen);
    g_ui.shift = true;
    g_mount_status = EOS_STORAGE_MOUNT_FAILED;
    g_button_callback(EOS_BTN_WRITE, true);
    CHECK_DIALOG(g_screen, "CARD ERROR", "CHECK THE CARD");

    /* The direct sample import reaches the same route. */
    eos_screen_init(&g_screen);
    g_ui.shift = false;
    g_mount_status = EOS_STORAGE_MOUNT_FAILED;
    eos_app_sample_import();
    CHECK_DIALOG(g_screen, "CARD ERROR", "CHECK THE CARD");

    /* Paint at 30 Hz, skip unchanged LEDs, and use wall time. */
    eos_screen_init(&g_screen);
    eos_ui_init(&g_ui);
    g_ui.layer = EOS_LAYER_PATTERN;
    g_led_calls = 0;
    g_pixel_calls = 0;

    eos_app_panel_paint(0u);
    check(g_led_calls > 0, "the first paint sends the LED state", __LINE__);
    check(g_pixel_calls > 0, "the first paint sends the screen", __LINE__);

    g_led_calls = 0;
    g_pixel_calls = 0;
    eos_app_panel_paint(20u);
    check(g_led_calls == 0, "a paint inside the period is skipped", __LINE__);
    check(g_pixel_calls == 0, "a skipped paint sends no pixels", __LINE__);

    g_led_calls = 0;
    g_pixel_calls = 0;
    eos_app_panel_paint(66u);
    check(g_led_calls > 0, "the next 30 Hz frame repaints the LEDs",
          __LINE__);
    check(g_pixel_calls == 0, "unchanged pixels are not resent", __LINE__);

    eos_screen_toast(&g_screen, "WAIT");
    g_ui.layer = EOS_LAYER_SEQUENCER;
    g_led_calls = 0;
    g_pixel_calls = 0;
    eos_app_panel_paint(132u);
    check(g_led_calls > 0, "a changed layer updates the LEDs", __LINE__);
    check(g_pixel_calls > 0, "a changed layer updates the screen", __LINE__);
    check(g_screen.toast_ms == 1467u,
          "a toast loses the real 33 ms, not 16", __LINE__);

    /* The half-millisecond clock wraps at 2^32; subtraction still works. */
    eos_app_panel_paint(0xffffffe0u);
    eos_screen_toast(&g_screen, "WRAP");
    eos_app_panel_paint(0x00000060u);
    check(g_screen.toast_ms == 1436u,
          "a wrapped clock advances the toast by 64 ms", __LINE__);

    /* A dirty pattern asks before a load; EXIT keeps it. */
    eos_screen_init(&g_screen);
    eos_ui_init(&g_ui);
    g_ui.layer = EOS_LAYER_PATTERN;
    g_unsaved = 1;
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    g_button_callback(EOS_BTN_ENTER, true);
    CHECK_DIALOG(g_screen, "LOAD PATTERN", "ENTER YES EXIT NO");
    g_button_callback(EOS_BTN_ENTER, false);
    g_button_callback(EOS_BTN_EXIT, true);
    check(g_unsaved == 1, "EXIT keeps the dirty pattern", __LINE__);
    check(!g_screen.dialog_open, "EXIT closes the load dialog", __LINE__);
    g_button_callback(EOS_BTN_EXIT, false);


    /* A pattern edit marks the state unsaved; a layer switch does not. */
    eos_screen_init(&g_screen);
    g_ui.layer = EOS_LAYER_PERFORM;
    g_unsaved = 0;
    g_dirty = 0;
    g_button_callback(EOS_BTN_MFX_SEND, true);
    check(g_unsaved == 1, "a pattern edit marks the pattern unsaved", __LINE__);
    check(g_dirty == 1, "a pattern edit still asks for a publish", __LINE__);

    g_unsaved = 0;
    g_dirty = 0;
    g_button_callback(EOS_BTN_SEQUENCER, true);
    check(g_unsaved == 0, "a layer switch does not mark the pattern unsaved",
          __LINE__);

    /* A failed save leaves the unsaved mark in place. */
    g_unsaved = 1;
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    g_button_callback(EOS_BTN_WRITE, true);
    check(g_unsaved == 1, "a failed save keeps the unsaved mark", __LINE__);

    /* A recorded pad writes the live step and marks it unsaved. */
    eos_screen_init(&g_screen);
    eos_patch_defaults(&g_pattern);
    eos_ui_init(&g_ui);
    g_ui.layer = EOS_LAYER_SEQUENCER;
    g_ui.recording = true;
    g_playing = true;
    g_unsaved = 0;
    eos_publish_init(&g_publish, &g_shared);
    g_shared.playhead.playing = true;
    g_shared.playhead.step = 0;
    g_shared.playhead.frames_to_next = 0;
    g_shared.playhead.frames_per_step = 0;
    g_screen.kind = EOS_SCREEN_STEPS;
    g_trigger_callback(0, 100, true);
    check(g_pattern.pattern[0].steps[0].note == eos_ui_note_of(0),
          "a recorded pad writes the step", __LINE__);
    check(g_pattern.pattern[0].steps[0].vel == 100,
          "the recorded pad keeps its velocity", __LINE__);
    check(g_screen.step == 0, "the recorded step becomes the focus", __LINE__);
    check(g_unsaved == 1,
          "a recorded step marks the pattern unsaved", __LINE__);
    g_trigger_callback(0, 100, false);
    check(g_unsaved == 1, "releasing the pad keeps the edit", __LINE__);


    /* ENTER on the sampler page opens the selected part's sample detail. */
    eos_screen_init(&g_screen);
    eos_ui_init(&g_ui);
    eos_patch_defaults(&g_pattern);
    g_ui.layer = EOS_LAYER_PART;
    g_ui.part = 0;
    g_ui.part_page = EOS_PAGE_SAMPLER;
    eos_patch_set(&g_pattern.part[0], EOS_P_SAMPLE_SLOT, 5);
    g_button_callback(EOS_BTN_ENTER, true);
    check(g_screen.kind == EOS_SCREEN_SAMPLE,
          "ENTER opens the sample detail", __LINE__);
    check(g_screen.slot == 5u,
          "the detail shows the part's sample slot", __LINE__);
    g_button_callback(EOS_BTN_ENTER, false);

    /* SHIFT + KEYBOARD opens the sample list; bars page, pads select. */
    check(g_trigger_callback != NULL,
          "the app registered a trigger callback", __LINE__);
    eos_screen_init(&g_screen);
    eos_ui_init(&g_ui);
    g_ui.shift = true;
    g_ui.layer = EOS_LAYER_PERFORM;
    g_ui.sample_slot = 5;
    g_button_callback(EOS_BTN_KEYBOARD, true);
    check(g_screen.kind == EOS_SCREEN_SAMPLES,
          "SHIFT + KEYBOARD opens the sample list", __LINE__);
    check(g_ui.layer == EOS_LAYER_PART,
          "the sample list sits on the part layer", __LINE__);
    g_ui.shift = false;

    g_button_callback(EOS_BTN_BAR_2, true);
    check(g_screen.slot == 37u, "bar 3 selects sample page 3", __LINE__);

    if (g_trigger_callback != NULL) {
        g_trigger_callback(0, 100, true);
    }
    check(g_screen.slot == 32u, "pad 1 selects the page's first slot",
          __LINE__);

    /* WRITE in the list imports the selected slot through the mount gate. */
    g_mount_status = EOS_STORAGE_MOUNT_FAILED;
    g_button_callback(EOS_BTN_WRITE, true);
    CHECK_DIALOG(g_screen, "CARD ERROR", "CHECK THE CARD");

    /* SHIFT + ENTER assigns the slot to the part without leaving the list. */
    g_ui.shift = true;
    g_button_callback(EOS_BTN_ENTER, true);
    check(g_screen.kind == EOS_SCREEN_SAMPLES,
          "SHIFT + ENTER keeps the sample list open", __LINE__);
    check(eos_patch_get(&g_pattern.part[0], EOS_P_SAMPLE_SLOT) == 32u,
          "SHIFT + ENTER assigns the selected sample slot", __LINE__);
    check(eos_patch_get(&g_pattern.part[0], EOS_P_OSC1_TYPE) ==
              EOS_OSC_SAMPLE,
          "SHIFT + ENTER selects the sample oscillator", __LINE__);
    g_button_callback(EOS_BTN_ENTER, false);
    g_ui.shift = false;

    g_button_callback(EOS_BTN_ENTER, true);
    check(g_screen.kind == EOS_SCREEN_SAMPLE,
          "ENTER in the sample list opens the detail", __LINE__);
    check(g_screen.slot == 32u, "the detail keeps the selected slot",
          __LINE__);
    g_button_callback(EOS_BTN_ENTER, false);
    g_ui.shift = false;

    /* A preview does not edit the current part's trim. */
    check(g_knob_callback != NULL, "the app registers its knob callback",
          __LINE__);
    if (g_knob_callback != NULL) {
        uint16_t start = eos_patch_get(&g_pattern.part[0],
                                       EOS_P_SAMPLE_START);

        g_knob_callback(0, 255);
        check(eos_patch_get(&g_pattern.part[0], EOS_P_SAMPLE_START) == start,
              "a preview knob does not edit the part", __LINE__);
        check(strcmp(g_screen.toast_text, "ASSIGN TO EDIT") == 0,
              "a preview asks for assignment", __LINE__);
    }

    /* SHIFT + ENTER in the detail assigns the selected slot. */
    g_ui.shift = true;
    g_button_callback(EOS_BTN_ENTER, true);
    check(eos_patch_get(&g_pattern.part[0], EOS_P_SAMPLE_SLOT) == 32u,
          "SHIFT + ENTER in the detail assigns the slot", __LINE__);
    check(eos_patch_get(&g_pattern.part[0], EOS_P_OSC1_TYPE) ==
              EOS_OSC_SAMPLE,
          "SHIFT + ENTER in the detail selects the sample oscillator",
          __LINE__);
    g_button_callback(EOS_BTN_ENTER, false);
    g_ui.shift = false;

    if (g_knob_callback != NULL) {
        g_knob_callback(0, 255);
        check(eos_patch_get(&g_pattern.part[0], EOS_P_SAMPLE_START) ==
                  EOS_PARAM_MAX,
              "an assigned detail knob edits the part", __LINE__);
    }

    /* Pattern lifecycle: the browser owns the lifecycle keys. */
    _reset_panel_state();
    g_ui.layer = EOS_LAYER_PATTERN;
    g_screen.kind = EOS_SCREEN_PATTERN;
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;

    /* A temporary save and its reload need no card. */
    g_pattern.bpm = 133;
    g_ui.shift = true;
    g_button_callback(EOS_BTN_ENTER, true);
    check(strcmp(g_screen.toast_text, "TEMP SAVED") == 0,
          "SHIFT + ENTER takes a temporary save", __LINE__);

    g_pattern.bpm = 99;
    g_button_callback(EOS_BTN_EXIT, true);
    check(g_pattern.bpm == 133, "SHIFT + EXIT puts the snapshot back",
          __LINE__);
    check(strcmp(g_screen.toast_text, "RELOADED") == 0,
          "the reload says so", __LINE__);
    check(g_unsaved != 0, "the reloaded pattern is unsaved", __LINE__);

    /* Copy the live pattern, then paste it into the selected slot. */
    g_ui.shift = false;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    check(strcmp(g_screen.toast_text, "COPIED") == 0,
          "MFX_HOLD copies the pattern", __LINE__);
    g_ui.shift = true;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");

    /* SHIFT + PART_ERASE renames the live pattern from the pads. */
    g_button_callback(EOS_BTN_PART_ERASE, true);
    check(g_ui.pattern_name_edit, "SHIFT + PART_ERASE starts a rename",
          __LINE__);
    g_ui.shift = false;

    if (g_trigger_callback != NULL) {
        g_trigger_callback(1, 100, true);
        g_trigger_callback(2, 100, true);
        g_trigger_callback(1, 100, false);
    }

    check(strcmp(g_pattern.name, "AB") == 0,
          "the pads type the new name", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    check(!g_ui.pattern_name_edit, "ENTER closes the rename", __LINE__);
    check(strcmp(g_pattern.name, "AB") == 0, "the rename stays", __LINE__);

    /* SHIFT + STOP starts a new pattern, after a confirm. */
    g_ui.shift = true;
    g_button_callback(EOS_BTN_STOP, true);
    check(g_screen.dialog_open, "SHIFT + STOP asks first", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    check(strcmp(g_pattern.name, "New Pattern") == 0,
          "the confirm makes a default pattern", __LINE__);
    check(g_unsaved != 0, "the new pattern is unsaved", __LINE__);
    g_ui.shift = false;

    /* PART_ERASE clears the slot, after a confirm. */
    g_button_callback(EOS_BTN_PART_ERASE, true);
    check(g_screen.dialog_open, "PART_ERASE asks before clearing", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");

    /* SHIFT + WRITE saves a copy through the same mount gate. */
    g_ui.shift = true;
    g_button_callback(EOS_BTN_WRITE, true);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");
    g_ui.shift = false;

    /* Do not leave the display sink pointing at the test callback. */
    eos_display_init(NULL);
}

/*----- End of file --------------------------------------------------*/
