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
#include "eos_app_midi.h"
#include "eos_gfx.h"
#include "eos_live.h"
#include "eos_param.h"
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
static t_midi_event_callback g_midi_callback;
static t_midi_event_callback g_program_callback;
static t_midi_event_callback g_clock_callback;
static t_midi_event_callback g_start_callback;
static t_midi_event_callback g_continue_callback;
static t_midi_event_callback g_stop_callback;
static u32 g_clock_raw;
static uint8_t g_midi_sent[256];
static uint32_t g_midi_sent_count;
static t_eos_storage_mount g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
static uint32_t g_led_calls;
static uint32_t g_pixel_calls;
static uint8_t g_display[EOS_GFX_HEIGHT][EOS_GFX_WIDTH];

/* A real in-memory card: the lifecycle routes write here, and the test reads
 * the file back through eos_storage_load_pattern(). */
#define APP_RAM_FILES 8u
#define APP_RAM_SIZE (96u * 1024u)

typedef struct {
    char name[24];
    uint32_t length;
    uint32_t pos;
    bool used;
    uint8_t data[APP_RAM_SIZE];
} t_app_ram_file;

struct t_eos_file {
    t_app_ram_file *file;
};

static t_app_ram_file g_ram_files[APP_RAM_FILES];
static bool g_ram_present;
static bool g_ram_write_fail;
static t_eos_pattern g_stored;

/*----- Static function implementations ------------------------------*/

static const char *_ram_name(const char *path) {

    const char *slash = strrchr(path, '/');

    return (slash != NULL) ? (slash + 1) : path;
}

static t_app_ram_file *_ram_lookup(const char *path) {

    const char *name = _ram_name(path);
    uint8_t index;

    for (index = 0; index < APP_RAM_FILES; index++) {
        if (g_ram_files[index].used &&
            (strcmp(g_ram_files[index].name, name) == 0)) {
            return &g_ram_files[index];
        }
    }

    return NULL;
}

static t_app_ram_file *_ram_new(void) {

    uint8_t index;

    for (index = 0; index < APP_RAM_FILES; index++) {
        if (!g_ram_files[index].used) {
            return &g_ram_files[index];
        }
    }

    return NULL;
}

static t_eos_file *_ram_open(void *ctx, const char *path, bool write) {

    static struct t_eos_file file;
    t_app_ram_file *ram;

    (void)ctx;

    if (write) {

        ram = _ram_lookup(path);

        if (ram == NULL) {
            ram = _ram_new();
        }

        if (ram == NULL) {
            return NULL;
        }

        snprintf(ram->name, sizeof(ram->name), "%s", _ram_name(path));
        ram->length = 0;
        ram->pos = 0;
        ram->used = true;
    } else {

        ram = _ram_lookup(path);

        if (ram == NULL) {
            return NULL;
        }

        ram->pos = 0;
    }

    file.file = ram;

    return &file;
}

static int _ram_read(t_eos_file *file, uint8_t *data, uint32_t length) {

    t_app_ram_file *ram = file->file;

    if ((ram->pos + length) > ram->length) {
        return -1;
    }

    memcpy(data, &ram->data[ram->pos], length);
    ram->pos += length;

    return 0;
}

static int _ram_write(t_eos_file *file, const uint8_t *data,
                      uint32_t length) {

    t_app_ram_file *ram = file->file;

    if (g_ram_write_fail || ((ram->pos + length) > APP_RAM_SIZE)) {
        return -1;
    }

    memcpy(&ram->data[ram->pos], data, length);
    ram->pos += length;

    if (ram->pos > ram->length) {
        ram->length = ram->pos;
    }

    return 0;
}

static int _ram_close(t_eos_file *file) {

    (void)file;

    return 0;
}

static bool _ram_exists(void *ctx, const char *path) {

    (void)ctx;

    return _ram_lookup(path) != NULL;
}

static int _ram_remove(void *ctx, const char *path) {

    t_app_ram_file *ram = _ram_lookup(path);

    (void)ctx;

    if (ram != NULL) {
        ram->used = false;
        ram->length = 0;
        ram->pos = 0;
    }

    return 0;
}

static int _ram_rename(void *ctx, const char *from, const char *to) {

    t_app_ram_file *ram = _ram_lookup(from);

    (void)ctx;

    /* FatFS refuses to replace: the storage layer moves the old file aside
     * and expects this result. */
    if ((ram == NULL) || (_ram_lookup(to) != NULL)) {
        return -1;
    }

    snprintf(ram->name, sizeof(ram->name), "%s", _ram_name(to));

    return 0;
}

static int _ram_free_space(void *ctx, uint64_t *bytes) {

    (void)ctx;

    *bytes = 8u * 1024u * 1024u;

    return 0;
}

static int _ram_list(void *ctx, void (*visit)(void *user, const char *name),
                     void *user) {

    uint8_t index;

    (void)ctx;

    for (index = 0; index < APP_RAM_FILES; index++) {
        if (g_ram_files[index].used) {
            visit(user, g_ram_files[index].name);
        }
    }

    return 0;
}

static void _ram_clear(void) {

    memset(g_ram_files, 0, sizeof(g_ram_files));
}

/** Flip the stored CRC of a project, leaving its header and payload. */
static bool _damage_project_crc(uint8_t slot) {

    char path[EOS_STORAGE_PATH_LEN];
    t_app_ram_file *ram;

    eos_storage_project_path(path, sizeof(path), slot);
    ram = _ram_lookup(path);

    if ((ram == NULL) || (ram->length < 4u)) {
        return false;
    }

    ram->data[ram->length - 1u] ^= 0xffu;

    return true;
}

/** Replace a project file with a few bytes that cannot load. */
static bool _corrupt_project(uint8_t slot) {

    static const uint8_t junk[4] = {'B', 'A', 'D', '!'};
    char path[EOS_STORAGE_PATH_LEN];
    t_eos_file *file;
    bool written;

    eos_storage_project_path(path, sizeof(path), slot);
    file = _ram_open(NULL, path, true);

    if (file == NULL) {
        return false;
    }

    written = _ram_write(file, junk, sizeof(junk)) == 0;
    (void)_ram_close(file);

    return written;
}

