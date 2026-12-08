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
 * @file    eos_engine.c
 *
 * @brief   Sequencer to DSP orchestration.
 *
 * Per control tick the engine evaluates the modulation matrix, applies step
 * locks, and sends only the parameters that actually changed. Note events
 * are allocated to voices with an explicit gate length, so the DSP can run
 * its envelopes sample accurately.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_engine.h"
#include "eos_param.h"
#include "eos_playhead.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_LFO_TABLE_SIZE 64
#define EOS_LFO_MIN_MILLIHZ 50u
#define EOS_LFO_MAX_MILLIHZ 20050u
#define EOS_ENV_MAX_MS 4000
#define EOS_NO_NOTE 255

/*----- Static variable definitions ----------------------------------*/

static const int16_t g_sine[EOS_LFO_TABLE_SIZE + 1] = {
    0,    100,  199,  297,  392,  483,  569,  650,  724,  792,  851,  901,
    941,  971,  990,  999,  1000, 999,  990,  971,  941,  901,  851,  792,
    724,  650,  569,  483,  392,  297,  199,  100,  0,    -100, -199, -297,
    -392, -483, -569, -650, -724, -792, -851, -901, -941, -971, -990, -999,
    -1000, -999, -990, -971, -941, -901, -851, -792, -724, -650, -569, -483,
    -392, -297, -199, -100, 0};

/*----- Static function prototypes -----------------------------------*/

static void _seq_event(void *user, uint8_t part, uint8_t step,
                       const t_eos_step *data, uint32_t duration_us,
                       uint8_t instance, uint8_t instances);

static void _control(t_eos_engine *engine);
static void _sync_config(t_eos_engine *engine);

static uint16_t _effective(const t_eos_engine *engine, uint8_t part,
                           uint16_t param);
static int32_t _mod_offset(const t_eos_engine *engine, uint8_t part,
                           uint16_t param);

static void _flush_part(t_eos_engine *engine, uint8_t part);
static void _flush_master(t_eos_engine *engine);
static void _flush_gains(t_eos_engine *engine);

static void _apply_locks(t_eos_engine *engine, uint8_t part,
                         const t_eos_step *step);
static void _clear_locks(t_eos_engine *engine, uint8_t part);

static void _update_sources(t_eos_engine *engine, uint8_t part);
static void _update_gates(t_eos_engine *engine);
static void _release_due(t_eos_engine *engine);

static void _lfo_tick(t_eos_engine *engine, uint8_t part, uint8_t index);
static int16_t _lfo_value(uint8_t type, uint32_t phase, int16_t random);
static int16_t _env_value(uint32_t now, uint32_t on, uint32_t off, bool gated,
                          uint16_t attack, uint16_t decay, uint16_t sustain,
                          uint16_t release);
static uint16_t _env_ms(uint16_t value);
static int16_t _rand_bipolar(t_eos_engine *engine);
static void _song_tick(t_eos_engine *engine);

/*----- Extern function implementations ------------------------------*/

void eos_engine_init(t_eos_engine *engine, t_eos_pattern *pattern,
                     t_eos_engine_sink sink) {

    uint8_t part;

    if (engine == NULL) {
        return;
    }

    memset(engine, 0, sizeof(*engine));

    engine->pattern = pattern;
    engine->sink = sink;

    eos_seq_init(&engine->seq);
    eos_voice_init(&engine->voices);

    if (pattern != NULL) {
        eos_scene_init(&engine->scenes, pattern->scene);
        eos_seq_bind(&engine->seq, pattern->pattern);
        eos_seq_set_bpm(&engine->seq, pattern->bpm);
        eos_seq_set_swing(&engine->seq, pattern->swing);
    } else {
        eos_scene_init(&engine->scenes, NULL);
    }

    eos_seq_set_callback(&engine->seq, _seq_event, engine);

    for (part = 0; part < EOS_PART_COUNT; part++) {
        engine->last_note[part] = EOS_NO_NOTE;
        engine->scene_gain[part] = 255;
        engine->source[part][EOS_SRC_NONE] = 0;
    }

    engine->scene_fade_ms = 0;

    eos_engine_send_all(engine);
}

