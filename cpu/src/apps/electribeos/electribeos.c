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
 * @file    electribeos.c
 *
 * @brief   CPU application: panel to pattern, pattern to shared memory.
 *
 * The interaction model lives in eos_ui; this file only translates panel
 * events into UI calls, publishes what changed, and lights the panel.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>
#include <string.h>

#include "svc_display.h"
#include "svc_panel.h"
#include "freetribe.h"

#include "dev_dsp_ipc.h"

#include "eos_chain.h"
#include "eos_display.h"
#include "eos_live.h"
#include "eos_lock.h"
#include "eos_param.h"
#include "eos_patch.h"
#include "eos_publish.h"
#include "eos_sample_arena.h"
#include "eos_sample_bank.h"
#include "eos_shared.h"
#include "eos_storage_fatfs.h"
#include "eos_wav.h"
#include "eos_sync.h"
#include "eos_ui.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_PUBLISH_LOOPS 32

/*----- Static variable definitions ----------------------------------*/

static t_eos_pattern g_pattern;
static t_eos_publish g_publish;
static t_eos_ui g_ui;
static t_eos_sync g_sync;
static t_eos_chain_run g_chain;
static uint32_t g_gate_step;
static t_eos_scene_ctx g_scene;
static uint8_t g_scene_index;
static uint8_t g_scene_from;
static uint32_t g_fade_start;
static uint8_t g_fade_active;
static uint8_t g_gain[EOS_PART_COUNT];

static uint8_t g_dirty;
static bool g_playing;
static int16_t g_synced_part = -1;

/*----- Static function prototypes -----------------------------------*/

static void _publish_all(void);
static void _paint_leds(void);
static void _paint_display(void);
static void _display_pixel(uint16_t x, uint16_t y, bool lit);
static uint8_t _put_text(char *dst, uint8_t pos, const char *text);
static uint8_t _put_number(char *dst, uint8_t pos, uint16_t value);
static void _button_callback(uint8_t index, bool state);
static void _trigger_callback(uint8_t pad, uint8_t vel, bool state);
static void _knob_callback(uint8_t index, uint8_t value);
static void _encoder_callback(uint8_t index, uint8_t value);
static void _send_param(uint16_t param, uint16_t value);
static bool _ipc_send(void *ctx, uint32_t address, const uint32_t *words,
                      uint16_t count);
static int _file_read(void *ctx, uint8_t *data, uint32_t length);
static void _import_sample(void);
static void _import_sample_slot(uint8_t slot, bool quiet);
static void _import_pattern_samples(void);
static void _dsp_send(void *ctx, uint16_t index, uint16_t value);

/*----- Extern function implementations ------------------------------*/

bool app_init(void) {

    uint8_t part;

    eos_patch_defaults(&g_pattern);
    eos_publish_init(&g_publish, eos_shared_cpu());
    eos_lock_init(&eos_shared_cpu()->locks);
    eos_live_init(&eos_shared_cpu()->live);
    eos_ui_init(&g_ui);
    eos_sync_init(&g_sync, _dsp_send, 0);
    eos_chain_start(&g_chain);
    eos_scene_init(&g_scene, g_pattern.scene);
    g_scene_index = 0;
    g_scene_from = 0;
    g_fade_active = 0;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_gain[part] = EOS_GAIN_UNITY;
    }

    eos_publish_gain(&g_publish, g_gain);

    g_dirty = 1;

    /* The engine boots on its own defaults: give it the pattern's. */
    eos_sync_all(&g_sync, &g_pattern);
    eos_sync_master(&g_sync, &g_pattern);
    g_synced_part = 0;

    ft_register_panel_callback(BUTTON_EVENT, _button_callback);
    ft_register_panel_callback(TRIGGER_EVENT, _trigger_callback);
    ft_register_panel_callback(KNOB_EVENT, _knob_callback);
    ft_register_panel_callback(ENCODER_EVENT, _encoder_callback);

    eos_display_init(_display_pixel);

    _publish_all();
    _paint_leds();

    /* A pattern saved with sampler parts gets its samples back on boot. */
    _import_pattern_samples();

    ft_print("ElectribeOS ready. DSP owns the clock.");

    return true;
}

