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
 * @brief   CPU application: boot sequence, run loop and publishing.
 *
 * The interaction model lives in eos_ui. The panel callbacks in
 * `eos_app_panel.c` translate events into UI calls, and `eos_app_sample.c`
 * loads card WAVs into the arena. This file owns the live state, starts the
 * services, pumps the loop and publishes what changed to the shared block.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>

#include "freetribe.h"

#include "eos_app.h"
#include "eos_app_midi.h"
#include "eos_chain.h"
#include "eos_lock.h"
#include "eos_panel_actions.h"
#include "eos_live.h"
#include "eos_patch.h"
#include "eos_publish.h"
#include "eos_scene.h"
#include "eos_shared.h"
#include "eos_storage_fatfs.h"
#include "eos_ui.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_PUBLISH_LOOPS 32

/*----- Static variable definitions ----------------------------------*/

/* The panel and sample files read and write these through eos_app.h. */
t_eos_pattern g_pattern;
t_eos_publish g_publish;
t_eos_ui g_ui;
t_eos_screen g_screen;
uint8_t g_dirty;
uint8_t g_unsaved;
bool g_playing;

static uint32_t g_gate_step;
static t_eos_scene_ctx g_scene;
static uint8_t g_scene_index;
static uint8_t g_scene_from;
static uint32_t g_fade_start;
static uint8_t g_fade_active;
static uint8_t g_gain[EOS_PART_COUNT];

/*----- Static function prototypes -----------------------------------*/

static void _publish_all(void);

/*----- Extern function implementations ------------------------------*/

bool app_init(void) {

    uint8_t part;

    eos_patch_defaults(&g_pattern);
    eos_publish_init(&g_publish, eos_shared_cpu());
    eos_publish_params(&g_publish, &g_pattern);
    eos_publish_playing(&g_publish, false);
    eos_lock_init(&eos_shared_cpu()->locks);
    eos_live_init(&eos_shared_cpu()->live);
    eos_ui_init(&g_ui);
    eos_screen_init(&g_screen);
    eos_scene_init(&g_scene, g_pattern.scene);
    g_scene_index = 0;
    g_scene_from = 0;
    g_fade_active = 0;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_gain[part] = EOS_GAIN_UNITY;
    }

    eos_publish_gain(&g_publish, g_gain);

    g_dirty = 1;
    g_unsaved = 0;

    eos_app_panel_attach();
    eos_app_midi_attach();

    _publish_all();
    eos_app_panel_paint(clock_get());

    /* A pattern saved with sampler parts gets its samples back on boot. */
    eos_app_sample_import_pattern();

    ft_print("ElectribeOS ready. DSP owns the clock.");

    return true;
}

void app_run(void) {

    static uint32_t loops;
    static uint32_t lock_step = 0xffffffffu;
    const volatile t_eos_playhead_state *state;

    eos_app_midi_tick(clock_get() / 2u);

    if (++loops < EOS_PUBLISH_LOOPS) {
        /* The panel runs on wall time, not on the publish cadence. */
        eos_app_panel_paint(clock_get());
        return;
    }

    loops = 0;

    _publish_all();

    /* Card in, card out: settles the volume the rest of the loop uses. */
    eos_storage_fatfs_poll_present();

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
                        ? g_pattern.scene[g_scene_from].trim[part]
                        : 0u;
                uint8_t to = eos_scene_part_audible(
                                 &g_pattern.scene[g_scene_index], part)
                                 ? g_pattern.scene[g_scene_index].trim[part]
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

        chained = eos_app_chain_tick(state->step);

        if (chained >= 0) {

            const t_eos_storage *storage = eos_storage_fatfs();

            if ((storage != 0) &&
                (eos_storage_load_pattern(storage, 0, (uint8_t)chained,
                                          &g_pattern) == 0)) {
                g_dirty = 1;
                eos_app_sample_import_pattern();

                if (eos_app_sample_missing() > 0u) {
                    eos_panel_sample_message(&g_screen,
                                             EOS_PANEL_SAMPLE_MISSING);
                }

                eos_publish_seek(&g_publish, 0);
            }
        }
    }

    eos_app_panel_paint(clock_get());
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
        eos_publish_params(&g_publish, &g_pattern);

        /* A trim edit while the scene layer is armed must reach the DSP
         * without waiting for the next scene change. */
        if (!g_fade_active && g_ui.mute_armed) {
            uint8_t part;

            for (part = 0; part < EOS_PART_COUNT; part++) {
                g_gain[part] = eos_scene_part_audible(
                                   &g_pattern.scene[g_scene_index], part)
                                   ? g_pattern.scene[g_scene_index].trim[part]
                                   : 0u;
            }

            eos_publish_gain(&g_publish, g_gain);
        }

        g_dirty = 0;
    }

    /* The DSP follows the transport from the shared block, so PLAY works even
     * when the SPI command link is busy or absent. */
    eos_publish_playing(&g_publish, g_playing);

    /* SHIFT held in PERFORM arms the fill steps marked in the sequencer. */
    eos_publish_control(&g_publish, gate_mask,
                        (g_ui.layer == EOS_LAYER_PERFORM) && g_ui.shift,
                        g_pattern.bpm, g_ui.modwheel, g_ui.aftertouch);
}

/*----- End of file --------------------------------------------------*/