static const t_eos_storage g_ram_storage = {
    "test-ram",
    _ram_open,
    _ram_read,
    _ram_write,
    _ram_close,
    _ram_exists,
    _ram_remove,
    _ram_rename,
    _ram_free_space,
    _ram_list,
    NULL,
    NULL
};

static bool _stored(t_eos_pattern *out, uint8_t slot) {

    const t_eos_storage *storage = eos_storage_fatfs();

    return (storage != NULL) &&
           (eos_storage_load_pattern(storage, 0, slot, out) == 0);
}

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

void ft_register_midi_callback(event_type event,
                               t_midi_event_callback callback) {

    if (event == EVT_CHAN_CONTROL_CHANGE) {
        g_midi_callback = callback;
    } else if (event == EVT_CHAN_PROGRAM_CHANGE) {
        g_program_callback = callback;
    } else if (event == EVT_SYS_REALTIME_TIMING_CLOCK) {
        g_clock_callback = callback;
    } else if (event == EVT_SYS_REALTIME_SEQ_START) {
        g_start_callback = callback;
    } else if (event == EVT_SYS_REALTIME_SEQ_CONTINUE) {
        g_continue_callback = callback;
    } else if (event == EVT_SYS_REALTIME_SEQ_STOP) {
        g_stop_callback = callback;
    }
}

void ft_send_midi_byte(char byte) {

    if (g_midi_sent_count < sizeof(g_midi_sent)) {
        g_midi_sent[g_midi_sent_count] = (uint8_t)byte;
    }

    g_midi_sent_count++;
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

    return g_clock_raw;
}

