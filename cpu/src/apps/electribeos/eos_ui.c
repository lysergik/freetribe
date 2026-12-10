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

----------------------------------------------------------------------*/

/**
 * @file    eos_ui.c
 *
 * @brief   One place where a press becomes an edit.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_playhead.h"
#include "eos_scene.h"
#include "eos_seq.h"
#include "eos_storage.h"
#include "eos_ui.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_TAP_TIMEOUT_MS 2000u    ///< Longer than this starts a new run.
#define EOS_TAP_MIN_INTERVAL_MS 200u ///< 300 BPM.
#define EOS_TAP_MAX_INTERVAL_MS 3000u ///< 20 BPM.
#define EOS_TAP_MAX_SPAN 4u         ///< Intervals averaged per run.
#define EOS_TAP_MIN_BPM 20u
#define EOS_TAP_MAX_BPM 300u
#define EOS_RECORD_NONE 0xffu

/*----- Static function prototypes -----------------------------------*/

static uint8_t _clamp_part(int16_t part);
static uint8_t _layer_button(uint8_t layer);

/*----- Static variable definitions ----------------------------------*/

/*
 * The pads type a name: three pages of sixteen characters, picked with the
 * three bar keys. Uppercase only, with the punctuation a scene name needs.
 */
static const char g_name_chars[EOS_NAME_PAGES][EOS_PAD_COUNT] = {
    {' ', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
     'N', 'O'},
    {'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '0', '1', '2',
     '3', '4'},
    {'5', '6', '7', '8', '9', '-', '_', '.', '!', '?', '/', '+', '*', '(',
     ')', '#'},
};

/*
 * The eleven knobs in panel order, one row per part page. Six pages hold
 * every part parameter, so nothing needs a menu: sound, oscillator one,
 * oscillator two and three, the envelopes, modulation, then the sampler.
 * The last knob is the part level on every page.
 */
static const uint16_t g_knob_param[EOS_PART_PAGES][11] = {
    {
        EOS_P_PAN,             EOS_P_GLIDE,
        EOS_P_VOICE_MODE,      EOS_P_VOICE_CAP,
        EOS_P_FILTER_TYPE,     EOS_P_CUTOFF,
        EOS_P_RESONANCE,       EOS_P_DRIVE,
        EOS_P_KEYTRACK,        EOS_P_FILTER_EG_AMOUNT,
        EOS_P_AMP_LEVEL,
    },
    {
        EOS_P_OSC1_TYPE,       EOS_P_OSC1_LEVEL,
        EOS_P_OSC1_PITCH,      EOS_P_OSC1_DETUNE,
        EOS_P_OSC1_SHAPE,      EOS_P_OSC1_FM_RATIO,
        EOS_P_OSC1_FM_DEPTH,   EOS_P_OSC1_PHASE,
        EOS_P_OSC2_TYPE,       EOS_P_OSC2_LEVEL,
        EOS_P_AMP_LEVEL,
    },
    {
        EOS_P_OSC2_PITCH,      EOS_P_OSC2_DETUNE,
        EOS_P_OSC2_SHAPE,      EOS_P_OSC2_FM_RATIO,
        EOS_P_OSC2_FM_DEPTH,   EOS_P_OSC3_TYPE,
        EOS_P_OSC3_LEVEL,      EOS_P_OSC3_PITCH,
        EOS_P_OSC3_DETUNE,     EOS_P_OSC3_MODE,
        EOS_P_AMP_LEVEL,
    },
    {
        EOS_P_AMP_ATTACK,      EOS_P_AMP_DECAY,
        EOS_P_AMP_SUSTAIN,     EOS_P_AMP_RELEASE,
        EOS_P_FILTER_ATTACK,   EOS_P_FILTER_DECAY,
        EOS_P_FILTER_SUSTAIN,  EOS_P_FILTER_RELEASE,
        EOS_P_PITCH_ATTACK,    EOS_P_PITCH_DECAY,
        EOS_P_AMP_LEVEL,
    },
    {
        EOS_P_PITCH_DEPTH,     EOS_P_AMP_VELOCITY,
        EOS_P_LFO1_TYPE,       EOS_P_LFO1_RATE,
        EOS_P_LFO1_DEPTH,      EOS_P_LFO2_TYPE,
        EOS_P_LFO2_RATE,       EOS_P_LFO2_DEPTH,
        EOS_P_IFX_TYPE,        EOS_P_IFX_MIX,
        EOS_P_AMP_LEVEL,
    },
    {
        EOS_P_SAMPLE_SLOT,     EOS_P_SAMPLE_START,
        EOS_P_SAMPLE_END,      EOS_P_SAMPLE_LOOP,
        EOS_P_SAMPLE_TUNE,     EOS_P_IFX_A,
        EOS_P_IFX_B,           EOS_P_IFX_C,
        EOS_P_MFX_SEND,        0xffffu,
        EOS_P_AMP_LEVEL,
    },
};

/*----- Extern function implementations ------------------------------*/

void eos_ui_init(t_eos_ui *ui) {

    if (ui == 0) {
        return;
    }

    memset(ui, 0, sizeof(*ui));
    ui->layer = EOS_LAYER_PERFORM;
    ui->page = 0;
    ui->scene = 0;
}

uint8_t eos_ui_step_of(const t_eos_ui *ui, uint8_t pad) {

    if ((ui == 0) || (pad >= EOS_PAD_COUNT)) {
        return 0xff;
    }

    if (ui->page >= EOS_PAGE_COUNT) {
        return pad;
    }

    return (uint8_t)((ui->page * EOS_PAD_COUNT) + pad);
}