void eos_engine_set_pattern(t_eos_engine *engine, t_eos_pattern *pattern) {

    if (engine == NULL) {
        return;
    }

    engine->pattern = pattern;

    if (pattern != NULL) {
        eos_scene_init(&engine->scenes, pattern->scene);
        eos_seq_bind(&engine->seq, pattern->pattern);
        eos_seq_set_bpm(&engine->seq, pattern->bpm);
        eos_seq_set_swing(&engine->seq, pattern->swing);
        engine->song_index = 0;
        engine->song_bars = 0;
        engine->song_last_bar = 0;
    }

    eos_engine_send_all(engine);
}

void eos_engine_set_sink(t_eos_engine *engine, t_eos_engine_sink sink) {

    if (engine != NULL) {
        engine->sink = sink;
    }
}

void eos_engine_tick(t_eos_engine *engine, uint32_t us) {

    if (engine == NULL) {
        return;
    }

    engine->now_ms += (us / 1000u);
    engine->clock_accum_us += (us % 1000u);

    if (engine->clock_accum_us >= 1000u) {
        engine->now_ms += engine->clock_accum_us / 1000u;
        engine->clock_accum_us %= 1000u;
    }

    if (engine->pattern != NULL) {
        eos_seq_set_bpm(&engine->seq, engine->pattern->bpm);
        eos_seq_set_swing(&engine->seq, engine->pattern->swing);
    }

    eos_seq_tick(&engine->seq, us);

    _release_due(engine);
    _update_gates(engine);

    engine->control_accum_us += us;

    while (engine->control_accum_us >= EOS_CONTROL_INTERVAL_US) {

        engine->control_accum_us -= EOS_CONTROL_INTERVAL_US;

        _control(engine);
        eos_scene_tick(&engine->scenes, EOS_CONTROL_INTERVAL_US / 1000u);
        _flush_gains(engine);
    }

    _song_tick(engine);
}

void eos_engine_transport(t_eos_engine *engine, bool play) {

    if (engine == NULL) {
        return;
    }

    if (play) {

        if (engine->pattern != NULL) {
            eos_seq_set_gate_mask(&engine->seq,
                                  eos_scene_gate_mask(&engine->scenes));
        }

        eos_seq_play(&engine->seq);
        eos_engine_send_all(engine);

    } else {
        eos_engine_stop(engine);
    }
}

void eos_engine_stop(t_eos_engine *engine) {

    if (engine == NULL) {
        return;
    }

    eos_seq_stop(&engine->seq);
    eos_engine_panic(engine);
}

void eos_engine_set_fill(t_eos_engine *engine, bool fill) {

    if (engine != NULL) {
        eos_seq_set_fill(&engine->seq, fill);
    }
}

void eos_engine_panic(t_eos_engine *engine) {

    uint8_t i;

    if (engine == NULL) {
        return;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        const t_eos_voice *voice = &engine->voices.voice[i];

        if ((voice->state != EOS_VOICE_FREE) && (engine->sink.part_note)) {
            engine->sink.part_note(engine->sink.ctx, voice->part, voice->note,
                                   0, false);
        }
    }

    eos_voice_release_all(&engine->voices);

    for (i = 0; i < EOS_PART_COUNT; i++) {
        engine->gated[i] = false;
        engine->note_off_ms[i] = engine->now_ms;
    }
}

void eos_engine_note_on(t_eos_engine *engine, uint8_t part, uint8_t note,
                        uint8_t vel) {

    int16_t slot;
    uint8_t mapped;

    if ((engine == NULL) || (part >= EOS_PART_COUNT) || (note > 127)) {
        return;
    }

    mapped = note;

    if (vel == 0) {
        eos_engine_note_off(engine, part, mapped);
        return;
    }

    if (eos_scene_part_audible(&engine->scenes.scene[engine->scenes.target],
                               part) == false) {
        return;
    }

    slot = eos_voice_alloc(&engine->voices, part, mapped, vel, engine->now_ms);

    if (slot < 0) {
        return;
    }

    eos_voice_set_off(&engine->voices, (uint8_t)slot, 0xffffffffu);

    engine->last_note[part] = mapped;
    engine->last_vel[part] = vel;
    engine->note_on_ms[part] = engine->now_ms;

    if (engine->sink.part_note) {
        engine->sink.part_note(engine->sink.ctx, part, mapped, vel, true);
    }
}