void svc_display_put_pixel(u16 pos_x, u16 pos_y, bool state) {

    if ((pos_x < EOS_GFX_WIDTH) && (pos_y < EOS_GFX_HEIGHT)) {
        g_display[pos_y][pos_x] = state ? 1u : 0u;
    }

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

    return g_ram_present ? &g_ram_storage : NULL;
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
    eos_app_midi_attach();

    check(g_button_callback != NULL,
          "the app registers its button callback", __LINE__);
    check(g_midi_callback != NULL,
          "the app registers its MIDI CC callback", __LINE__);
    check(g_program_callback != NULL,
          "the app registers its MIDI program callback", __LINE__);
    check((g_clock_callback != NULL) && (g_start_callback != NULL) &&
              (g_continue_callback != NULL) && (g_stop_callback != NULL),
          "the app registers its MIDI clock callbacks", __LINE__);

    /* External clock owns the live tempo and transport, but not the dirty
     * mark: following a clock is not a pattern edit. */
    if ((g_clock_callback != NULL) && (g_start_callback != NULL) &&
        (g_continue_callback != NULL) && (g_stop_callback != NULL)) {
        uint32_t now = 0u;
        uint8_t i;

        eos_app_midi_set_clock_source(EOS_MIDI_CLOCK_SOURCE_EXTERNAL);
        check(eos_app_midi_clock_source() == EOS_MIDI_CLOCK_SOURCE_EXTERNAL,
              "the clock source changes", __LINE__);

        g_clock_raw = 0u;
        g_pattern.bpm = 100u;
        g_playing = false;
        g_dirty = 0u;
        g_unsaved = 0u;

        g_start_callback(0, 0, 0);
        check(g_playing, "external start runs the transport", __LINE__);

        g_clock_callback(0, 0, 0);
        for (i = 0u; i < 24u; i++) {
            now += (i < 16u) ? 42u : 41u;
            g_clock_raw = now * 2u;
            g_clock_callback(0, 0, 0);
        }

        check(g_pattern.bpm == 120u,
              "external clock sets the live tempo", __LINE__);
        check((g_dirty == 0u) && (g_unsaved == 0u),
              "external clock does not dirty the pattern", __LINE__);

        g_stop_callback(0, 0, 0);
        check(!g_playing, "external stop stops the transport", __LINE__);

        g_continue_callback(0, 0, 0);
        check(g_playing, "external continue runs the transport", __LINE__);
        g_stop_callback(0, 0, 0);

        eos_app_midi_set_clock_source(EOS_MIDI_CLOCK_SOURCE_INTERNAL);
        g_playing = false;
        g_pattern.bpm = 120u;
        g_start_callback(0, 0, 0);
        check(!g_playing, "internal source ignores external start", __LINE__);
        g_clock_callback(0, 0, 0);
        check(g_pattern.bpm == 120u,
              "internal source ignores external tempo", __LINE__);
    }

    /* The internal clock sends start, 24 ticks and stop at 120 BPM. */
    {
        uint32_t now = 0u;
        uint32_t ticks = 0u;
        uint16_t i;

        eos_app_midi_attach();
        g_pattern.bpm = 120u;
        g_playing = true;
        eos_app_midi_set_clock_send(true);
        g_midi_sent_count = 0u;

        eos_app_midi_tick(now);
        check((g_midi_sent_count == 1u) && (g_midi_sent[0] == 0xfau),
              "clock send starts the transport", __LINE__);

        g_midi_sent_count = 0u;
        for (i = 0u; i < 500u; i++) {
            now += 2u;
            eos_app_midi_tick(now);
        }

        for (i = 0u; i < g_midi_sent_count; i++) {
            if (g_midi_sent[i] == 0xf8u) {
                ticks++;
            }
        }

        check(ticks == 24u, "clock send emits 24 ticks in half a second",
              __LINE__);
        check(g_midi_sent_count == 24u, "clock send emits no other bytes",
              __LINE__);

        g_midi_sent_count = 0u;
        g_playing = false;
        eos_app_midi_tick(now + 2u);
        check((g_midi_sent_count == 1u) && (g_midi_sent[0] == 0xfcu),
              "clock send stops the transport", __LINE__);

        eos_app_midi_set_clock_send(false);
        eos_app_midi_set_clock_source(EOS_MIDI_CLOCK_SOURCE_INTERNAL);

        /* An external source must not echo the incoming clock. */
        eos_app_midi_set_clock_source(EOS_MIDI_CLOCK_SOURCE_EXTERNAL);
        eos_app_midi_set_clock_send(true);
        g_playing = true;
        g_midi_sent_count = 0u;
        eos_app_midi_tick(now + 4u);
        check(g_midi_sent_count == 0u,
              "external clock does not send clock bytes", __LINE__);

        eos_app_midi_set_clock_source(EOS_MIDI_CLOCK_SOURCE_INTERNAL);
        eos_app_midi_set_clock_send(false);
        g_playing = false;
    }

    if (g_button_callback == NULL) {
        eos_display_init(NULL);
        return;
    }

    /* The SYSTEM MIDI page toggles the clock source and clock send. */
    _reset_panel_state();
    eos_app_midi_attach();
    g_screen.kind = EOS_SCREEN_SYSTEM;
    g_screen.system_page = 1u;

    g_button_callback(EOS_BTN_ENTER, true);
    check(eos_app_midi_clock_source() == EOS_MIDI_CLOCK_SOURCE_EXTERNAL,
          "the MIDI page selects external clock", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    check(eos_app_midi_clock_source() == EOS_MIDI_CLOCK_SOURCE_INTERNAL,
          "the MIDI page selects internal clock", __LINE__);

    g_button_callback(EOS_BTN_WRITE, true);
    check(eos_app_midi_clock_send(), "the MIDI page turns clock send on",
          __LINE__);
    g_button_callback(EOS_BTN_WRITE, true);
    check(!eos_app_midi_clock_send(), "the MIDI page turns clock send off",
          __LINE__);

    _reset_panel_state();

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

    /* A CC on the selected part's channel edits, marks and publishes it. */
    if (g_midi_callback != NULL) {
        uint16_t cutoff = eos_param_by_cc(74u);
        const t_eos_param_info *info = eos_param_info(cutoff);
        uint32_t seq;

        _reset_panel_state();
        memset(&g_shared, 0, sizeof(g_shared));
        eos_publish_init(&g_publish, &g_shared);
        g_ui.part = 2u;
        g_pattern.part[2].midi_ch = 2u;
        eos_app_midi_attach();

        check((cutoff != EOS_PARAM_NONE) && (info != NULL),
              "MIDI CC 74 has a registry record", __LINE__);

        if ((cutoff != EOS_PARAM_NONE) && (info != NULL)) {

            g_midi_callback(2, 74, 127);

            check(eos_patch_get(&g_pattern.part[2], cutoff) == info->max,
                  "a CC edits the selected part", __LINE__);
            check(g_dirty != 0, "a CC marks the pattern dirty", __LINE__);
            check(g_unsaved != 0, "a CC marks the pattern unsaved", __LINE__);
            check(g_shared.params.part[2][cutoff] == info->max,
                  "a CC publishes the new parameter", __LINE__);
            check(g_shared.params.seq != 0u,
                  "the published parameter block advances", __LINE__);

            g_dirty = 0;
            g_unsaved = 0;
            seq = g_shared.params.seq;
            g_midi_callback(3, 74, 0);

            check(eos_patch_get(&g_pattern.part[2], cutoff) == info->max,
                  "a channel mismatch leaves the part alone", __LINE__);
            check((g_dirty == 0) && (g_unsaved == 0),
                  "a channel mismatch marks nothing", __LINE__);
            check(g_shared.params.seq == seq,
                  "a channel mismatch publishes nothing", __LINE__);

            g_midi_callback(2, 99, (char)eos_param_nrpn_msb(cutoff));
            g_midi_callback(2, 98, (char)eos_param_nrpn_lsb(cutoff));
            g_midi_callback(2, 6, 0);

            check(eos_patch_get(&g_pattern.part[2], cutoff) == info->min,
                  "an NRPN edits the selected part", __LINE__);
            check(g_dirty != 0, "an NRPN marks the pattern dirty", __LINE__);
            check(g_shared.params.part[2][cutoff] == info->min,
                  "an NRPN publishes the new parameter", __LINE__);
        }
    }

    /* A bank-select CC then a program change loads the mapped pattern. */
    if ((g_midi_callback != NULL) && (g_program_callback != NULL)) {
        static t_eos_pattern program_pattern;

        _reset_panel_state();
        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;
        eos_patch_defaults(&program_pattern);
        program_pattern.bpm = 111u;

        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 1u,
                                       &program_pattern) == 0,
              "the program-change pattern saves", __LINE__);

        g_ui.part = 0u;
        g_pattern.part[0].midi_ch = 0u;
        eos_app_midi_attach();

        g_midi_callback(0, 0, 0);
        g_pattern.bpm = 120u;
        g_dirty = 0;
        g_unsaved = 1;
        g_program_callback(0, 2, 0);

        check(g_pattern.bpm == 111u,
              "a program change loads the mapped slot", __LINE__);
        check((g_dirty != 0) && (g_unsaved == 0),
              "a program change marks the loaded pattern", __LINE__);

        g_pattern.bpm = 120u;
        g_program_callback(1, 2, 0);
        check(g_pattern.bpm == 120u,
              "a program change on another channel is ignored", __LINE__);

        g_program_callback(0, 0, 0);
        check(g_pattern.bpm == 120u,
              "program zero is ignored", __LINE__);

        g_midi_callback(0, 0, 15);
        g_program_callback(0, 16, 0);
        check(g_pattern.bpm == 120u,
              "an out-of-range pattern slot is ignored", __LINE__);

        _ram_clear();
        g_ram_present = false;
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    }

    /* WRITE on a non-FAT card: the save route shows the mount reason. */
    eos_screen_init(&g_screen);
    g_mount_status = EOS_STORAGE_MOUNT_NOT_FAT;
    g_button_callback(EOS_BTN_WRITE, true);
    CHECK_DIALOG(g_screen, "CARD NOT FAT", "FORMAT ON A PC");

    /* ENTER with no card: the load route shows the mount reason. */
    eos_screen_init(&g_screen);
    g_screen.kind = EOS_SCREEN_PATTERN;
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
    g_screen.kind = EOS_SCREEN_PATTERN;
    g_ui.layer = EOS_LAYER_PATTERN;
    g_unsaved = 1;
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    g_button_callback(EOS_BTN_ENTER, true);
    check(g_screen.dialog_open, "the dirty pattern asks before a load",
          __LINE__);
    check(strcmp(g_screen.dialog_title[g_screen.dialog_depth - 1u],
                 "LOAD PATTERN") == 0, "the load dialog names the load",
          __LINE__);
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
    g_button_callback(EOS_BTN_ENTER, false);
    check(!g_ui.pattern_name_edit, "ENTER closes the rename", __LINE__);
    check(strcmp(g_pattern.name, "AB") == 0, "the rename stays", __LINE__);

    /* SHIFT + STOP starts a new pattern, after a confirm. */
    g_ui.shift = true;
    g_button_callback(EOS_BTN_STOP, true);
    check(g_screen.dialog_open, "SHIFT + STOP asks first", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);
    check(strcmp(g_pattern.name, "New Pattern") == 0,
          "the confirm makes a default pattern", __LINE__);
    check(g_unsaved != 0, "the new pattern is unsaved", __LINE__);
    g_ui.shift = false;

    /* PART_ERASE clears the slot, after a confirm. */
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    g_button_callback(EOS_BTN_PART_ERASE, true);
    check(g_screen.dialog_open, "PART_ERASE asks before clearing", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");

    /* SHIFT + WRITE saves a copy through the same mount gate. */
    g_ui.shift = true;
    g_button_callback(EOS_BTN_WRITE, true);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");
    g_ui.shift = false;

    /* The same routes on a real in-memory backend, checked by reading the
     * file back, not by the toast. */
    _reset_panel_state();
    g_ui.layer = EOS_LAYER_PATTERN;
    g_screen.kind = EOS_SCREEN_PATTERN;
    g_ram_present = true;
    g_mount_status = EOS_STORAGE_MOUNT_OK;
    g_ui.browse_page = 0;
    g_ui.browse_slot = 5;

    /* Save as writes a file with the live tempo and name. */
    g_pattern.bpm = 111;
    snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "SAVEAS");
    g_ui.shift = true;
    g_button_callback(EOS_BTN_WRITE, true);
    check(strcmp(g_screen.toast_text, "SAVED") == 0, "save as writes a file",
          __LINE__);
    check(g_unsaved == 0, "a good save clears the dirty mark", __LINE__);
    check(_stored(&g_stored, 5), "slot 5 holds a pattern file", __LINE__);
    check(g_stored.bpm == 111, "the file keeps the live tempo", __LINE__);
    check(strcmp(g_stored.name, "SAVEAS") == 0,
          "the file keeps the live name", __LINE__);

    /* An occupied slot asks; EXIT keeps the file that is there. */
    g_pattern.bpm = 122;
    g_button_callback(EOS_BTN_WRITE, true);
    check(g_screen.dialog_open, "an occupied slot asks first", __LINE__);
    g_button_callback(EOS_BTN_EXIT, true);
    g_button_callback(EOS_BTN_EXIT, false);
    check(_stored(&g_stored, 5) && (g_stored.bpm == 111),
          "EXIT keeps the old file", __LINE__);

    /* ENTER replaces it. */
    g_button_callback(EOS_BTN_WRITE, true);
    check(g_screen.dialog_open, "the next save asks too", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);
    check(_stored(&g_stored, 5) && (g_stored.bpm == 122),
          "ENTER replaces the file", __LINE__);

    /* Clear erases the file, after the confirm. */
    g_ui.shift = false;
    g_button_callback(EOS_BTN_PART_ERASE, true);
    check(g_screen.dialog_open, "clear asks first", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);
    check(strcmp(g_screen.toast_text, "SLOT CLEARED") == 0,
          "clear says the slot is empty", __LINE__);
    check(!eos_storage_has_pattern(eos_storage_fatfs(), 0, 5),
          "the cleared slot has no file", __LINE__);

    /* Copy, then paste into an empty slot. */
    g_pattern.bpm = 133;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    g_ui.browse_slot = 6;
    g_ui.shift = true;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    check(strcmp(g_screen.toast_text, "PASTED") == 0, "paste writes a file",
          __LINE__);
    check(_stored(&g_stored, 6) && (g_stored.bpm == 133),
          "the pasted tempo is stored", __LINE__);

    /* Paste over an occupied slot asks, then replaces the file. */
    g_pattern.bpm = 144;
    g_ui.browse_slot = 5;
    g_button_callback(EOS_BTN_WRITE, true);
    check(strcmp(g_screen.toast_text, "SAVED") == 0,
          "slot 5 takes the 144 pattern", __LINE__);
    g_ui.shift = false;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    g_button_callback(EOS_BTN_MFX_HOLD, false);
    g_ui.shift = true;
    g_ui.browse_slot = 6;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    check(g_screen.dialog_open, "paste over a file asks first", __LINE__);
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);
    check(_stored(&g_stored, 6) && (g_stored.bpm == 144),
          "the paste replaces the file", __LINE__);

    /* A temporary save and a copy use separate buffers: neither one loses
     * the other, and the pair stays inside the CPU RAM budget. */
    check((2u * sizeof(t_eos_pattern)) <= EOS_APP_HISTORY_BUDGET,
          "the snapshot and clipboard fit the RAM budget", __LINE__);

    g_ui.shift = false;
    g_pattern.bpm = 150;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    g_button_callback(EOS_BTN_MFX_HOLD, false);

    g_pattern.bpm = 100;
    g_ui.shift = true;
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);

    g_ui.browse_slot = 7;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    g_button_callback(EOS_BTN_MFX_HOLD, false);
    check(_stored(&g_stored, 7) && (g_stored.bpm == 150),
          "a temporary save leaves the clipboard alone", __LINE__);

    g_ui.shift = false;
    g_pattern.bpm = 90;
    g_button_callback(EOS_BTN_MFX_HOLD, true);
    g_button_callback(EOS_BTN_MFX_HOLD, false);

    g_ui.shift = true;
    g_button_callback(EOS_BTN_EXIT, true);
    g_button_callback(EOS_BTN_EXIT, false);
    check(g_pattern.bpm == 100, "a copy leaves the snapshot alone", __LINE__);
    g_ui.shift = false;

    /* Chain editing edits the song, not the pattern. */
    eos_song_init(&g_chain_song);
    g_chain_song.length = 2;
    g_chain_song.entry[0].pattern = 10;
    g_chain_song.entry[0].bars = 1;
    g_chain_song.entry[1].pattern = 11;
    g_chain_song.entry[1].bars = 1;

    g_ui.shift = false;
    g_button_callback(EOS_BTN_GATE_ARP, true);
    g_button_callback(EOS_BTN_GATE_ARP, false);
    check(eos_app_chain_tick(0) == -1, "the chain waits for a bar", __LINE__);
    check(eos_app_chain_tick(16) == 11, "GATE_ARP runs the song chain",
          __LINE__);

    g_button_callback(EOS_BTN_GATE_ARP, true);
    g_button_callback(EOS_BTN_GATE_ARP, false);
    check(eos_app_chain_tick(32) == -1, "a second press stops it", __LINE__);

    g_ui.shift = true;
    g_button_callback(EOS_BTN_GATE_ARP, true);
    check(g_chain_song.length == 0, "SHIFT + GATE_ARP clears the chain",
          __LINE__);
    g_button_callback(EOS_BTN_GATE_ARP, false);
    g_ui.shift = false;

    /* The LIBRARY song list saves, loads and erases through the callbacks. */
    _ram_clear();
    g_ram_present = true;
    g_mount_status = EOS_STORAGE_MOUNT_OK;
    _reset_panel_state();
    g_ui.layer = EOS_LAYER_PATTERN;
    g_screen.kind = EOS_SCREEN_PATTERN;

    g_ui.shift = true;
    g_button_callback(EOS_BTN_PATTERN_SET, true);
    g_button_callback(EOS_BTN_PATTERN_SET, false);
    check(g_ui.browse_songs, "SHIFT + PATTERN_SET opens the song list",
          __LINE__);
    check(g_screen.song_map_valid, "the song list reads the card",
          __LINE__);
    g_ui.shift = false;

    eos_song_init(&g_chain_song);
    (void)strncpy(g_chain_song.name, "ROUTE SET",
                  EOS_PATTERN_NAME_LEN - 1u);
    g_chain_song.length = 2u;
    g_chain_song.entry[0].pattern = 2u;
    g_chain_song.entry[0].repeats = 2u;
    g_chain_song.entry[0].bars = 1u;
    g_chain_song.entry[1].pattern = 5u;
    g_chain_song.entry[1].repeats = 1u;
    g_chain_song.entry[1].bars = 2u;
    g_chain_song.loop = 1u;
    check(eos_song_valid(&g_chain_song), "the route song is valid",
          __LINE__);
    g_ui.browse_page = 0u;
    g_ui.browse_slot = 3u;

    g_button_callback(EOS_BTN_WRITE, true);
    g_button_callback(EOS_BTN_WRITE, false);
    check(strcmp(g_screen.toast_text, "SONG SAVED") == 0,
          "WRITE saves the song", __LINE__);
    check(eos_storage_has_song(eos_storage_fatfs(), 0, 3u),
          "the saved song file exists", __LINE__);
    {
        t_eos_song loaded;

        eos_song_init(&loaded);
        check(eos_storage_load_song(eos_storage_fatfs(), 0, 3u, &loaded) == 0,
              "the saved song reads back", __LINE__);
        check(strcmp(loaded.name, "ROUTE SET") == 0,
              "the saved song keeps its name", __LINE__);
        check((loaded.length == 2u) && (loaded.entry[1].pattern == 5u) &&
                  (loaded.entry[1].bars == 2u),
              "the saved song keeps its entries", __LINE__);
    }

    eos_song_init(&g_chain_song);
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);
    check(g_screen.kind == EOS_SCREEN_SONG,
          "ENTER loads the song into the editor", __LINE__);
    check(g_screen.song == 3u, "the editor shows the loaded slot", __LINE__);
    check(strcmp(g_screen.toast_text, "SONG LOADED") == 0,
          "the load says the song loaded", __LINE__);
    check((g_chain_song.length == 2u) &&
              (strcmp(g_chain_song.name, "ROUTE SET") == 0),
          "ENTER loads the saved song", __LINE__);

    g_button_callback(EOS_BTN_EXIT, true);
    g_button_callback(EOS_BTN_EXIT, false);
    check(g_screen.kind == EOS_SCREEN_PATTERN,
          "EXIT returns to the song list", __LINE__);
    check(g_ui.browse_songs, "the song list is still open", __LINE__);
    g_ui.browse_slot = 3u;

    g_button_callback(EOS_BTN_PART_ERASE, true);
    g_button_callback(EOS_BTN_PART_ERASE, false);
    check(strcmp(g_screen.toast_text, "SONG ERASED") == 0,
          "PART_ERASE erases the song", __LINE__);
    check(!eos_storage_has_song(eos_storage_fatfs(), 0, 3u),
          "the erased song file is gone", __LINE__);
    {
        t_eos_song missing;

        eos_song_init(&missing);
        check(eos_storage_load_song(eos_storage_fatfs(), 0, 3u, &missing) != 0,
              "the erased song does not load", __LINE__);
    }

    /* An empty song slot starts a new song rather than failing. */
    g_ui.browse_slot = 3u;
    g_button_callback(EOS_BTN_ENTER, true);
    g_button_callback(EOS_BTN_ENTER, false);
    check(g_screen.kind == EOS_SCREEN_SONG,
          "ENTER opens an empty song slot", __LINE__);
    check(g_chain_song.length == 0u,
          "an empty song slot starts a new song", __LINE__);
    check(strcmp(g_screen.toast_text, "NEW SONG") == 0,
          "the empty load says NEW SONG", __LINE__);

    /* A save with no card reports the mount reason. */
    _reset_panel_state();
    g_ram_present = false;
    g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
    g_ui.layer = EOS_LAYER_PATTERN;
    g_screen.kind = EOS_SCREEN_PATTERN;
    g_ui.browse_songs = true;
    g_ui.browse_slot = 3u;
    g_button_callback(EOS_BTN_WRITE, true);
    g_button_callback(EOS_BTN_WRITE, false);
    CHECK_DIALOG(g_screen, "NO CARD", "INSERT A CARD");
    g_ram_present = true;
    g_mount_status = EOS_STORAGE_MOUNT_OK;

    /* A saved project boots into its tempo, key and first pattern. */
    {
        t_eos_project project;
        uint8_t boot_slot = 0xffu;

        g_pattern.bpm = 144u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "BOOTPAT");
        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 4u,
                                       &g_pattern) == EOS_STORAGE_OK,
              "the boot pattern is saved", __LINE__);

        eos_project_init(&project);
        snprintf(project.name, sizeof(project.name), "%s", "BOOT SET");
        project.bpm = 137u;
        project.root = 3u;
        project.scale = 5u;
        check(eos_project_add_pattern(&project, 4u),
              "the boot pattern is in the project", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 2u,
                                       &project) == EOS_STORAGE_OK,
              "the boot project is saved", __LINE__);
        check(eos_storage_last_project(eos_storage_fatfs(), 0,
                                       &boot_slot) && (boot_slot == 2u),
              "the boot project is the last one", __LINE__);

        g_pattern.bpm = 99u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "CHANGED");
        eos_app_project_restore();

        check(g_pattern.bpm == 137u, "the boot applies the project tempo",
              __LINE__);
        check((g_pattern.root == 3u) && (g_pattern.scale == 5u),
              "the boot applies the project key", __LINE__);
        check(strcmp(g_pattern.name, "BOOTPAT") == 0,
              "the boot loads the first pattern", __LINE__);
        check(g_unsaved == 0, "a boot load is not dirty", __LINE__);
    }

    /* SHIFT + MASTER_FX opens SYSTEM; the project page saves, loads and
     * collects through the panel keys. */
    {
        const t_eos_storage *storage;
        t_eos_project project;
        t_eos_song song;
        uint8_t page;

        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;
        _ram_clear();
        _reset_panel_state();
        eos_app_panel_paint(5000000u);
        storage = eos_storage_fatfs();

        g_pattern.bpm = 140u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "PROJPAT");
        check(eos_storage_save_pattern(storage, 0, 4u, &g_pattern) ==
                  EOS_STORAGE_OK,
              "the project route saves a pattern", __LINE__);

        eos_song_init(&song);
        snprintf(song.name, sizeof(song.name), "%s", "ROUTE SET");
        song.length = 1u;
        song.entry[0].pattern = 4u;
        song.entry[0].repeats = 1u;
        song.entry[0].bars = 1u;
        check(eos_storage_save_song(storage, 0, 2u, &song) == EOS_STORAGE_OK,
              "the project route saves a song", __LINE__);

        g_button_callback(EOS_BTN_SHIFT, true);
        check(g_ui.shift, "SHIFT is held for the overlay", __LINE__);
        g_button_callback(EOS_BTN_MASTER_FX, true);
        g_button_callback(EOS_BTN_MASTER_FX, false);
        g_button_callback(EOS_BTN_SHIFT, false);
        check(g_screen.kind == EOS_SCREEN_SYSTEM,
              "SHIFT + MASTER_FX opens SYSTEM", __LINE__);
        check(g_screen.system_page == 0u,
              "SYSTEM opens on the first page", __LINE__);

        for (page = 0u; page < 5u; page++) {
            g_button_callback(EOS_BTN_RIGHT, true);
            g_button_callback(EOS_BTN_RIGHT, false);
        }

        check(g_screen.system_page == 5u,
              "RIGHT walks to the project page", __LINE__);

        g_trigger_callback(1u, 100u, true);
        g_trigger_callback(1u, 100u, false);
        check(g_screen.project == 1u,
              "a pad selects the project slot", __LINE__);

        g_button_callback(EOS_BTN_SHIFT, true);
        g_button_callback(EOS_BTN_WRITE, true);
        g_button_callback(EOS_BTN_WRITE, false);
        g_button_callback(EOS_BTN_SHIFT, false);
        check(strcmp(g_screen.toast_text, "PROJECT COLLECTED") == 0,
              "SHIFT + WRITE collects the card", __LINE__);
        check(eos_storage_has_project(storage, 0, 1u),
              "the collected project has a file", __LINE__);

        eos_project_init(&project);
        check(eos_storage_load_project(storage, 0, 1u, &project) ==
                  EOS_STORAGE_OK,
              "the collected project reads back", __LINE__);
        check((project.pattern_count == 1u) && (project.patterns[0] == 4u),
              "collect keeps the used pattern", __LINE__);
        check((project.song_count == 1u) && (project.songs[0] == 2u),
              "collect keeps the used song", __LINE__);
        check(project.bpm == 140u, "collect keeps the live tempo", __LINE__);

        /* SHIFT released: WRITE saves the working project without a rescan. */
        check(!g_ui.shift, "SHIFT releases after the collect", __LINE__);
        g_pattern.bpm = 150u;
        g_button_callback(EOS_BTN_WRITE, true);
        g_button_callback(EOS_BTN_WRITE, false);
        check(strcmp(g_screen.toast_text, "PROJECT SAVED") == 0,
              "WRITE saves the project", __LINE__);

        eos_project_init(&project);
        check((eos_storage_load_project(storage, 0, 1u, &project) ==
               EOS_STORAGE_OK) && (project.bpm == 150u),
              "the saved project keeps the new tempo", __LINE__);

        /* An empty slot reports a miss and leaves the live pattern alone. */
        g_trigger_callback(0u, 100u, true);
        g_trigger_callback(0u, 100u, false);
        g_pattern.bpm = 111u;
        g_button_callback(EOS_BTN_ENTER, true);
        g_button_callback(EOS_BTN_ENTER, false);
        check(g_screen.dialog_open,
              "a missing project opens a message", __LINE__);
        check(strcmp(g_screen.dialog_title[g_screen.dialog_depth - 1u],
                     "NO FILE") == 0,
              "the message names the missing file", __LINE__);
        check(g_pattern.bpm == 111u,
              "a missing project keeps the live tempo", __LINE__);
        _clear_dialogs(&g_screen);

        /* ENTER loads the chosen project and its first pattern. */
        g_trigger_callback(1u, 100u, true);
        g_trigger_callback(1u, 100u, false);
        g_pattern.bpm = 90u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "LIVE");
        g_button_callback(EOS_BTN_ENTER, true);
        g_button_callback(EOS_BTN_ENTER, false);
        check(strcmp(g_screen.toast_text, "PROJECT LOADED") == 0,
              "ENTER loads the project", __LINE__);
        check(g_pattern.bpm == 150u, "the load applies the tempo", __LINE__);
        check(strcmp(g_pattern.name, "PROJPAT") == 0,
              "the load applies the first pattern", __LINE__);

        /* The loaded slot shows the project; another slot shows empty. */
        eos_app_panel_paint(6000000u);
        check(g_display[14][58] == 1u,
              "the loaded project slot shows LOADED", __LINE__);

        g_trigger_callback(0u, 100u, true);
        g_trigger_callback(0u, 100u, false);
        eos_app_panel_paint(6001000u);
        check(g_display[14][58] == 0u,
              "another project slot shows EMPTY", __LINE__);

        g_button_callback(EOS_BTN_EXIT, true);
        g_button_callback(EOS_BTN_EXIT, false);
        check(g_screen.kind == EOS_SCREEN_HOME,
              "EXIT closes the SYSTEM overlay", __LINE__);
    }

    /* A card that mounts after attach still boots the last project once. */
    {
        t_eos_project project;

        g_ram_present = false;
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        eos_app_panel_attach();

        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;

        g_pattern.bpm = 160u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "LATEPAT");
        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 6u,
                                       &g_pattern) == EOS_STORAGE_OK,
              "the late pattern is saved", __LINE__);
        eos_project_init(&project);
        project.bpm = 161u;
        project.root = 2u;
        project.scale = 4u;
        check(eos_project_add_pattern(&project, 6u),
              "the late pattern is in the project", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 5u,
                                       &project) == EOS_STORAGE_OK,
              "the late project is saved", __LINE__);

        g_pattern.bpm = 77u;
        eos_app_panel_paint(1000000u);
        check(g_pattern.bpm == 161u,
              "a late mount applies the project tempo", __LINE__);
        check((g_pattern.root == 2u) && (g_pattern.scale == 4u),
              "a late mount applies the project key", __LINE__);
        check(strcmp(g_pattern.name, "LATEPAT") == 0,
              "a late mount loads the first pattern", __LINE__);
        check(g_screen.project == 5u,
              "a late mount selects its slot", __LINE__);

        g_pattern.bpm = 99u;
        eos_app_panel_paint(1001000u);
        check(g_pattern.bpm == 99u,
              "the boot retry stops after the load", __LINE__);
    }

    /* A mounted empty card gets the factory project and stops the retry. */
    {
        t_eos_project project;

        g_ram_present = false;
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        eos_app_panel_attach();

        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;

        g_pattern.bpm = 88u;
        g_pattern.root = 1u;
        g_pattern.scale = 2u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "KEEP");

        eos_app_panel_paint(2000000u);
        check(g_pattern.bpm == 88u,
              "the factory project keeps the live tempo", __LINE__);
        check((g_pattern.root == 1u) && (g_pattern.scale == 2u) &&
                  (strcmp(g_pattern.name, "FACTORY") == 0),
              "the factory project names the default pattern", __LINE__);
        check(eos_storage_has_pattern(eos_storage_fatfs(), 0, 0u),
              "the factory pattern is on the card", __LINE__);
        check(g_screen.project == 0u,
              "the factory project selects slot zero", __LINE__);

        /* A project saved after the first run must not load on a later paint. */
        eos_project_init(&project);
        project.bpm = 123u;
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 4u,
                                       &project) == EOS_STORAGE_OK,
              "the later project is saved", __LINE__);
        eos_app_panel_paint(2001000u);
        check(g_pattern.bpm == 88u,
              "the stopped retry does not load a later project", __LINE__);
        check(strcmp(g_pattern.name, "FACTORY") == 0,
              "the stopped retry keeps the factory pattern", __LINE__);
    }

    /* A corrupt last project stops the retry and keeps the live pattern. */
    {
        t_eos_project project;

        g_ram_present = false;
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        eos_app_panel_attach();

        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;

        g_pattern.bpm = 130u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "BADPAT");
        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 7u,
                                       &g_pattern) == EOS_STORAGE_OK,
              "the corrupt-case pattern is saved", __LINE__);
        eos_project_init(&project);
        project.bpm = 131u;
        check(eos_project_add_pattern(&project, 7u),
              "the corrupt-case project has a pattern", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 3u,
                                       &project) == EOS_STORAGE_OK,
              "the corrupt-case project is saved", __LINE__);
        check(_corrupt_project(3u), "the project file is damaged", __LINE__);
        check(eos_storage_load_project(eos_storage_fatfs(), 0, 3u, &project) !=
                  EOS_STORAGE_OK,
              "the damaged project does not load", __LINE__);

        g_pattern.bpm = 66u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "LIVE2");

        eos_app_panel_paint(3000000u);
        check(g_pattern.bpm == 66u,
              "a corrupt last project keeps the live tempo", __LINE__);
        check(strcmp(g_pattern.name, "LIVE2") == 0,
              "a corrupt last project keeps the live pattern", __LINE__);

        /* A good project saved after the stop must not load either. */
        eos_project_init(&project);
        project.bpm = 140u;
        check(eos_project_add_pattern(&project, 7u),
              "the later project has a pattern", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 5u,
                                       &project) == EOS_STORAGE_OK,
              "the later project is saved after the damage", __LINE__);
        eos_app_panel_paint(3001000u);
        check(g_pattern.bpm == 66u,
              "the stopped retry does not load after a corrupt file",
              __LINE__);
    }

    /* A valid project header with a bad CRC stops the retry too. */
    {
        t_eos_project project;

        g_ram_present = false;
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        eos_app_panel_attach();

        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;

        g_pattern.bpm = 132u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "CRCPAT");
        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 8u,
                                       &g_pattern) == EOS_STORAGE_OK,
              "the bad-CRC pattern is saved", __LINE__);
        eos_project_init(&project);
        project.bpm = 133u;
        project.root = 3u;
        project.scale = 6u;
        check(eos_project_add_pattern(&project, 8u),
              "the bad-CRC project has a pattern", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 6u,
                                       &project) == EOS_STORAGE_OK,
              "the bad-CRC project is saved", __LINE__);
        check(_damage_project_crc(6u), "the project CRC is damaged",
              __LINE__);
        eos_project_init(&project);
        check(eos_storage_load_project(eos_storage_fatfs(), 0, 6u,
                                       &project) != EOS_STORAGE_OK,
              "the bad-CRC project does not load", __LINE__);

        g_pattern.bpm = 55u;
        g_pattern.root = 4u;
        g_pattern.scale = 1u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "CRCLIVE");

        eos_app_panel_paint(4000000u);
        check(g_pattern.bpm == 55u,
              "a bad project CRC keeps the live tempo", __LINE__);
        check((g_pattern.root == 4u) && (g_pattern.scale == 1u) &&
                  (strcmp(g_pattern.name, "CRCLIVE") == 0),
              "a bad project CRC keeps the live pattern", __LINE__);

        /* A good project saved after the stop must not load either. */
        eos_project_init(&project);
        project.bpm = 144u;
        check(eos_project_add_pattern(&project, 8u),
              "the later project has a pattern", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 7u,
                                       &project) == EOS_STORAGE_OK,
              "the later project is saved after the bad CRC", __LINE__);
        eos_app_panel_paint(4001000u);
        check(g_pattern.bpm == 55u,
              "the stopped retry does not load after a bad CRC", __LINE__);
    }

    /* The boot retry gives up after its paint limit, even if a card arrives. */
    {
        t_eos_project project;
        uint32_t now = 5000000u;
        uint16_t paint;

        g_ram_present = false;
        g_mount_status = EOS_STORAGE_MOUNT_NO_CARD;
        eos_app_panel_attach();

        g_pattern.bpm = 33u;
        g_pattern.root = 5u;
        g_pattern.scale = 2u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "WAITING");

        for (paint = 0u; paint < 300u; paint++) {
            now += 66u;
            eos_app_panel_paint(now);
        }

        check(g_pattern.bpm == 33u,
              "the give-up window keeps the live tempo", __LINE__);
        check((g_pattern.root == 5u) && (g_pattern.scale == 2u) &&
                  (strcmp(g_pattern.name, "WAITING") == 0),
              "the give-up window keeps the live pattern", __LINE__);

        /* A card and a valid project arrive after the last retry. */
        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;

        g_stored = g_pattern;
        g_stored.bpm = 151u;
        snprintf(g_stored.name, sizeof(g_stored.name), "%s", "GIVEPAT");
        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 9u,
                                       &g_stored) == EOS_STORAGE_OK,
              "the give-up pattern is saved", __LINE__);
        eos_project_init(&project);
        project.bpm = 155u;
        check(eos_project_add_pattern(&project, 9u),
              "the give-up project has a pattern", __LINE__);
        check(eos_storage_save_project(eos_storage_fatfs(), 0, 9u,
                                       &project) == EOS_STORAGE_OK,
              "the give-up project is saved", __LINE__);
        eos_project_init(&project);
        check(eos_storage_load_project(eos_storage_fatfs(), 0, 9u,
                                       &project) == EOS_STORAGE_OK,
              "the give-up project is valid", __LINE__);

        now += 66u;
        eos_app_panel_paint(now);
        check(g_pattern.bpm == 33u,
              "a card after the limit does not load", __LINE__);
        check((g_pattern.root == 5u) && (g_pattern.scale == 2u) &&
                  (strcmp(g_pattern.name, "WAITING") == 0),
              "a card after the limit keeps the live pattern", __LINE__);
    }

    /* A mounted empty card gets the factory project on the first attach. */
    {
        static t_eos_pattern existing;
        uint8_t slot = 0xffu;

        _reset_panel_state();
        _ram_clear();
        g_ram_present = true;
        g_mount_status = EOS_STORAGE_MOUNT_OK;

        eos_app_panel_attach();

        check(eos_storage_last_project(eos_storage_fatfs(), 0, &slot) &&
                  (slot == 0u),
              "the first run writes the last project", __LINE__);
        check(eos_storage_has_pattern(eos_storage_fatfs(), 0, 0u),
              "the first run writes the default pattern", __LINE__);
        check(g_screen.project == 0u,
              "the first run selects the factory project", __LINE__);

        eos_patch_defaults(&g_pattern);
        g_pattern.bpm = 77u;
        eos_app_panel_attach();

        check((g_pattern.bpm == 120u) &&
                  (strcmp(g_pattern.name, "FACTORY") == 0),
              "the second boot loads the factory project", __LINE__);

        _ram_clear();
        g_ram_present = true;
        eos_patch_defaults(&existing);
        existing.bpm = 99u;
        check(eos_storage_save_pattern(eos_storage_fatfs(), 0, 0u,
                                       &existing) == EOS_STORAGE_OK,
              "an existing pattern saves before the attach", __LINE__);

        eos_app_panel_attach();

        check(!eos_storage_last_project(eos_storage_fatfs(), 0, &slot),
              "an existing pattern is not claimed as factory", __LINE__);
        check((eos_storage_load_pattern(eos_storage_fatfs(), 0, 0u,
                                        &existing) == EOS_STORAGE_OK) &&
                  (existing.bpm == 99u),
              "the existing pattern is not overwritten", __LINE__);

        _ram_clear();
        g_ram_present = true;
        _reset_panel_state();
        g_pattern.bpm = 88u;
        snprintf(g_pattern.name, sizeof(g_pattern.name), "%s", "KEEP");
        g_ram_write_fail = true;

        eos_app_panel_attach();

        check(!eos_storage_last_project(eos_storage_fatfs(), 0, &slot) &&
                  !eos_storage_has_pattern(eos_storage_fatfs(), 0, 0u),
              "a failed factory save leaves no files", __LINE__);
        check((g_pattern.bpm == 88u) &&
                  (strcmp(g_pattern.name, "KEEP") == 0),
              "a failed factory save leaves the live pattern", __LINE__);

        g_ram_write_fail = false;
        eos_app_panel_attach();
        check(eos_storage_last_project(eos_storage_fatfs(), 0, &slot),
              "the next attach retries the factory save", __LINE__);
    }

    g_ram_present = false;

    /* Do not leave the display sink pointing at the test callback. */
    eos_display_init(NULL);
}

/*----- End of file --------------------------------------------------*/