/**
 * @brief   Storage slot under the browser: 16 pages of 16 pads.
 */
uint8_t eos_ui_slot_of(const t_eos_ui *ui) {

    uint32_t slot;

    if (ui == 0) {
        return 0;
    }

    slot = ((uint32_t)(ui->browse_page & 0x0fu) * EOS_PAD_COUNT) +
           (ui->browse_slot & 0x0fu);

    if (slot >= EOS_STORAGE_PATTERN_SLOTS) {
        slot = EOS_STORAGE_PATTERN_SLOTS - 1;
    }

    return (uint8_t)slot;
}

/**
 * @brief   Sample slot under the sample list: 4 pages of 16 pads.
 */
uint8_t eos_ui_sample_slot_of(const t_eos_ui *ui) {

    uint32_t slot;

    if (ui == 0) {
        return 0;
    }

    slot = ((uint32_t)(ui->sample_page & 0x03u) * EOS_PAD_COUNT) +
           (ui->sample_slot & 0x0fu);

    if (slot >= EOS_SAMPLE_REGISTRY_SLOTS) {
        slot = EOS_SAMPLE_REGISTRY_SLOTS - 1u;
    }

    return (uint8_t)slot;
}

/**
 * @brief   Chromatic note for a pad: C4 upwards, sixteen pads to a page.
 */
uint8_t eos_ui_note_of(uint8_t pad) {

    if (pad >= EOS_PAD_COUNT) {
        return 0;
    }

    return (uint8_t)(48u + pad);
}

uint16_t eos_ui_knob_param_for(uint8_t page, uint8_t knob) {

    if ((page >= EOS_PART_PAGES) || (knob >= 11u)) {
        return 0xffffu;
    }

    return g_knob_param[page][knob];
}

uint16_t eos_ui_knob_param(uint8_t knob) {

    return eos_ui_knob_param_for(0, knob);
}

static bool _chain_append(t_eos_pattern *pattern, uint8_t slot) {

    if ((pattern == 0) || (pattern->chain_length >= EOS_CHAIN_MAX)) {
        return false;
    }

    pattern->chain[pattern->chain_length].pattern = slot;
    pattern->chain[pattern->chain_length].bars = 1;
    pattern->chain_length++;
    pattern->chain_active = 1;

    return true;
}

static void _chain_clear(t_eos_pattern *pattern) {

    if (pattern == 0) {
        return;
    }

    pattern->chain_length = 0;
    pattern->chain_active = 0;
}

bool eos_ui_chain_toggle(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) ||
        (ui->layer != EOS_LAYER_PATTERN)) {
        return false;
    }

    pattern->chain_active = pattern->chain_active ? 0 : 1;

    return true;
}

bool eos_ui_chain_clear(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) ||
        (ui->layer != EOS_LAYER_PATTERN)) {
        return false;
    }

    _chain_clear(pattern);

    return true;
}

bool eos_ui_lock_knob(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t knob,
                      uint16_t value) {

    t_eos_part_pattern *part;
    t_eos_step *step;
    uint16_t param;
    uint8_t i;

    if ((ui == 0) || (pattern == 0) || (!ui->lock_focus) ||
        (ui->layer != EOS_LAYER_SEQUENCER) || (ui->lock_step >= EOS_MAX_STEPS)) {
        return false;
    }

    param = eos_ui_knob_param_for(ui->part_page, knob);

    if ((param == 0xffffu) || (param >= EOS_PART_PARAM_COUNT)) {
        return false;
    }

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    part = &pattern->pattern[ui->part];
    step = &part->steps[ui->lock_step];

    for (i = 0; i < step->lock_count && i < EOS_STEP_LOCK_COUNT; i++) {

        if (step->locks[i].param == (uint8_t)param) {
            step->locks[i].value = value;
            return true;
        }
    }

    if (step->lock_count >= EOS_STEP_LOCK_COUNT) {
        return false;
    }

    step->locks[step->lock_count].param = (uint8_t)param;
    step->locks[step->lock_count].value = value;
    step->lock_count++;

    /* A lock on a rest would never sound, so the step starts firing. */
    if ((step->flags & EOS_STEP_ACTIVE) == 0) {
        step->flags |= EOS_STEP_ACTIVE;
        step->note = 60;
        step->vel = 100;
        step->gate = 200;
        step->prob = EOS_PROB_ALWAYS;
        step->ratchet = 1;
    }

    if (part->length < (uint8_t)(ui->lock_step + 1u)) {
        part->length = (uint8_t)(ui->lock_step + 1u);
    }

    return true;
}

bool eos_ui_perform_knob(t_eos_ui *ui, uint8_t knob, uint8_t value) {

    if ((ui == NULL) || (!ui->perform_mod) || (knob > 1u)) {
        return false;
    }

    /* 0..255 from the panel, 0..127 on the wire. */
    if (knob == 0u) {
        ui->modwheel = (uint8_t)(value >> 1);
    } else {
        ui->aftertouch = (uint8_t)(value >> 1);
    }

    return true;
}

bool eos_ui_copy_part(t_eos_ui *ui, const t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0)) {
        return false;
    }

    ui->part_clip = pattern->part[ui->part];
    ui->part_clip_valid = true;

    return true;
}

bool eos_ui_paste_part(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (!ui->part_clip_valid)) {
        return false;
    }

    pattern->part[ui->part] = ui->part_clip;

    return true;
}

