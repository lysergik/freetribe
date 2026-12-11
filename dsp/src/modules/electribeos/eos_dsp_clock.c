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
 * @file    eos_dsp_clock.c
 *
 * @brief   Shared block sync, modulation and parameter locks.
 *
 * The playhead runs in the render loop, but the values it reads from the
 * CPU arrive here every 64 frames. The mod matrix and the lock ring are
 * control rate work too, so they share this file rather than the per-frame
 * render path.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "eos_dsp.h"
#include "eos_dsp_tables.h"
#include "eos_mod.h"
#include "eos_pattern.h"
#include "eos_playhead.h"
#include "eos_sample_arena.h"
#include "eos_sample_bank.h"
#include "eos_shared.h"

/*----- Static variable definitions ----------------------------------*/

uint32_t g_sample_seq;
uint32_t g_seek_seq;
float g_lfo[EOS_PART_COUNT][2];

/* Control-rate copies of the shared block. The CPU writes a sequence number
 * last; the DSP re-reads it after copying, so a torn block is retried on the
 * next control period instead of being applied half old and half new. */
static uint32_t g_control_seq;
static uint32_t g_mod_seq;
static uint32_t g_gain_seq;
static uint32_t g_param_seq;
static t_eos_control g_control;
t_eos_mod_publish g_mods;
static uint8_t g_gain[EOS_PART_COUNT];
static t_eos_mod_publish g_mods_stage;
static t_eos_param_publish g_params_stage;
static t_eos_dsp_pattern g_pattern_local[2] __attribute__((section(".sdram")));

/*----- Static function prototypes -----------------------------------*/

static void _modulate(void);

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Apply the parameter locks the CPU queued for this step.
 *
 * Entries are keyed by absolute step, so a part that walks backwards or
 * pingpongs still gets the value written for the step it actually plays.
 */
void eos_dsp_apply_locks(uint32_t step) {

    volatile t_eos_lock_ring *ring = &eos_dsp_shared_block()->locks;

    while (ring->consumer != ring->producer) {

        volatile t_eos_lock_entry *entry =
            &ring->entry[ring->consumer % EOS_LOCK_RING];

        if (entry->step > step) {
            break;
        }

        if ((entry->part < EOS_PART_COUNT) &&
            (entry->param < EOS_PART_PARAM_COUNT)) {
            g_part[entry->part].param[entry->param] = entry->value;
            eos_dsp_cache_part(entry->part);
            eos_dsp_update_coefficients(entry->part);
        }

        ring->consumer = ring->consumer + 1u;
    }
}