void eos_engine_note_off(t_eos_engine *engine, uint8_t part, uint8_t note) {

    uint8_t i;

    if ((engine == NULL) || (part >= EOS_PART_COUNT)) {
        return;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        t_eos_voice *voice = &engine->voices.voice[i];

        if ((voice->state == EOS_VOICE_ACTIVE) && (voice->part == part) &&
            (voice->note == note)) {

            if (engine->sink.part_note) {
                engine->sink.part_note(engine->sink.ctx, part, note, 0, false);
            }

            eos_voice_release_slot(&engine->voices, i);
        }
    }
}

void eos_engine_set_param(t_eos_engine *engine, uint8_t part, uint16_t param,
                          int32_t value) {

    if ((engine == NULL) || (engine->pattern == NULL) ||
        (part >= EOS_PART_COUNT)) {
        return;
    }

    eos_patch_set(&engine->pattern->part[part], param, value);

    if ((param == EOS_P_VOICE_MODE) || (param == EOS_P_VOICE_CAP)) {
        _sync_config(engine);
    }

    _flush_part(engine, part);
}

void eos_engine_set_master(t_eos_engine *engine, uint16_t param,
                           int32_t value) {

    if ((engine == NULL) || (engine->pattern == NULL) ||
        (param >= EOS_MASTER_PARAM_COUNT)) {
        return;
    }

    if (value < 0) {
        value = 0;
    }

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    engine->pattern->master[param] = (uint16_t)value;
    _flush_master(engine);
}

void eos_engine_scene(t_eos_engine *engine, uint8_t index) {

    if (engine == NULL) {
        return;
    }

    eos_scene_select(&engine->scenes, index, engine->scene_fade_ms);
    eos_seq_set_gate_mask(&engine->seq, eos_scene_gate_mask(&engine->scenes));
}

void eos_engine_scene_fade(t_eos_engine *engine, uint16_t fade_ms) {

    if (engine != NULL) {
        engine->scene_fade_ms = fade_ms;
    }
}

void eos_engine_toggle_mute(t_eos_engine *engine, uint8_t part) {

    t_eos_scene *scene;

    if ((engine == NULL) || (engine->pattern == NULL)) {
        return;
    }

    scene = &engine->pattern->scene[engine->scenes.target];

    eos_scene_toggle_mute(scene, part);

    eos_seq_set_gate_mask(&engine->seq, eos_scene_gate_mask(&engine->scenes));
}

void eos_engine_set_modwheel(t_eos_engine *engine, uint8_t value) {

    if (engine != NULL) {
        engine->modwheel = value;
    }
}

void eos_engine_set_aftertouch(t_eos_engine *engine, uint8_t value) {

    if (engine != NULL) {
        engine->aftertouch = value;
    }
}

uint16_t eos_engine_param(const t_eos_engine *engine, uint8_t part,
                          uint16_t param) {

    return _effective(engine, part, param);
}

uint8_t eos_engine_gain(const t_eos_engine *engine, uint8_t part) {

    if ((engine == NULL) || (part >= EOS_PART_COUNT)) {
        return 0;
    }

    return engine->scene_gain[part];
}

void eos_engine_send_all(t_eos_engine *engine) {

    uint8_t part;

    if (engine == NULL) {
        return;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        memset(engine->cache_valid[part], 0,
               sizeof(engine->cache_valid[part]));

        _flush_part(engine, part);
    }

    memset(engine->master_valid, 0, sizeof(engine->master_valid));
    _flush_master(engine);
    _flush_gains(engine);
}