bool eos_ui_copy_scene(t_eos_ui *ui, const t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (ui->scene >= EOS_SCENE_COUNT)) {
        return false;
    }

    ui->scene_clip = pattern->scene[ui->scene];
    ui->scene_clip_valid = true;

    return true;
}

bool eos_ui_paste_scene(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (!ui->scene_clip_valid) ||
        (ui->scene >= EOS_SCENE_COUNT)) {
        return false;
    }

    pattern->scene[ui->scene] = ui->scene_clip;

    return true;
}

/** The scene being renamed, or NULL unless the editor is open on one. */
static t_eos_scene *_name_scene(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (!ui->name_edit) ||
        (ui->scene >= EOS_SCENE_COUNT)) {
        return 0;
    }

    return &pattern->scene[ui->scene];
}

char eos_ui_name_char(uint8_t page, uint8_t pad) {

    if ((page >= EOS_NAME_PAGES) || (pad >= EOS_PAD_COUNT)) {
        return 0;
    }

    return g_name_chars[page][pad];
}

bool eos_ui_name_begin(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (ui->scene >= EOS_SCENE_COUNT)) {
        return false;
    }

    ui->name_backup = pattern->scene[ui->scene];
    pattern->scene[ui->scene].name[0] = '\0';
    ui->name_edit = true;
    ui->name_page = 0;
    ui->name_pos = 0;

    return true;
}

bool eos_ui_name_finish(t_eos_ui *ui, t_eos_pattern *pattern, bool keep) {

    t_eos_scene *scene = _name_scene(ui, pattern);

    if (scene == 0) {
        return false;
    }

    if (keep) {
        scene->name[EOS_SCENE_NAME_LEN - 1] = '\0';
    } else {
        *scene = ui->name_backup;
    }

    ui->name_edit = false;

    return true;
}

bool eos_ui_name_pad(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t pad) {

    t_eos_scene *scene = _name_scene(ui, pattern);

    /* One character is kept for the terminator. */
    if ((scene == 0) || (pad >= EOS_PAD_COUNT) ||
        (ui->name_pos >= (EOS_SCENE_NAME_LEN - 1u))) {
        return false;
    }

    scene->name[ui->name_pos] = g_name_chars[ui->name_page][pad];
    ui->name_pos++;
    scene->name[ui->name_pos] = '\0';

    return true;
}

bool eos_ui_name_backspace(t_eos_ui *ui, t_eos_pattern *pattern) {

    t_eos_scene *scene = _name_scene(ui, pattern);

    if ((scene == 0) || (ui->name_pos == 0)) {
        return false;
    }

    ui->name_pos--;
    scene->name[ui->name_pos] = '\0';

    return true;
}

void eos_ui_name_cycle_page(t_eos_ui *ui, int8_t delta) {

    int16_t page;

    if ((ui == 0) || (!ui->name_edit && !ui->pattern_name_edit)) {
        return;
    }

    page = (int16_t)ui->name_page + delta;

    while (page < 0) {
        page = (int16_t)(page + EOS_NAME_PAGES);
    }

    ui->name_page = (uint8_t)(page % EOS_NAME_PAGES);
}

bool eos_ui_naming(const t_eos_ui *ui) {

    return (ui != 0) && (ui->name_edit || ui->pattern_name_edit);
}

bool eos_ui_pattern_name_begin(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0)) {
        return false;
    }

    memcpy(ui->pattern_name_backup, pattern->name, EOS_PATTERN_NAME_LEN);
    pattern->name[0] = '\0';
    ui->pattern_name_edit = true;
    ui->name_page = 0;
    ui->name_pos = 0;

    return true;
}

bool eos_ui_pattern_name_finish(t_eos_ui *ui, t_eos_pattern *pattern,
                                bool keep) {

    if ((ui == 0) || (pattern == 0) || (!ui->pattern_name_edit)) {
        return false;
    }

    if (keep) {
        pattern->name[EOS_PATTERN_NAME_LEN - 1] = '\0';
    } else {
        memcpy(pattern->name, ui->pattern_name_backup, EOS_PATTERN_NAME_LEN);
    }

    ui->pattern_name_edit = false;

    return keep;
}

bool eos_ui_pattern_name_pad(t_eos_ui *ui, t_eos_pattern *pattern,
                             uint8_t pad) {

    char c;

    /* One character is kept for the terminator. */
    if ((ui == 0) || (pattern == 0) || (!ui->pattern_name_edit) ||
        (pad >= EOS_PAD_COUNT) ||
        (ui->name_pos >= (EOS_PATTERN_NAME_LEN - 1u))) {
        return false;
    }

    c = eos_ui_name_char(ui->name_page, pad);

    if (c == 0) {
        return false;
    }

    pattern->name[ui->name_pos] = c;
    ui->name_pos++;
    pattern->name[ui->name_pos] = '\0';

    return true;
}

bool eos_ui_pattern_name_backspace(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (!ui->pattern_name_edit) ||
        (ui->name_pos == 0)) {
        return false;
    }

    ui->name_pos--;
    pattern->name[ui->name_pos] = '\0';

    return true;
}