void eos_dsp_sync_shared(void) {

    uint8_t part;
    bool control_changed = false;

    volatile t_eos_shared *shared = eos_dsp_shared_block();
    volatile t_eos_dsp_pattern *latest;

    if (shared == 0) {
        return;
    }

    /* A CPU and a DSP image from different builds must not exchange a block
     * whose layout they disagree about. */
    if ((shared->magic != EOS_ACK_MAGIC) ||
        (shared->version != EOS_SHARED_VERSION)) {
        return;
    }

    if (shared->control.control_seq != g_control_seq) {

        uint32_t seq = shared->control.control_seq;
        t_eos_control next;

        memset(&next, 0, sizeof(next));
        next.gate_mask = shared->control.gate_mask;
        next.fill = shared->control.fill;
        next.modwheel = shared->control.modwheel;
        next.tempo_milli = shared->control.tempo_milli;
        next.control_seq = seq;
        next.seek_step = shared->control.seek_step;
        next.seek_seq = shared->control.seek_seq;
        next.aftertouch = shared->control.aftertouch;
        next.playing = shared->control.playing;

        if (shared->control.control_seq == seq) {
            g_control = next;
            g_control_seq = seq;
            control_changed = true;
        }
    }

    if (shared->mods.seq != g_mod_seq) {

        uint32_t seq = shared->mods.seq;

        memcpy(&g_mods_stage, (const void *)&shared->mods,
               sizeof(g_mods_stage));

        if (shared->mods.seq == seq) {
            memcpy(&g_mods, &g_mods_stage, sizeof(g_mods));
            g_mod_seq = seq;
        }
    }

    if (shared->gain.seq != g_gain_seq) {

        uint32_t seq = shared->gain.seq;
        uint8_t next_gain[EOS_PART_COUNT];

        memcpy(next_gain, (const void *)shared->gain.gain, sizeof(next_gain));

        if (shared->gain.seq == seq) {
            memcpy(g_gain, next_gain, sizeof(g_gain));
            g_gain_seq = seq;
        }
    }

    if (shared->params.seq != g_param_seq) {

        uint32_t seq = shared->params.seq;

        memcpy(&g_params_stage, (const void *)&shared->params,
               sizeof(g_params_stage));

        if (shared->params.seq == seq) {

            g_param_seq = seq;

            for (part = 0; part < EOS_PART_COUNT; part++) {
                memcpy(g_part[part].param,
                       (const void *)g_params_stage.part[part],
                       sizeof(g_part[part].param));
                eos_dsp_cache_part(part);
                eos_dsp_update_coefficients(part);
            }

            eos_dsp_fx_set_global(EOS_DSP_MFX_TYPE_PARAM,
                                  (int32_t)g_params_stage.master[EOS_M_FX_TYPE]);
            eos_dsp_fx_set_global(EOS_DSP_MFX_MIX_PARAM,
                                  (int32_t)g_params_stage.master[EOS_M_FX_MIX]);
            eos_dsp_fx_set_global(EOS_DSP_MFX_A_PARAM,
                                  (int32_t)g_params_stage.master[EOS_M_FX_A]);
            eos_dsp_fx_set_global(EOS_DSP_MFX_B_PARAM,
                                  (int32_t)g_params_stage.master[EOS_M_FX_B]);
            eos_dsp_fx_set_global(EOS_DSP_MFX_C_PARAM,
                                  (int32_t)g_params_stage.master[EOS_M_FX_C]);
            eos_dsp_fx_set_global(
                EOS_DSP_MFX_SYNC_PARAM,
                (int32_t)g_params_stage.master[EOS_M_TEMPO_SYNC]);
        }
    }

    latest = eos_pattern_latest(&shared->ipc, g_playhead.pattern_seq);

    if ((latest != 0) &&
        ((g_playhead.pending_pattern == NULL) ||
         (g_playhead.pending_pattern->seq < latest->seq))) {

        uint32_t seq = latest->seq;
        t_eos_dsp_pattern *dest = &g_pattern_local[0];

        /* Never overwrite the pattern the playhead is reading. The other
         * buffer may hold a pending pattern; replacing that is safe because
         * the newer pattern supersedes it at the next step boundary. */
        if (g_playhead.pattern == &g_pattern_local[0]) {
            dest = &g_pattern_local[1];
        }

        memcpy(dest, (const void *)latest, sizeof(*dest));

        /* The CPU owns the shared slot; only hand the playhead a copy whose
         * sequence did not move while it was being taken. */
        if (latest->seq == seq) {
            eos_playhead_offer(&g_playhead, dest);
        }
    }

    /* Rebuild the sample bank when the CPU publishes a new registry. */
    if (shared->samples.seq != g_sample_seq) {

        g_sample_seq = shared->samples.seq;
        eos_sample_bank_init(&g_samples);
        eos_sample_bank_apply(
            &g_samples,
            (const t_eos_sample_registry *)&shared->samples,
            (const int16_t *)(uintptr_t)EOS_SAMPLE_ARENA_DSP_BASE);
    }

    if (g_control.seek_seq != g_seek_seq) {

        g_seek_seq = g_control.seek_seq;
        eos_playhead_seek(&g_playhead, g_control.seek_step);
    }

    /* The CPU owns the transport, but a direct module command still works
     * while no new control block has arrived. */
    if (control_changed && (g_control.playing != g_transport)) {

        g_transport = g_control.playing;

        if (g_transport != 0) {
            eos_playhead_play(&g_playhead);
        } else {
            eos_playhead_stop(&g_playhead);
            eos_dsp_voice_release_all();
        }
    }

    _modulate();

    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_scene_gain[part] = (float)g_gain[part] / (float)EOS_GAIN_UNITY;
    }

    eos_playhead_set_gate_mask(&g_playhead, g_control.gate_mask);
    eos_playhead_set_fill(&g_playhead, g_control.fill != 0);
    eos_playhead_set_tempo(&g_playhead, g_control.tempo_milli);
    eos_dsp_fx_set_tempo(g_control.tempo_milli);
}