/*----- Static function implementations ------------------------------*/

static void _seq_event(void *user, uint8_t part, uint8_t step,
                       const t_eos_step *data, uint32_t duration_us,
                       uint8_t instance, uint8_t instances) {

    t_eos_engine *engine = (t_eos_engine *)user;
    int16_t slot;
    uint32_t off_ms;

    (void)instances;

    if ((engine == NULL) || (data == NULL) || (part >= EOS_PART_COUNT)) {
        return;
    }

    if (instance == 0) {
        _apply_locks(engine, part, data);
    }

    engine->last_step[part] = step;

    if ((data->note <= 127) && (data->note != EOS_NO_NOTE)) {

        off_ms = engine->now_ms + (duration_us / 1000u);

        if (off_ms <= engine->now_ms) {
            off_ms = engine->now_ms + 1;
        }

        if ((data->flags & EOS_STEP_TIE) != 0) {

            /* A tie sustains the sounding note instead of retriggering. */
            uint8_t i;

            for (i = 0; i < EOS_VOICE_COUNT; i++) {

                t_eos_voice *voice = &engine->voices.voice[i];

                if ((voice->state == EOS_VOICE_ACTIVE) &&
                    (voice->part == part)) {
                    eos_voice_set_off(&engine->voices, i, off_ms);
                }
            }

        } else if ((data->flags & EOS_STEP_ACTIVE) != 0) {

            slot = eos_voice_alloc(&engine->voices, part, data->note,
                                   data->vel, engine->now_ms);

            if (slot >= 0) {

                eos_voice_set_off(&engine->voices, (uint8_t)slot, off_ms);

                engine->last_note[part] = data->note;
                engine->last_vel[part] = data->vel;
                engine->note_on_ms[part] = engine->now_ms;

                if (engine->sink.part_note) {
                    engine->sink.part_note(engine->sink.ctx, part, data->note,
                                           data->vel, true);
                }
            }
        }
    }

    _flush_part(engine, part);
}

static void _control(t_eos_engine *engine) {

    uint8_t part;

    if (engine == NULL) {
        return;
    }

    _sync_config(engine);

    for (part = 0; part < EOS_PART_COUNT; part++) {
        _update_sources(engine, part);
        _flush_part(engine, part);
    }

    _flush_master(engine);
}

static void _sync_config(t_eos_engine *engine) {

    uint8_t part;

    if ((engine == NULL) || (engine->pattern == NULL)) {
        return;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        const t_eos_part_patch *patch = &engine->pattern->part[part];
        uint8_t mode = (uint8_t)patch->p[EOS_P_VOICE_MODE];
        uint8_t cap = (uint8_t)patch->p[EOS_P_VOICE_CAP];

        if (mode > EOS_VOICE_LEGATO) {
            mode = EOS_VOICE_POLY;
        }

        if (cap < 1) {
            cap = 1;
        }

        eos_voice_set_part(&engine->voices, part, mode, cap);
        eos_voice_set_priority(&engine->voices, part, (uint8_t)(15 - part));
    }
}

static int32_t _mod_offset(const t_eos_engine *engine, uint8_t part,
                           uint16_t param) {

    if ((engine == NULL) || (engine->pattern == NULL)) {
        return 0;
    }

    return eos_mod_sum(&engine->pattern->part[part].mod,
                       engine->source[part], (uint8_t)param);
}

static uint16_t _effective(const t_eos_engine *engine, uint8_t part,
                           uint16_t param) {

    int32_t value;

    if ((engine == NULL) || (engine->pattern == NULL) ||
        (part >= EOS_PART_COUNT) || (param >= EOS_PART_PARAM_COUNT)) {
        return 0;
    }

    if (engine->lock_active[part][param]) {
        return engine->lock_value[part][param];
    }

    value = (int32_t)engine->pattern->part[part].p[param] +
            _mod_offset(engine, part, param);

    return eos_param_clamp(param, value);
}