uint16_t eos_ui_tap_tempo(t_eos_ui *ui, uint32_t now_ms) {

    uint32_t interval;
    uint32_t bpm;

    if (ui == NULL) {
        return 0;
    }

    /* The first tap after a pause only starts a run. */
    if (ui->tap_count == 0u) {
        ui->tap_ms = now_ms;
        ui->tap_sum_ms = 0;
        ui->tap_count = 1u;
        return 0;
    }

    interval = now_ms - ui->tap_ms;

    /* A double hit or a press held across the debounce keeps the run going
     * from the previous tap, so a stray edge does not reset the tempo. */
    if (interval < EOS_TAP_MIN_INTERVAL_MS) {
        return 0;
    }

    if (interval > EOS_TAP_MAX_INTERVAL_MS) {
        ui->tap_ms = now_ms;
        ui->tap_sum_ms = 0;
        ui->tap_count = 1u;
        return 0;
    }

    ui->tap_ms = now_ms;

    /* Keep the average over a moving window of the last few intervals. */
    if (ui->tap_count > EOS_TAP_MAX_SPAN) {
        ui->tap_count = 1u;
        ui->tap_sum_ms = 0;
    }

    ui->tap_sum_ms = (uint16_t)(ui->tap_sum_ms + interval);
    ui->tap_count++;

    if (ui->tap_sum_ms == 0u) {
        return 0;
    }

    /* Milliseconds per beat, rounded to the nearest whole BPM. */
    bpm = ((60000ul * (ui->tap_count - 1u)) + (ui->tap_sum_ms / 2u)) /
          ui->tap_sum_ms;

    if (bpm < EOS_TAP_MIN_BPM) {
        bpm = EOS_TAP_MIN_BPM;
    }

    if (bpm > EOS_TAP_MAX_BPM) {
        bpm = EOS_TAP_MAX_BPM;
    }

    return (uint16_t)bpm;
}

bool eos_ui_master_knob(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t knob,
                        uint16_t value) {

    if ((ui == 0) || (pattern == 0) || (!ui->master_edit) || (knob > 3u)) {
        return false;
    }

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    pattern->master[EOS_M_FX_MIX + knob] = value;

    return true;
}

bool eos_ui_clear_lock(t_eos_ui *ui, t_eos_pattern *pattern) {

    t_eos_step *step;

    if ((ui == 0) || (pattern == 0) || (!ui->lock_focus) ||
        (ui->layer != EOS_LAYER_SEQUENCER) || (ui->lock_step >= EOS_MAX_STEPS)) {
        return false;
    }

    step = &pattern->pattern[ui->part].steps[ui->lock_step];

    if (step->lock_count == 0) {
        return false;
    }

    step->lock_count = 0;

    return true;
}

static t_eos_step *_focused_step(t_eos_ui *ui, t_eos_pattern *pattern) {

    if ((ui == 0) || (pattern == 0) || (!ui->lock_focus) ||
        (ui->layer != EOS_LAYER_SEQUENCER) || (ui->lock_step >= EOS_MAX_STEPS)) {
        return 0;
    }

    return &pattern->pattern[ui->part].steps[ui->lock_step];
}

bool eos_ui_lock_copy(t_eos_ui *ui, const t_eos_pattern *pattern) {

    const t_eos_step *step;
    uint8_t i;

    if ((ui == 0) || (pattern == 0) || (!ui->lock_focus) ||
        (ui->layer != EOS_LAYER_SEQUENCER) || (ui->lock_step >= EOS_MAX_STEPS)) {
        return false;
    }

    step = &pattern->pattern[ui->part].steps[ui->lock_step];

    ui->lock_clip_count = 0;

    for (i = 0; i < step->lock_count && i < EOS_STEP_LOCK_COUNT; i++) {
        ui->lock_clip[i] = step->locks[i];
        ui->lock_clip_count = (uint8_t)(i + 1u);
    }

    return ui->lock_clip_count != 0;
}

bool eos_ui_lock_paste(t_eos_ui *ui, t_eos_pattern *pattern) {

    t_eos_step *step;
    uint8_t i;

    step = _focused_step(ui, pattern);

    if ((step == 0) || (ui->lock_clip_count == 0)) {
        return false;
    }

    step->lock_count = 0;

    for (i = 0; i < ui->lock_clip_count; i++) {
        step->locks[i] = ui->lock_clip[i];
    }

    step->lock_count = ui->lock_clip_count;

    return true;
}