void app_run(void) {

    static uint32_t loops;
    static uint32_t lock_step = 0xffffffffu;
    const volatile t_eos_playhead_state *state;

    if (++loops < EOS_PUBLISH_LOOPS) {
        return;
    }

    loops = 0;

    _publish_all();

    state = eos_publish_playhead(&g_publish);

    if (state != 0) {

        int16_t chained;

        /* A BAR press picks a scene; parts cross over one beat. */
        if (g_ui.scene != g_scene_index) {
            g_scene_from = g_scene_index;
            g_scene_index = g_ui.scene;
            eos_scene_select(&g_scene, g_ui.scene, 0);
            g_fade_start = state->step;
            g_fade_active = 1;
            g_dirty = 1;
        }

        if (g_fade_active) {

            uint32_t elapsed = state->step - g_fade_start;
            uint8_t blend = (elapsed >= 4u) ? EOS_GAIN_UNITY
                                            : (uint8_t)(elapsed * 64u);
            uint8_t part;

            for (part = 0; part < EOS_PART_COUNT; part++) {

                uint8_t from =
                    eos_scene_part_audible(&g_pattern.scene[g_scene_from],
                                           part)
                        ? EOS_GAIN_UNITY
                        : 0u;
                uint8_t to = eos_scene_part_audible(
                                 &g_pattern.scene[g_scene_index], part)
                                 ? EOS_GAIN_UNITY
                                 : 0u;

                g_gain[part] = eos_scene_mix_gain(from, to, blend);
            }

            eos_publish_gain(&g_publish, g_gain);

            if (blend >= EOS_GAIN_UNITY) {
                g_fade_active = 0;
            }
        }

        eos_lock_service(&eos_shared_cpu()->locks, &g_pattern, state,
                         &lock_step);

        /* GATE ARP retriggers the pads that are down, once per beat. */
        if (g_ui.gate_arp && (g_ui.held != 0) &&
            ((state->step & 3u) == 0u) && (state->step != g_gate_step)) {

            volatile t_eos_live_ring *live = &eos_shared_cpu()->live;
            uint8_t pad;

            g_gate_step = state->step;

            for (pad = 0; pad < EOS_PAD_COUNT; pad++) {

                if ((g_ui.held & (1u << pad)) == 0) {
                    continue;
                }

                eos_live_note_off(live, g_ui.part, eos_ui_note_of(pad));
                eos_live_note_on(live, g_ui.part, eos_ui_note_of(pad), 100);
            }
        }

        chained = eos_chain_tick(&g_chain, &g_pattern, state->step);

        if (chained >= 0) {

            const t_eos_storage *storage = eos_storage_fatfs();

            if ((storage != 0) &&
                (eos_storage_load_pattern(storage, 0, (uint8_t)chained,
                                          &g_pattern) == 0)) {
                g_dirty = 1;
                eos_sync_all(&g_sync, &g_pattern);
                eos_sync_master(&g_sync, &g_pattern);
                _import_pattern_samples();
                eos_publish_seek(&g_publish, 0);
            }
        }
    }

    /* A part switch hands the engine that part's stored sound. */
    if ((int16_t)g_ui.part != g_synced_part) {
        eos_sync_part(&g_sync, &g_pattern, g_ui.part);
        g_synced_part = (int16_t)g_ui.part;
    }

    _paint_leds();
}

/*----- Static function implementations ------------------------------*/

static void _publish_all(void) {

    uint16_t gate_mask;

    gate_mask = eos_scene_gate_mask(&g_scene);

    /* While a change fades, the old scene still has to fire its steps; the
     * per part gain is what carries the crossfade. */
    if (g_fade_active) {

        uint8_t part;

        for (part = 0; part < EOS_PART_COUNT; part++) {
            if (eos_scene_part_audible(&g_pattern.scene[g_scene_from], part)) {
                gate_mask |= (uint16_t)(1u << part);
            }
        }
    }

    if (g_dirty != 0) {
        eos_publish_pattern(&g_publish, &g_pattern, gate_mask);
        eos_publish_mod(&g_publish, &g_pattern);
        g_dirty = 0;
    }

    /* SHIFT held in PERFORM arms the fill steps marked in the sequencer. */
    eos_publish_control(&g_publish, gate_mask,
                        (g_ui.layer == EOS_LAYER_PERFORM) && g_ui.shift,
                        g_pattern.bpm);
}

static void _paint_leds(void) {

    t_eos_ui_leds leds;
    uint8_t pad;
    uint8_t bar;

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

    _paint_display();
}

/**
 * @brief   Draw the scene number and its name on the panel.
 *
 * While the name editor is open the second line is what has been typed so
 * far plus a cursor, and the rest of the panel is the key legend, because
 * the pads type letters rather than play.
 */