static void _flush_part(t_eos_engine *engine, uint8_t part) {

    uint16_t param;

    if ((engine == NULL) || (engine->pattern == NULL) ||
        (part >= EOS_PART_COUNT)) {
        return;
    }

    for (param = 0; param < EOS_PART_PARAM_COUNT; param++) {

        uint16_t value = _effective(engine, part, param);

        if (param == EOS_P_AMP_LEVEL) {
            value = (uint16_t)(((uint32_t)value *
                                (uint32_t)engine->scene_gain[part]) /
                               255u);
        }

        if ((engine->cache_valid[part][param]) &&
            (engine->cache[part][param] == value)) {
            continue;
        }

        engine->cache[part][param] = value;
        engine->cache_valid[part][param] = true;

        if (engine->sink.part_param) {
            engine->sink.part_param(engine->sink.ctx, part, param, value);
        }
    }
}

static void _flush_master(t_eos_engine *engine) {

    uint8_t i;

    if ((engine == NULL) || (engine->pattern == NULL)) {
        return;
    }

    for (i = 0; i < EOS_MASTER_PARAM_COUNT; i++) {

        uint16_t value = engine->pattern->master[i];

        if ((engine->master_valid[i]) && (engine->master_cache[i] == value)) {
            continue;
        }

        engine->master_cache[i] = value;
        engine->master_valid[i] = true;

        if (engine->sink.master_param) {
            engine->sink.master_param(engine->sink.ctx, i, value);
        }
    }
}

static void _flush_gains(t_eos_engine *engine) {

    uint8_t part;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        uint8_t gain = eos_scene_gain(&engine->scenes, part);

        if (gain == engine->scene_gain[part]) {
            continue;
        }

        engine->scene_gain[part] = gain;

        /* Force the amplitude through so the ramp is audible. */
        engine->cache_valid[part][EOS_P_AMP_LEVEL] = false;
        _flush_part(engine, part);
    }
}

static void _apply_locks(t_eos_engine *engine, uint8_t part,
                         const t_eos_step *step) {

    uint8_t i;

    _clear_locks(engine, part);

    for (i = 0; i < step->lock_count; i++) {

        uint8_t param = step->locks[i].param;

        if (param >= EOS_PART_PARAM_COUNT) {
            continue;
        }

        engine->lock_active[part][param] = true;
        engine->lock_value[part][param] = eos_param_clamp(
            param, step->locks[i].value);
    }
}

static void _clear_locks(t_eos_engine *engine, uint8_t part) {

    memset(engine->lock_active[part], 0,
           sizeof(engine->lock_active[part]));
}

static void _update_sources(t_eos_engine *engine, uint8_t part) {

    const t_eos_part_patch *patch = &engine->pattern->part[part];
    int16_t *sources = engine->source[part];

    _lfo_tick(engine, part, 0);
    _lfo_tick(engine, part, 1);

    sources[EOS_SRC_LFO1] =
        _lfo_value((uint8_t)patch->p[EOS_P_LFO1_TYPE],
                   engine->lfo_phase[part][0], engine->lfo_random[part][0]);

    sources[EOS_SRC_LFO2] =
        _lfo_value((uint8_t)patch->p[EOS_P_LFO2_TYPE],
                   engine->lfo_phase[part][1], engine->lfo_random[part][1]);

    sources[EOS_SRC_AMP_ENV] =
        _env_value(engine->now_ms, engine->note_on_ms[part],
                   engine->note_off_ms[part], engine->gated[part],
                   patch->p[EOS_P_AMP_ATTACK], patch->p[EOS_P_AMP_DECAY],
                   patch->p[EOS_P_AMP_SUSTAIN], patch->p[EOS_P_AMP_RELEASE]);

    sources[EOS_SRC_FILTER_ENV] = _env_value(
        engine->now_ms, engine->note_on_ms[part], engine->note_off_ms[part],
        engine->gated[part], patch->p[EOS_P_FILTER_ATTACK],
        patch->p[EOS_P_FILTER_DECAY], patch->p[EOS_P_FILTER_SUSTAIN],
        patch->p[EOS_P_FILTER_RELEASE]);

    sources[EOS_SRC_PITCH_ENV] = _env_value(
        engine->now_ms, engine->note_on_ms[part], engine->note_off_ms[part],
        engine->gated[part], patch->p[EOS_P_PITCH_ATTACK],
        patch->p[EOS_P_PITCH_DECAY], 0, 300);

    sources[EOS_SRC_VELOCITY] = (int16_t)((engine->last_vel[part] * 1024) / 127);

    {
        int16_t key = (int16_t)(((int16_t)engine->last_note[part] - 60) * 17);

        if (key > 1024) {
            key = 1024;
        }

        if (key < -1024) {
            key = -1024;
        }

        sources[EOS_SRC_KEYTRACK] = key;
    }

    sources[EOS_SRC_MODWHEEL] = (int16_t)((engine->modwheel * 1024) / 127);
    sources[EOS_SRC_AFTERTOUCH] =
        (int16_t)((engine->aftertouch * 1024) / 127);

    {
        const t_eos_part_pattern *track = &engine->pattern->pattern[part];
        uint8_t length = track->length;

        /* The same step the playhead triggers, so reverse and random play
         * modes sweep the value the way they walk the pattern. */
        uint8_t step = eos_playhead_step_index(engine->seq.global_step, length,
                                               track->play_mode, part);

        sources[EOS_SRC_STEP_VALUE] =
            eos_mod_step_value_source(step, length);

        sources[EOS_SRC_STEP_RANDOM] =
            (int16_t)(((step * 2654435761u) >> 20) & 0x7ff) - 1024;
    }
}