bool eos_ui_button(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t index,
                   bool state) {

    if (ui == 0) {
        return false;
    }

    if (index == EOS_BTN_SHIFT) {
        ui->shift = state;
        return false;
    }

    if (!state) {
        return false;
    }

    /* While a name editor is open the keys mean text, not transport. */
    if (ui->name_edit || ui->pattern_name_edit) {

        bool pattern_name = ui->pattern_name_edit;

        switch (index) {

        case EOS_BTN_ENTER:
            return pattern_name
                       ? eos_ui_pattern_name_finish(ui, pattern, true)
                       : eos_ui_name_finish(ui, pattern, true);

        case EOS_BTN_EXIT:

            if (pattern_name) {
                (void)eos_ui_pattern_name_finish(ui, pattern, false);
                return false;
            }

            return eos_ui_name_finish(ui, pattern, false);

        case EOS_BTN_PART_ERASE:
            return pattern_name
                       ? eos_ui_pattern_name_backspace(ui, pattern)
                       : eos_ui_name_backspace(ui, pattern);

        case EOS_BTN_LEFT:
            eos_ui_name_cycle_page(ui, -1);
            return false;

        case EOS_BTN_RIGHT:
            eos_ui_name_cycle_page(ui, 1);
            return false;

        case EOS_BTN_BAR_0:
        case EOS_BTN_BAR_1:
        case EOS_BTN_BAR_2:
        case EOS_BTN_BAR_3:
            ui->name_page = (uint8_t)(index - EOS_BTN_BAR_0);
            if (ui->name_page >= EOS_NAME_PAGES) {
                ui->name_page = EOS_NAME_PAGES - 1u;
            }
            return false;

        default:
            return false;
        }
    }

    switch (index) {

    case EOS_BTN_SEQUENCER:
        ui->layer = (ui->layer == EOS_LAYER_SEQUENCER) ? EOS_LAYER_PERFORM
                                                       : EOS_LAYER_SEQUENCER;
        return false;

    case EOS_BTN_KEYBOARD:
        ui->layer = (ui->layer == EOS_LAYER_PART) ? EOS_LAYER_PERFORM
                                                  : EOS_LAYER_PART;
        return false;

    case EOS_BTN_PATTERN_SET:
        ui->layer = (ui->layer == EOS_LAYER_PATTERN) ? EOS_LAYER_PERFORM
                                                     : EOS_LAYER_PATTERN;
        return false;

    case EOS_BTN_MFX_HOLD:

        /* On a focused sequencer step the key copies the step's locks. */
        if ((ui->layer == EOS_LAYER_SEQUENCER) && ui->lock_focus) {
            if (ui->shift) {
                return eos_ui_lock_paste(ui, pattern);
            }

            (void)eos_ui_lock_copy(ui, pattern);
            return false;
        }

        ui->master_edit = !ui->master_edit;
        return false;

    case EOS_BTN_MFX_SEND:

        /* Steps the master effect through the sixteen models. */
        if (pattern != 0) {
            uint16_t type = pattern->master[EOS_M_FX_TYPE];

            pattern->master[EOS_M_FX_TYPE] =
                (uint16_t)(((uint32_t)type + 1u) % EOS_FX_COUNT);
            return true;
        }
        return false;

    case EOS_BTN_TRIGGER:
        ui->part_page = (uint8_t)((ui->part_page + 1u) % EOS_PART_PAGES);
        return false;

    case EOS_BTN_AMP_EG:

        /* One press reaches the envelopes, the next returns to the sound. */
        ui->part_page = (ui->part_page == EOS_PAGE_ENVELOPES)
                            ? EOS_PAGE_SOUND
                            : EOS_PAGE_ENVELOPES;
        return false;

    case EOS_BTN_LPF:
    case EOS_BTN_HPF:
    case EOS_BTN_BPF:

        /* The three filter keys pick the filter model of the part. */
        if (pattern != 0) {

            uint16_t type = (index == EOS_BTN_HPF)   ? EOS_FILTER_HP
                            : (index == EOS_BTN_BPF) ? EOS_FILTER_BP
                                                     : EOS_FILTER_LP;

            eos_patch_set(&pattern->part[ui->part], EOS_P_FILTER_TYPE, type);
            return true;
        }
        return false;

    case EOS_BTN_IFX_ON:

        /* A single key bypasses the insert effect and brings it back. */
        if (pattern != 0) {

            uint16_t type =
                eos_patch_get(&pattern->part[ui->part], EOS_P_IFX_TYPE);

            eos_patch_set(&pattern->part[ui->part], EOS_P_IFX_TYPE,
                          (type == EOS_FX_NONE) ? EOS_FX_OVERDRIVE
                                                : EOS_FX_NONE);
            return true;
        }
        return false;

    case EOS_BTN_GATE_ARP:
        ui->gate_arp = !ui->gate_arp;
        return false;

    case EOS_BTN_TOUCH_SCALE:

        /* In the sequencer this button switches the pads to fill marking;
         * in performance it hands the first two knobs to the mod wheel and
         * aftertouch. */
        if (ui->layer == EOS_LAYER_SEQUENCER) {
            ui->fill_edit = !ui->fill_edit;
            ui->slide_edit = false;
        } else if (ui->layer == EOS_LAYER_PERFORM) {
            ui->perform_mod = !ui->perform_mod;
        }
        return false;

    case EOS_BTN_MASTER_FX:

        /* In the sequencer this one switches the pads to slide marking. */
        if (ui->layer == EOS_LAYER_SEQUENCER) {
            ui->slide_edit = !ui->slide_edit;
            ui->fill_edit = false;
        }
        return false;

    case EOS_BTN_EXIT:
        ui->layer = EOS_LAYER_PERFORM;
        ui->mute_armed = false;
        ui->perform_mod = false;
        return false;

    case EOS_BTN_ENTER:

        /* With the mute layer armed the pads edit the scene, so ENTER copies
         * the scene and SHIFT + ENTER pastes it. */
        if ((ui->layer == EOS_LAYER_PERFORM) && ui->mute_armed) {
            if (ui->shift) {
                return eos_ui_paste_scene(ui, pattern);
            }

            eos_ui_copy_scene(ui, pattern);
            return false;
        }

        /* In the part layer ENTER copies the part, SHIFT pastes it. A copy
         * changes nothing, so it must not mark the pattern dirty. */
        if ((ui->layer == EOS_LAYER_PART) || (ui->layer == EOS_LAYER_PERFORM)) {
            if (ui->shift) {
                return eos_ui_paste_part(ui, pattern);
            }

            eos_ui_copy_part(ui, pattern);
            return false;
        }
        return false;

    case EOS_BTN_PART_ERASE:

        if (ui->layer == EOS_LAYER_SEQUENCER) {
            return eos_ui_clear_lock(ui, pattern);
        }

        /* SHIFT + PART_ERASE with the mute layer armed renames the scene. */
        if ((ui->layer == EOS_LAYER_PERFORM) && ui->mute_armed && ui->shift &&
            (pattern != 0)) {
            return eos_ui_name_begin(ui, pattern);
        }

        /* PART_ERASE with the mute layer armed clears the scene it edits. */
        if ((ui->layer == EOS_LAYER_PERFORM) && ui->mute_armed &&
            (pattern != 0) && (ui->scene < EOS_SCENE_COUNT)) {
            eos_scene_clear(&pattern->scene[ui->scene]);
            return true;
        }
        return false;

    case EOS_BTN_RECORD:
        ui->recording = !ui->recording;
        return false;

    case EOS_BTN_CHORD:
        ui->chord_latch = !ui->chord_latch;
        return false;

    case EOS_BTN_PART_MUTE:
        ui->mute_armed = !ui->mute_armed;
        return false;

    case EOS_BTN_PART_PREV:
        ui->part = _clamp_part((int16_t)ui->part - 1);
        return false;

    case EOS_BTN_PART_NEXT:
        ui->part = _clamp_part((int16_t)ui->part + 1);
        return false;

    case EOS_BTN_LEFT:
        if (ui->layer == EOS_LAYER_PATTERN) {
            ui->browse_page = (uint8_t)((ui->browse_page + 15u) & 0x0fu);
        }
        return false;

    case EOS_BTN_RIGHT:
        if (ui->layer == EOS_LAYER_PATTERN) {
            ui->browse_page = (uint8_t)((ui->browse_page + 1u) & 0x0fu);
        }
        return false;

    case EOS_BTN_BAR_0:
    case EOS_BTN_BAR_1:
    case EOS_BTN_BAR_2:
    case EOS_BTN_BAR_3: {

        uint8_t bar = (uint8_t)(index - EOS_BTN_BAR_0);

        if (ui->layer == EOS_LAYER_SEQUENCER) {
            /* Eight pages: one press on four bars, two with SHIFT. */
            ui->page = (uint8_t)(bar + (ui->shift ? 4u : 0u));
        } else if (ui->layer == EOS_LAYER_PATTERN) {

            /* SHIFT + bar sets the length of the last chain entry; a plain
             * bar still picks a browser page. */
            if (ui->shift && (pattern != 0) && (pattern->chain_length > 0)) {
                pattern->chain[pattern->chain_length - 1u].bars =
                    (uint8_t)(bar + 1u);
                return true;
            }

            /* The browser reuses the bars for the first eight pages. */
            ui->browse_page = (uint8_t)(bar + (ui->shift ? 4u : 0u));
        } else {
            ui->scene = (uint8_t)((bar + (ui->shift ? 4u : 0u)) %
                                  (uint8_t)EOS_SCENE_COUNT);
        }

        return false;
    }

    default:
        break;
    }

    return false;
}