static void _paint_display(void) {

    char line[EOS_DISPLAY_COLS + 1];
    const t_eos_scene *scene;
    uint8_t pos;

    if (g_ui.scene >= EOS_SCENE_COUNT) {
        return;
    }

    scene = &g_pattern.scene[g_ui.scene];

    pos = _put_text(line, 0, "SCENE ");
    pos = _put_number(line, pos, (uint16_t)(g_ui.scene + 1u));
    line[pos] = '\0';
    eos_display_show(0, line);

    pos = _put_text(line, 0, scene->name);

    if (g_ui.name_edit) {
        if (pos < EOS_DISPLAY_COLS) {
            line[pos++] = '_';
        }
    }

    line[pos] = '\0';
    eos_display_show(1, line);

    if (!g_ui.name_edit) {
        eos_display_show(2, "");
        eos_display_show(3, "");
        return;
    }

    pos = _put_text(line, 0, "CHARS PAGE ");
    pos = _put_number(line, pos, (uint16_t)(g_ui.name_page + 1u));
    line[pos] = '\0';
    eos_display_show(2, line);

    eos_display_show(3, "BARS PICK PAGE");
    eos_display_show(4, "ENTER OK EXIT NO");
    eos_display_show(5, "ERASE DELETES");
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

/** Append text to a display line, never past its width. */
static uint8_t _put_text(char *dst, uint8_t pos, const char *text) {

    while ((*text != '\0') && (pos < EOS_DISPLAY_COLS)) {
        dst[pos] = *text;
        pos++;
        text++;
    }

    return pos;
}

/** Append a number, 0 to 999, to a display line. */
static uint8_t _put_number(char *dst, uint8_t pos, uint16_t value) {

    char digits[4];
    uint8_t count = 0;

    if (value == 0u) {
        digits[count++] = '0';
    }

    while ((value != 0u) && (count < 3u)) {
        digits[count++] = (char)('0' + (value % 10u));
        value = (uint16_t)(value / 10u);
    }

    while ((count > 0u) && (pos < EOS_DISPLAY_COLS)) {
        count--;
        dst[pos] = digits[count];
        pos++;
    }

    return pos;
}

static void _button_callback(uint8_t index, bool state) {

    switch (index) {

    case EOS_BTN_PLAY:
        if (state) {
            g_playing = true;
            ft_set_module_param(0, EOS_DSP_TRANSPORT_PARAM,
                                EOS_DSP_TRANSPORT_PLAY);
        }
        return;

    case EOS_BTN_STOP:
        if (state) {
            g_playing = false;
            ft_set_module_param(0, EOS_DSP_TRANSPORT_PARAM,
                                EOS_DSP_TRANSPORT_STOP);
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
            g_dirty = 1;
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

        /* SHIFT + WRITE imports the part's WAV instead of saving a pattern. */
        if (g_ui.shift) {
            _import_sample();
            return;
        }

        result = (storage != 0)
                     ? eos_storage_save_pattern(storage, 0, slot, &g_pattern)
                     : -1;

        ft_printf("save %d slot %d", result, (int)slot + 1);
        return;
    }

    case EOS_BTN_ENTER: {

        const t_eos_storage *storage = eos_storage_fatfs();

        if ((!state) || (storage == 0) || (g_ui.layer != EOS_LAYER_PATTERN)) {
            return;
        }

        if (eos_storage_load_pattern(storage, 0, eos_ui_slot_of(&g_ui),
                                     &g_pattern) == 0) {
            g_dirty = 1;
            eos_sync_all(&g_sync, &g_pattern);
            eos_sync_master(&g_sync, &g_pattern);
            _import_pattern_samples();
        }
        return;
    }

    default:
        break;
    }

    if (eos_ui_button(&g_ui, &g_pattern, index, state)) {

        /* The panel just edited part or master parameters, so hand them
         * to the DSP instead of waiting for the next part switch. */
        eos_sync_part(&g_sync, &g_pattern, g_ui.part);
        eos_sync_master(&g_sync, &g_pattern);
        g_dirty = 1;
    }
}

static void _trigger_callback(uint8_t pad, uint8_t vel, bool state) {

    /* KEYBOARD plays; every other layer edits. */
    if (g_ui.layer == EOS_LAYER_PART) {

        volatile t_eos_live_ring *live = &eos_shared_cpu()->live;
        uint8_t note;
        bool on;

        if (!eos_ui_key(&g_ui, pad, state, &note, &on)) {
            return;
        }

        if (on) {
            eos_live_note_on(live, g_ui.part, note, (vel == 0) ? 100 : vel);
        } else {
            eos_live_note_off(live, g_ui.part, note);
        }

        return;
    }

    if (eos_ui_pad(&g_ui, &g_pattern, pad, state)) {
        g_dirty = 1;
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

    uint16_t param = eos_ui_knob_param_for(g_ui.part_page, index);
    uint16_t scaled;

    if (param == 0xffffu) {
        return;
    }

    scaled = (uint16_t)(((uint32_t)value * EOS_PARAM_MAX) / 255u);

    /* With MFX_HOLD lit the knobs edit the master, then the sequencer's
     * focused step, and only then the part itself. */
    if (eos_ui_master_knob(&g_ui, &g_pattern, index, scaled)) {
        eos_sync_master(&g_sync, &g_pattern);
        g_dirty = 1;
        return;
    }

    if (eos_ui_lock_knob(&g_ui, &g_pattern, index, scaled)) {
        g_dirty = 1;
        return;
    }

    eos_patch_set(&g_pattern.part[g_ui.part], param, scaled);
    _send_param(param, scaled);
    g_dirty = 1;
}

static void _encoder_callback(uint8_t index, uint8_t value) {

    uint16_t scaled = (uint16_t)(((uint32_t)value * EOS_PARAM_MAX) / 255u);
    uint16_t param;

    switch (index) {

    case 0x01: /* OSC */
        param = EOS_P_OSC1_TYPE;
        scaled = (uint16_t)(value % EOS_OSC_COUNT);
        break;

    case 0x02: /* FILTER */
        param = EOS_P_CUTOFF;
        break;

    case 0x03: /* MOD */
        param = EOS_P_OSC2_DETUNE;
        break;

    default:
        return;
    }

    eos_patch_set(&g_pattern.part[g_ui.part], param, scaled);
    _send_param(param, scaled);
    g_dirty = 1;
}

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
 * The card holds source WAVs next to the patterns (`/EOS/SMP_nnn.wav`).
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
    int uploaded;

    if ((storage == 0) || (storage->open == 0) || (storage->close == 0)) {
        if (!quiet) {
            ft_print("sample: no card");
        }
        return;
    }

    eos_storage_sample_path(path, sizeof(path), slot);

    file = storage->open(0, path, false);

    if (file == 0) {
        if (!quiet) {
            ft_printf("sample: no %s", path);
        }
        return;
    }

    memset(&info, 0, sizeof(info));

    if (eos_wav_parse(_file_read, file, &info) != 0) {
        storage->close(file);
        if (!quiet) {
            ft_print("sample: bad wav");
        }
        return;
    }

    storage->close(file);

    bytes = (uint32_t)info.frames * info.channels * 2u;
    bytes = (bytes + 3u) & ~3u;

    /* Re-importing a slot frees its old block first, otherwise every import
     * of the same slot leaks the previous sample. */
    eos_sample_unregister((t_eos_sample_registry *)&shared->samples, slot);

    offset = eos_sample_arena_alloc(
        (const t_eos_sample_registry *)&shared->samples, bytes);

    if (offset == 0) {
        if (!quiet) {
            ft_print("sample: arena full");
        }
        return;
    }

    file = storage->open(0, path, false);

    if (file == 0) {
        if (!quiet) {
            ft_print("sample: reopen failed");
        }
        return;
    }

    uploaded = eos_wav_import(_file_read, file, _ipc_send, 0,
                              EOS_SAMPLE_ARENA_DSP_BASE + offset, 0,
                              &path[9], &header);

    storage->close(file);

    if (uploaded <= 0) {
        if (!quiet) {
            ft_printf("sample: import %d", uploaded);
        }
        return;
    }

    if (!eos_sample_register((t_eos_sample_registry *)&shared->samples, slot,
                             &header, offset)) {
        if (!quiet) {
            ft_print("sample: register failed");
        }
        return;
    }

    if (!quiet) {

        ft_printf("sample %d: %d bytes", (int)slot, uploaded);
    }
}

/** Import the WAV that belongs to the selected part's sample slot. */
static void _import_sample(void) {

    uint8_t slot = (uint8_t)(eos_patch_get(&g_pattern.part[g_ui.part],
                                           EOS_P_SAMPLE_SLOT) &
                             (EOS_SAMPLE_BANK_SLOTS - 1u));

    _import_sample_slot(slot, false);
}

/** Load every sample the pattern's parts name, skipping what is loaded. */
static void _import_pattern_samples(void) {

    const volatile t_eos_sample_registry *registry =
        &eos_shared_cpu()->samples;
    uint8_t part;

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
    }
}

static void _dsp_send(void *ctx, uint16_t index, uint16_t value) {

    (void)ctx;

    ft_set_module_param(0, index, (int32_t)value);
}

static void _send_param(uint16_t param, uint16_t value) {

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    ft_set_module_param(0, (uint16_t)(((uint16_t)g_ui.part << 8) | param),
                        (int32_t)value);
}

/*----- End of file --------------------------------------------------*/