static void _update_gates(t_eos_engine *engine) {

    uint8_t part;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        bool gated = eos_voice_part_count(&engine->voices, part) > 0;

        if (gated && !engine->gated[part]) {
            engine->note_on_ms[part] = engine->now_ms;
        }

        if (!gated && engine->gated[part]) {
            engine->note_off_ms[part] = engine->now_ms;
        }

        engine->gated[part] = gated;
    }
}

static void _release_due(t_eos_engine *engine) {

    uint8_t i;

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        t_eos_voice *voice = &engine->voices.voice[i];

        if (voice->state != EOS_VOICE_ACTIVE) {
            continue;
        }

        if (voice->off_ms == 0xffffffffu) {
            continue;
        }

        if (voice->off_ms > engine->now_ms) {
            continue;
        }

        if (engine->sink.part_note) {
            engine->sink.part_note(engine->sink.ctx, voice->part, voice->note,
                                   0, false);
        }

        eos_voice_release_slot(&engine->voices, i);
    }
}

static void _lfo_tick(t_eos_engine *engine, uint8_t part, uint8_t index) {

    const t_eos_part_patch *patch = &engine->pattern->part[part];
    uint16_t rate;
    uint32_t millihz;
    uint32_t increment;
    uint32_t phase;

    rate = (index == 0) ? patch->p[EOS_P_LFO1_RATE] : patch->p[EOS_P_LFO2_RATE];
    rate = eos_param_clamp((index == 0) ? EOS_P_LFO1_RATE : EOS_P_LFO2_RATE,
                           rate);

    millihz = EOS_LFO_MIN_MILLIHZ +
              ((uint32_t)rate * (uint32_t)rate * 20000u) / (1023u * 1023u);

    /* Phase increment for one control tick, 32 bit phase accumulator. */
    increment = (uint32_t)(((uint64_t)millihz << 32) /
                           (1000u * (1000000u / EOS_CONTROL_INTERVAL_US)));

    phase = engine->lfo_phase[part][index];
    phase += increment;

    if ((phase < engine->lfo_phase[part][index]) ||
        ((phase >> 24) != (engine->lfo_phase[part][index] >> 24))) {

        /* Wrapped: draw new randomness for the stepped shapes. */
        if ((engine->seq.global_step != engine->lfo_random_step[part][index]) ||
            (engine->lfo_random_step[part][index] == 0)) {
            engine->lfo_random[part][index] = _rand_bipolar(engine);
            engine->lfo_random_step[part][index] = engine->seq.global_step + 1;
        }
    }

    engine->lfo_phase[part][index] = phase;
}