/**
 * @brief   A pad means the current layer's sixteen things.
 *
 * PERFORM toggles the mute of the part under the pad when the mute layer is
 * armed; SEQUENCER toggles a step, or picks a part when SHIFT is held.
 */
bool eos_ui_pad(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t pad, bool state) {

    t_eos_step *step;

    if ((ui == 0) || (pattern == 0) || (!state) || (pad >= EOS_PAD_COUNT)) {
        return false;
    }

    if (ui->pattern_name_edit) {
        return eos_ui_pattern_name_pad(ui, pattern, pad);
    }

    if (ui->name_edit) {
        return eos_ui_name_pad(ui, pattern, pad);
    }

    switch (ui->layer) {

    case EOS_LAYER_PATTERN:

        /* SHIFT + pad chains the selected slot, a plain pad picks it. */
        if (ui->shift) {
            return _chain_append(pattern, (uint8_t)((ui->browse_page * 16u) +
                                                    pad));
        }

        ui->browse_slot = pad;
        return false;

    case EOS_LAYER_SEQUENCER:

        if (ui->shift) {
            ui->part = pad;
            return false;
        }

        ui->lock_focus = true;
        ui->lock_step = eos_ui_step_of(ui, pad);

        step = &pattern->pattern[ui->part].steps[ui->lock_step];

        if (ui->fill_edit) {

            if (step->flags & EOS_STEP_FILL) {
                step->flags &= (uint8_t)~EOS_STEP_FILL;
            } else {
                step->flags |= EOS_STEP_FILL;
            }

            return true;
        }

        if (ui->slide_edit) {

            if (step->flags & EOS_STEP_SLIDE) {
                step->flags &= (uint8_t)~EOS_STEP_SLIDE;
            } else {
                step->flags |= EOS_STEP_SLIDE;
            }

            return true;
        }

        if (step->flags & EOS_STEP_ACTIVE) {
            step->flags &= (uint8_t)~EOS_STEP_ACTIVE;
        } else {
            step->flags |= EOS_STEP_ACTIVE;
            step->note = 60;
            step->vel = 100;
            step->gate = 200;
            step->prob = EOS_PROB_ALWAYS;
            step->ratchet = 1;

            if (pattern->pattern[ui->part].length <
                (uint8_t)(eos_ui_step_of(ui, pad) + 1)) {
                pattern->pattern[ui->part].length =
                    (uint8_t)(eos_ui_step_of(ui, pad) + 1);
            }
        }

        return true;

    case EOS_LAYER_PERFORM:

        if (ui->mute_armed) {
            if (ui->shift) {
                eos_scene_toggle_solo(&pattern->scene[ui->scene], pad);
            } else {
                eos_scene_toggle_mute(&pattern->scene[ui->scene], pad);
            }
            return true;
        }

        ui->part = pad;
        return false;

    default:
        break;
    }

    return false;
}