/*----- Static function implementations ------------------------------*/

/**
 * @brief   Run each part's modulation slots at control rate.
 *
 * Filter cutoff is the destination that matters most and is applied here;
 * audio rate destinations stay on the step path.
 */
static void _modulate(void) {

    const t_eos_mod_publish *mods = &g_mods;
    uint8_t wheel = g_control.modwheel;
    uint8_t touch = g_control.aftertouch;
    uint8_t part;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        int16_t sources[EOS_SRC_COUNT];
        int32_t offset;
        float rate1 = eos_dsp_param_norm(part, EOS_P_LFO1_RATE);
        float rate2 = eos_dsp_param_norm(part, EOS_P_LFO2_RATE);

        g_lfo[part][0] += EOS_TWO_PI * (0.05f + (rate1 * 20.0f)) /
                          (float)g_sample_rate * (float)EOS_SYNC_FRAMES;
        g_lfo[part][1] += EOS_TWO_PI * (0.05f + (rate2 * 20.0f)) /
                          (float)g_sample_rate * (float)EOS_SYNC_FRAMES;

        if (g_lfo[part][0] > EOS_TWO_PI) {
            g_lfo[part][0] -= EOS_TWO_PI;
        }

        if (g_lfo[part][1] > EOS_TWO_PI) {
            g_lfo[part][1] -= EOS_TWO_PI;
        }

        memset(sources, 0, sizeof(sources));

        /* The newest sounding voice of the part feeds the envelope
         * sources, so a filter sweep can drag the matrix with it. */
        {
            uint8_t v;
            uint32_t newest = 0;
            const t_voice *pick = 0;

            for (v = 0; v < EOS_VOICE_COUNT; v++) {

                if ((g_voice[v].active == 0) || (g_voice[v].part != part)) {
                    continue;
                }

                if ((pick == 0) || (g_voice[v].age > newest)) {
                    newest = g_voice[v].age;
                    pick = &g_voice[v];
                }
            }

            if (pick != 0) {
                sources[EOS_SRC_AMP_ENV] = eos_mod_env_source(pick->env);
                sources[EOS_SRC_FILTER_ENV] = eos_mod_env_source(pick->fenv);
            }
        }

        /* The panel's performance controls arrive with the transport, so a
         * mod wheel sweep moves every part that routes it. */
        sources[EOS_SRC_MODWHEEL] = eos_mod_wheel_source(wheel);
        sources[EOS_SRC_AFTERTOUCH] = eos_mod_wheel_source(touch);

        /* Velocity and key track stay per voice, but the step the part is on
         * belongs here: every voice of the part sweeps together. */
        sources[EOS_SRC_STEP_VALUE] = eos_dsp_part_step_value(part);

        sources[EOS_SRC_LFO1] = (int16_t)(sinf(g_lfo[part][0]) * 1024.0f);
        sources[EOS_SRC_LFO2] =
            (int16_t)((1.0f - (4.0f * fabsf((g_lfo[part][1] / EOS_TWO_PI) -
                                             0.5f))) *
                      1024.0f);

        offset = eos_mod_sum((const t_eos_mod_matrix *)&mods->part[part],
                             sources, EOS_P_CUTOFF);

        eos_dsp_apply_cutoff(part,
                             (int32_t)g_part[part].param[EOS_P_CUTOFF] + offset);

        /* Pitch and level are applied per sample from these factors. */
        offset = eos_mod_sum((const t_eos_mod_matrix *)&mods->part[part],
                             sources, EOS_P_OSC1_PITCH);
        g_mod_pitch[part] = eos_dsp_pitch_scale(offset);

        offset = eos_mod_sum((const t_eos_mod_matrix *)&mods->part[part],
                             sources, EOS_P_AMP_LEVEL);
        g_mod_amp[part] = eos_mod_amp_gain(offset);
    }
}

/*----- End of file --------------------------------------------------*/