static int16_t _lfo_value(uint8_t type, uint32_t phase, int16_t random) {

    uint16_t index;
    uint16_t position;

    switch (type) {

    case EOS_LFO_SINE:
        position = (uint16_t)(phase >> 26); /* 0..63 */
        return g_sine[position];

    case EOS_LFO_TRIANGLE: {
        int32_t ramp = (int32_t)((phase >> 22) & 0x3ff);

        if (ramp < 512) {
            return (int16_t)((ramp * 4) - 1024);
        }

        return (int16_t)(3072 - (ramp * 4));
    }

    case EOS_LFO_SAW:
        return (int16_t)(((phase >> 22) & 0x3ff) * 2 - 1024);

    case EOS_LFO_SQUARE:
        return (phase < 0x80000000u) ? 1024 : -1024;

    case EOS_LFO_RANDOM:
        return random;

    case EOS_LFO_SAMPLE_HOLD:
        return (int16_t)((random / 128) * 128);

    default:
        index = 0;
        (void)index;
        return 0;
    }
}

static int16_t _env_value(uint32_t now, uint32_t on, uint32_t off, bool gated,
                          uint16_t attack, uint16_t decay, uint16_t sustain,
                          uint16_t release) {

    uint32_t elapsed;
    uint32_t attack_ms;
    uint32_t decay_ms;
    uint32_t release_ms;
    int32_t level;

    attack_ms = _env_ms(attack);
    decay_ms = _env_ms(decay);
    release_ms = _env_ms(release);

    if (attack_ms == 0) {
        attack_ms = 1;
    }

    if (decay_ms == 0) {
        decay_ms = 1;
    }

    if (release_ms == 0) {
        release_ms = 1;
    }

    if (gated) {

        elapsed = now - on;

        if (elapsed < attack_ms) {
            return (int16_t)((elapsed * 1024u) / attack_ms);
        }

        elapsed -= attack_ms;

        if (elapsed < decay_ms) {
            level = 1024 -
                    (((1024 - (int32_t)sustain) * (int32_t)elapsed) /
                     (int32_t)decay_ms);
            return (int16_t)level;
        }

        return (int16_t)sustain;
    }

    elapsed = now - off;

    if (elapsed >= release_ms) {
        return 0;
    }

    level = ((int32_t)sustain * (int32_t)(release_ms - elapsed)) /
            (int32_t)release_ms;

    return (int16_t)level;
}

static uint16_t _env_ms(uint16_t value) {

    if (value == 0) {
        return 0;
    }

    return (uint16_t)(((uint32_t)value * (uint32_t)value * EOS_ENV_MAX_MS) /
                      (1023u * 1023u));
}

static int16_t _rand_bipolar(t_eos_engine *engine) {

    uint32_t value = eos_seq_rng(&engine->seq);

    return (int16_t)(((value >> 12) & 0x7ff) - 1024);
}

static void _song_tick(t_eos_engine *engine) {

    uint32_t bar;
    uint8_t entry;
    uint8_t next;

    if ((engine == NULL) || (engine->pattern == NULL) ||
        (!engine->seq.playing) || (engine->pattern->chain_active == 0) ||
        (engine->pattern->chain_length == 0)) {
        return;
    }

    bar = eos_seq_bar(&engine->seq);

    if (bar == engine->song_last_bar) {
        return;
    }

    engine->song_last_bar = bar;
    engine->song_bars++;

    entry = (uint8_t)(engine->song_index % engine->pattern->chain_length);
    next = engine->pattern->chain[entry].pattern;

    if (engine->song_bars >= engine->pattern->chain[entry].bars) {

        engine->song_bars = 0;
        engine->song_index =
            (uint8_t)((entry + 1) % engine->pattern->chain_length);

        if (engine->sink.pattern_request) {
            engine->sink.pattern_request(engine->sink.ctx, next);
        }
    }
}

/*----- End of file --------------------------------------------------*/