uint8_t eos_ui_record_step_index(const t_eos_ui *ui,
                                 const t_eos_pattern *pattern,
                                 uint32_t global_step,
                                 uint32_t frames_to_next,
                                 uint32_t frames_per_step) {

    const t_eos_part_pattern *part;
    uint32_t target = global_step;
    uint8_t length;
    uint8_t mode;

    if ((ui == NULL) || (pattern == NULL) || (ui->part >= EOS_PART_COUNT)) {
        return 0;
    }

    part = &pattern->pattern[ui->part];
    length = (part->length == 0u) ? 16u : part->length;

    if (length > EOS_MAX_STEPS) {
        length = EOS_MAX_STEPS;
    }

    mode = part->play_mode;

    if (mode >= EOS_PLAY_MODE_COUNT) {
        mode = EOS_PLAY_FORWARD;
    }

    /* The second half of a step is nearer to the next one. */
    if ((frames_per_step > 0u) &&
        (frames_to_next < (frames_per_step / 2u))) {
        target++;
    }

    return eos_playhead_step_index(target, length, mode, ui->part);
}

bool eos_ui_write_step(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t step,
                       uint8_t note, uint8_t vel) {

    t_eos_step *target;

    if ((ui == NULL) || (pattern == NULL) || (ui->part >= EOS_PART_COUNT) ||
        (step >= EOS_MAX_STEPS)) {
        return false;
    }

    if (note > 127u) {
        note = 127u;
    }

    if (vel == 0u) {
        vel = 1u;
    } else if (vel > 127u) {
        vel = 127u;
    }

    target = &pattern->pattern[ui->part].steps[step];
    target->note = note;
    target->vel = vel;
    target->flags |= EOS_STEP_ACTIVE;
    target->flags &= (uint8_t)~EOS_STEP_MUTED;

    if (target->gate == 0u) {
        target->gate = 200u;
    }

    if (target->prob == 0u) {
        target->prob = EOS_PROB_ALWAYS;
    }

    if (target->ratchet == 0u) {
        target->ratchet = 1u;
    }

    if (pattern->pattern[ui->part].length < (uint8_t)(step + 1u)) {
        pattern->pattern[ui->part].length = (uint8_t)(step + 1u);
    }

    return true;
}

bool eos_ui_step_edit(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t step,
                      uint8_t field, uint8_t value) {

    t_eos_step *target;
    int16_t micro;

    if ((ui == NULL) || (pattern == NULL) || (ui->part >= EOS_PART_COUNT) ||
        (step >= EOS_MAX_STEPS) || (field > 7u)) {
        return false;
    }

    target = &pattern->pattern[ui->part].steps[step];

    switch (field) {

    case 0: /* Note. Zero is OFF. */
        if (value == 0u) {
            target->note = EOS_DSP_NO_NOTE;
            target->flags &= (uint8_t)~EOS_STEP_ACTIVE;
        } else {
            target->note =
                (uint8_t)(((uint16_t)(value - 1u) * 127u) / 254u);
            target->flags |= EOS_STEP_ACTIVE;
        }
        break;

    case 1: /* Velocity. */
        target->vel = (uint8_t)(1u + (((uint16_t)value * 126u) / 255u));
        break;

    case 2: /* Gate. */
        target->gate = (uint8_t)(1u + (((uint16_t)value * 254u) / 255u));
        break;

    case 3: /* Probability. */
        target->prob = (uint8_t)(((uint16_t)value * 127u) / 255u);
        break;

    case 4: /* Ratchet. */
        target->ratchet = (uint8_t)(1u + (((uint16_t)value * 3u) / 255u));
        break;

    case 5: /* Micro timing, -24..24 ticks. */
        micro = (int16_t)(((int16_t)value * 48) / 255) - 24;
        target->micro = (int8_t)micro;
        break;

    case 6: /* Tie. */
        if (value >= 128u) {
            target->flags |= EOS_STEP_TIE | EOS_STEP_ACTIVE;
        } else {
            target->flags &= (uint8_t)~EOS_STEP_TIE;
        }
        break;

    case 7: /* Fill. */
        if (value >= 128u) {
            target->flags |= EOS_STEP_FILL | EOS_STEP_ACTIVE;
        } else {
            target->flags &= (uint8_t)~EOS_STEP_FILL;
        }
        break;

    default:
        return false;
    }

    ui->lock_focus = true;
    ui->lock_step = step;

    return true;
}

uint8_t eos_ui_record(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t layer,
                      uint8_t pad, uint8_t vel, bool playing,
                      uint32_t global_step, uint32_t frames_to_next,
                      uint32_t frames_per_step) {

    uint8_t step;

    if ((ui == NULL) || (pattern == NULL) || (!ui->recording) ||
        (pad >= EOS_PAD_COUNT)) {
        return EOS_RECORD_NONE;
    }

    if (layer == EOS_LAYER_PART) {

        if (!playing) {
            return EOS_RECORD_NONE;
        }

        step = eos_ui_record_step_index(ui, pattern, global_step,
                                        frames_to_next, frames_per_step);
    } else if (layer == EOS_LAYER_SEQUENCER) {

        if (playing) {
            step = eos_ui_record_step_index(ui, pattern, global_step,
                                            frames_to_next, frames_per_step);
        } else {
            step = ui->lock_focus ? ui->lock_step : eos_ui_step_of(ui, pad);
        }
    } else {
        return EOS_RECORD_NONE;
    }

    /* A pad that reports no velocity still records an audible note. */
    if (vel == 0u) {
        vel = 100u;
    }

    if (!eos_ui_write_step(ui, pattern, step, eos_ui_note_of(pad), vel)) {
        return EOS_RECORD_NONE;
    }

    /* A stopped sequencer step becomes the lock focus; live record does not
     * move the user's focus. */
    if ((layer == EOS_LAYER_SEQUENCER) && (!playing)) {
        ui->lock_focus = true;
        ui->lock_step = step;
    }

    return step;
}

bool eos_ui_key(t_eos_ui *ui, uint8_t pad, bool state, uint8_t *note,
                bool *on) {

    if ((ui == 0) || (note == 0) || (on == 0) || (pad >= EOS_PAD_COUNT)) {
        return false;
    }

    *note = eos_ui_note_of(pad);

    if (state) {

        /* Pressing a latched pad again releases it. */
        if ((ui->held & (1u << pad)) != 0) {
            ui->held &= (uint16_t)~(1u << pad);
            *on = false;
            return true;
        }

        ui->held |= (uint16_t)(1u << pad);
        *on = true;
        return true;
    }

    /* A latched note survives the release; an ordinary one stops. */
    if (ui->chord_latch && ((ui->held & (1u << pad)) != 0)) {
        return false;
    }

    ui->held &= (uint16_t)~(1u << pad);
    *on = false;

    return true;
}

/**
 * @brief   LEDs say what the pads will do before you press one.
 */
void eos_ui_refresh_leds(const t_eos_ui *ui, const t_eos_pattern *pattern,
                         t_eos_ui_leds *leds) {

    uint8_t pad;
    uint8_t bar;

    if ((ui == 0) || (pattern == 0) || (leds == 0)) {
        return;
    }

    memset(leds, 0, sizeof(*leds));
    leds->layer_led = _layer_button(ui->layer);

    /* The key stays lit while it has taken the first two knobs, so the mode
     * is visible before a knob is turned. */
    leds->touch_led = ui->perform_mod;

    if (ui->layer == EOS_LAYER_PATTERN) {

        for (pad = 0; pad < EOS_PAD_COUNT; pad++) {
            uint16_t slot = (uint16_t)((uint16_t)ui->browse_page * 16u + pad);
            bool occupied = ui->bank_map_valid &&
                (((ui->bank_map[slot >> 3] >> (slot & 7u)) & 1u) != 0u);

            leds->pad_red[pad] = occupied;
            leds->pad_blue[pad] = (ui->browse_slot == pad);
        }

        for (bar = 0; bar < EOS_BAR_COUNT; bar++) {
            leds->bar_red[bar] = ((ui->browse_page & 3u) == bar);
            leds->bar_blue[bar] = (ui->browse_page >= (uint8_t)(bar + 4u));
        }

        return;
    }

    for (bar = 0; bar < EOS_BAR_COUNT; bar++) {

        /* The bars show which knob page the part layer is on: red for the
         * first four, blue for the fifth and sixth. */
        if (ui->layer == EOS_LAYER_PART) {
            leds->bar_red[bar] = (ui->part_page == bar);
            leds->bar_blue[bar] = (ui->part_page == (uint8_t)(bar + 4u));
            continue;
        }

        /* Renaming shows the character page instead of the scene. */
        if (eos_ui_naming(ui)) {
            leds->bar_red[bar] = (ui->name_page == bar);
            leds->bar_blue[bar] = false;
            continue;
        }

        if (ui->layer != EOS_LAYER_SEQUENCER) {
            leds->bar_red[bar] = (ui->scene == bar);
            leds->bar_blue[bar] = (ui->scene == (uint8_t)(bar + 4u));
            continue;
        }

        /* Red is the page inside the first four, blue the shifted page. */
        leds->bar_red[bar] = ((ui->page & 3u) == bar) && (ui->page < 4u);
        leds->bar_blue[bar] = (ui->page == (uint8_t)(bar + 4u));
    }

    for (pad = 0; pad < EOS_PAD_COUNT; pad++) {

        if (ui->layer == EOS_LAYER_SEQUENCER) {

            leds->pad_red[pad] =
                (pattern->pattern[ui->part].steps[eos_ui_step_of(ui, pad)].flags &
                 EOS_STEP_ACTIVE) != 0;
            leds->pad_blue[pad] =
                ((ui->part == pad) && ui->shift) ||
                (ui->fill_edit &&
                 ((pattern->pattern[ui->part]
                       .steps[eos_ui_step_of(ui, pad)]
                       .flags &
                   EOS_STEP_FILL) != 0));
            continue;
        }

        leds->pad_blue[pad] =
            eos_scene_part_audible(&pattern->scene[ui->scene], pad);
        leds->pad_red[pad] = (ui->part == pad);

        if (ui->mute_armed && leds->pad_blue[pad]) {
            leds->pad_red[pad] = true;
        }
    }
}

/*----- Static function implementations ------------------------------*/

static uint8_t _clamp_part(int16_t part) {

    if (part < 0) {
        return EOS_PART_COUNT - 1;
    }

    if (part >= EOS_PART_COUNT) {
        return 0;
    }

    return (uint8_t)part;
}

static uint8_t _layer_button(uint8_t layer) {

    switch (layer) {

    case EOS_LAYER_SEQUENCER:
        return EOS_BTN_SEQUENCER;

    case EOS_LAYER_PART:
        return EOS_BTN_KEYBOARD;

    case EOS_LAYER_PATTERN:
        return EOS_BTN_PATTERN_SET;

    default:
        break;
    }

    return EOS_UI_NO_LED;
}

/*----- End of file --------------------------------------------------*/
