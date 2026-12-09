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
 * @file    test_eos.c
 *
 * @brief   Host tests for the shared playhead, the pattern publisher, the
 *          file format and the scene/mute logic.
 *
 * These are the parts that must be right before anything is flashed: the
 * DSP clock, the CPU to DSP handoff and the on-disk format.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <math.h>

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

#include "dev_dsp_guard.h"

/*----- Macros -------------------------------------------------------*/

#define FRAMES_PER_STEP_120 6000u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    int count;
    uint8_t part[1024];
    uint8_t note[1024];
    uint32_t gate[1024];
    uint8_t flags[1024];
    uint8_t instance[1024];
    uint8_t instances[1024];
} t_recording;

typedef struct {
    uint8_t *data;
    uint32_t capacity;
    uint32_t length;
    uint32_t read_pos;
} t_memory_file;

/*----- Static variable definitions ----------------------------------*/

static int g_failures;
static int g_checks;

/*----- Static function prototypes -----------------------------------*/

static void check(int condition, const char *what, int line);
static void recording_clear(t_recording *recording);
static void record_trigger(void *ctx, uint8_t part, uint8_t step, uint8_t note,
                           uint8_t vel, uint32_t gate_frames, uint8_t flags,
                           uint8_t instance, uint8_t instances);
static void pattern_default(t_eos_dsp_pattern *pattern, uint32_t seq);
static void steps_all_active(t_eos_dsp_pattern *pattern, uint8_t part,
                             uint8_t note, uint8_t ratchet, int8_t micro,
                             uint8_t prob, uint8_t flags);
static void advance_exact(t_eos_playhead *playhead, uint32_t frames,
                          t_recording *recording);
static void advance_chunks(t_eos_playhead *playhead, uint32_t total,
                           uint32_t chunk, t_recording *recording);

static void test_layout(void);
static void test_shared_layout(void);
static void test_clock(void);
static void test_pattern_length(void);
static void test_polyrhythm(void);
static void test_reverse(void);
static void test_ratchet(void);
static void test_micro_timing(void);
static void test_swing(void);
static void test_probability(void);
static void test_mute_and_fill(void);
static void test_pattern_handoff(void);
static void test_publish(void);
static void test_patch_roundtrip(void);
static void test_patch_rejects(void);
static void test_scenes(void);
static void test_tap_tempo(void);
static void test_display(void);
static void test_dsp_guard(void);

static int memory_write(void *ctx, const uint8_t *data, uint32_t length);
static int memory_read(void *ctx, uint8_t *data, uint32_t length);

/*----- Extern function implementations ------------------------------*/

static void test_locks(void) {

    t_eos_lock_ring ring;
    t_eos_pattern pattern;
    t_eos_playhead_state state;
    uint32_t seen = 0xffffffffu;
    uint32_t i;

    memset(&pattern, 0, sizeof(pattern));
    memset(&state, 0, sizeof(state));

    eos_lock_init(&ring);
    check(eos_lock_pending(&ring) == 0, "lock", __LINE__);

    check(eos_lock_push(&ring, 3, 2, EOS_P_CUTOFF, 400), "lock", __LINE__);
    check(eos_lock_pending(&ring) == 1, "lock", __LINE__);
    check(ring.entry[0].step == 3, "lock", __LINE__);
    check(ring.entry[0].part == 2, "lock", __LINE__);
    check(ring.entry[0].param == EOS_P_CUTOFF, "lock", __LINE__);
    check(ring.entry[0].value == 400, "lock", __LINE__);

    /* The ring refuses to overrun: the DSP drains it within a step. */
    for (i = 0; i < EOS_LOCK_RING; i++) {
        eos_lock_push(&ring, 4, 0, EOS_P_PAN, (uint16_t)i);
    }
    check(eos_lock_pending(&ring) == EOS_LOCK_RING, "lock", __LINE__);
    check(!eos_lock_push(&ring, 5, 0, EOS_P_PAN, 1), "lock", __LINE__);

    /* A forward part schedules its locks for the step one ahead. */
    eos_lock_init(&ring);
    pattern.pattern[0].length = 4;
    pattern.pattern[0].play_mode = EOS_PLAY_FORWARD;
    pattern.pattern[0].steps[1].lock_count = 1;
    pattern.pattern[0].steps[1].locks[0].param = EOS_P_CUTOFF;
    pattern.pattern[0].steps[1].locks[0].value = 700;

    pattern.pattern[0].steps[2].lock_count = 1;
    pattern.pattern[0].steps[2].locks[0].param = EOS_P_PAN;
    pattern.pattern[0].steps[2].locks[0].value = 300;

    pattern.pattern[1].length = 4;
    pattern.pattern[1].play_mode = EOS_PLAY_REVERSE;
    pattern.pattern[1].steps[1].lock_count = 1;
    pattern.pattern[1].steps[1].locks[0].param = EOS_P_CUTOFF;
    pattern.pattern[1].steps[1].locks[0].value = 800;

    check(eos_lock_schedule(&ring, &pattern, 5) == 1, "lock", __LINE__);
    check(eos_lock_pending(&ring) == 1, "lock", __LINE__);
    check(ring.entry[0].step == 5, "lock", __LINE__);
    check(ring.entry[0].part == 0, "lock", __LINE__);
    check(ring.entry[0].value == 700, "lock", __LINE__);

    /* Service fires once per playhead step, not once per control loop. */
    state.playing = 1;
    state.step = 9;
    check(eos_lock_service(&ring, &pattern, &state, &seen) == 2, "lock",
          __LINE__);
    check(seen == 9, "lock", __LINE__);
    check(eos_lock_service(&ring, &pattern, &state, &seen) == 0, "lock", __LINE__);
    check(eos_lock_pending(&ring) == 3, "lock", __LINE__);

    /* The reverse part's lock is among them now. */
    check(ring.entry[2].part == 1, "reverse part lock queued", __LINE__);
    check(ring.entry[2].value == 800, "reverse lock value queued", __LINE__);

    /* A stopped transport queues nothing. */
    state.playing = 0;
    state.step = 12;
    check(eos_lock_service(&ring, &pattern, &state, &seen) == 0, "lock", __LINE__);
}

static void test_fx(void) {

    static t_eos_master_fx master;
    static t_eos_insert_fx insert;
    float l;
    float r;
    float peak;
    float early;
    uint32_t i;

    /* A zero mix is a wire, whatever the effect. */
    eos_fx_master_init(&master, 48000);
    eos_fx_master_set(&master, EOS_FX_DELAY, 0.0f, 0.2f, 0.5f, 0.5f);
    l = 0.25f;
    r = -0.25f;
    eos_fx_master_process(&master, &l, &r);
    check((l == 0.25f) && (r == -0.25f), "fx dry wire", __LINE__);

    /* Delay: quiet before the tap, audible after it, then decaying. */
    eos_fx_master_init(&master, 48000);
    eos_fx_master_set(&master, EOS_FX_DELAY, 1.0f, 0.0f, 0.4f, 1.0f);
    l = 1.0f;
    r = 1.0f;
    eos_fx_master_process(&master, &l, &r);
    peak = 0.0f;
    for (i = 0; i < 1000; i++) {
        l = 0.0f;
        r = 0.0f;
        eos_fx_master_process(&master, &l, &r);
        if (fabsf(l) > peak) {
            peak = fabsf(l);
        }
    }
    check(peak < 1.0e-6f, "delay silent before tap", __LINE__);

    for (i = 0; i < 6000; i++) {
        l = 0.0f;
        r = 0.0f;
        eos_fx_master_process(&master, &l, &r);
        if (fabsf(l) > peak) {
            peak = fabsf(l);
        }
    }
    check(peak > 0.05f, "delay echo arrives", __LINE__);
    check(peak <= 1.0f, "delay echo bounded", __LINE__);

    /* Pingpong moves the impulse to the other side. */
    eos_fx_master_init(&master, 48000);
    eos_fx_master_set(&master, EOS_FX_PINGPONG, 1.0f, 0.0f, 0.5f, 1.0f);
    l = 1.0f;
    r = 0.0f;
    eos_fx_master_process(&master, &l, &r);
    peak = 0.0f;
    for (i = 0; i < 8000; i++) {
        l = 0.0f;
        r = 0.0f;
        eos_fx_master_process(&master, &l, &r);
        if (fabsf(r) > peak) {
            peak = fabsf(r);
        }
    }
    check(peak > 0.02f, "pingpong crosses channels", __LINE__);

    /* Reverb produces a tail that decays. */
    eos_fx_master_init(&master, 48000);
    eos_fx_master_set(&master, EOS_FX_HALL, 1.0f, 0.8f, 0.3f, 0.5f);
    l = 1.0f;
    r = 1.0f;
    eos_fx_master_process(&master, &l, &r);
    early = 0.0f;
    peak = 0.0f;
    for (i = 0; i < 48000; i++) {
        l = 0.0f;
        r = 0.0f;
        eos_fx_master_process(&master, &l, &r);
        if ((i > 1000u) && (fabsf(l) > early)) {
            early = fabsf(l);
        }
        if ((i > 40000u) && (fabsf(l) > peak)) {
            peak = fabsf(l);
        }
    }
    check(early > 1.0e-5f, "reverb has a tail", __LINE__);
    check(peak < early, "reverb tail decays", __LINE__);

    /* Inserts stay bounded and actually change the signal. */
    eos_fx_insert_init(&insert, 48000);
    eos_fx_insert_set(&insert, EOS_FX_OVERDRIVE, 1.0f, 1.0f, 0.5f, 0.5f);
    l = eos_fx_insert_process(&insert, 10.0f);
    check(fabsf(l) <= 1.0f, "overdrive bounded", __LINE__);
    check(l > 0.0f, "overdrive keeps polarity", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_BITCRUSH, 1.0f, 1.0f, 0.0f, 0.0f);
    l = eos_fx_insert_process(&insert, 0.137f);
    check(fabsf(l - 0.137f) > 1.0e-4f, "bitcrush quantises", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_FOLD, 1.0f, 1.0f, 0.0f, 0.0f);
    l = eos_fx_insert_process(&insert, 3.7f);
    check((l <= 1.0f) && (l >= -1.0f), "fold bounded", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_RING_MOD, 1.0f, 0.6f, 0.0f, 0.0f);
    l = eos_fx_insert_process(&insert, 0.5f);
    check(fabsf(l) <= 0.5f, "ring mod bounded", __LINE__);

    /* Time based effects stay off the per voice path. */
    eos_fx_insert_set(&insert, EOS_FX_DELAY, 1.0f, 0.3f, 0.5f, 0.5f);
    l = eos_fx_insert_process(&insert, 0.25f);
    check(l == 0.25f, "insert passes time based fx", __LINE__);

    /* Every type must survive a sweep without going non-finite. */
    for (i = 0; i < EOS_FX_COUNT; i++) {

        float value;

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, (uint8_t)i, 1.0f, 0.5f, 0.5f, 0.5f);
        l = 0.5f;
        r = -0.5f;

        for (float step = 0.0f; step < 2000.0f; step += 1.0f) {
            eos_fx_master_process(&master, &l, &r);
            l = 0.5f;
            r = -0.5f;
        }

        value = fabsf(l) + fabsf(r);
        check(value < 100.0f, "master fx stable", __LINE__);
    }
}

static void test_ui(void) {

    static t_eos_pattern pattern;
    static t_eos_ui_leds leds;
    t_eos_ui ui;

    eos_patch_defaults(&pattern);
    eos_ui_init(&ui);

    check(ui.layer == EOS_LAYER_PERFORM, "ui starts performing", __LINE__);
    check(ui.part == 0, "ui starts on part 1", __LINE__);
    check(eos_ui_step_of(&ui, 0) == 0, "page 0 pad 0 is step 0", __LINE__);

    ui.page = 2;
    check(eos_ui_step_of(&ui, 3) == 35, "page 2 pad 3 is step 35", __LINE__);

    /* In the sequencer, SHIFT + third bar reaches page 6: pad 0 is step 96. */
    eos_ui_button(&ui, &pattern, EOS_BTN_SEQUENCER, true);
    check(ui.layer == EOS_LAYER_SEQUENCER, "sequencer layer", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_BAR_2, true);
    check(ui.page == 2, "bar 2 is page 2", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    eos_ui_button(&ui, &pattern, EOS_BTN_BAR_2, true);
    check(ui.page == 6, "shift bar 2 is page 6", __LINE__);
    check(eos_ui_step_of(&ui, 0) == 96, "page 6 pad 0 is step 96", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, false);

    /* Steps land on the page, and length grows to hold them. */
    check(eos_ui_pad(&ui, &pattern, 0, true), "pad toggles a step", __LINE__);
    check((pattern.pattern[0].steps[96].flags & EOS_STEP_ACTIVE) != 0,
          "step 96 active", __LINE__);
    check(pattern.pattern[0].length == 97, "length grows", __LINE__);

    eos_ui_refresh_leds(&ui, &pattern, &leds);
    check(leds.pad_red[0], "step led on", __LINE__);
    check(leds.bar_blue[2], "shifted page led", __LINE__);
    check(leds.layer_led == EOS_BTN_SEQUENCER, "layer led", __LINE__);

    eos_ui_pad(&ui, &pattern, 0, true);
    check((pattern.pattern[0].steps[96].flags & EOS_STEP_ACTIVE) == 0,
          "step cleared", __LINE__);

    /* SHIFT + pad picks the part; the pad is not a step then. */
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    eos_ui_pad(&ui, &pattern, 5, true);
    check(ui.part == 5, "shift pad selects part", __LINE__);

    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, false);
    eos_ui_button(&ui, &pattern, EOS_BTN_SEQUENCER, true);
    check(ui.layer == EOS_LAYER_PERFORM, "sequencer toggles back", __LINE__);

    /* Muting is a scene edit, arming the pads to do it. */
    eos_ui_button(&ui, &pattern, EOS_BTN_PART_MUTE, true);
    check(ui.mute_armed, "mute armed", __LINE__);
    check(eos_scene_part_audible(&pattern.scene[ui.scene], 3),
          "part 3 audible", __LINE__);
    check(eos_ui_pad(&ui, &pattern, 3, true), "pad mutes", __LINE__);
    check(!eos_scene_part_audible(&pattern.scene[ui.scene], 3),
          "part 3 muted", __LINE__);

    /* PERFORM bars pick the scene, SHIFT reaches the second bank. */
    eos_ui_button(&ui, &pattern, EOS_BTN_BAR_0, true);
    check(ui.scene == 0, "bar 0 is scene 0", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    eos_ui_button(&ui, &pattern, EOS_BTN_BAR_0, true);
    check(ui.scene == 4, "shift bar 0 is scene 4", __LINE__);

    /* Knobs resolve to the same targets in every layer. */
    check(eos_ui_knob_param(0) == EOS_P_PAN, "knob 0 is pan", __LINE__);
    check(eos_ui_knob_param(5) == EOS_P_CUTOFF, "knob 5 is cutoff", __LINE__);
    check(eos_ui_knob_param(10) == EOS_P_AMP_LEVEL, "the last knob is level",
          __LINE__);
    check(eos_ui_knob_param(11) == 0xffff, "knob 11 unmapped", __LINE__);

    /* The pattern browser reaches all 250 storage slots. */
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, false);
    eos_ui_button(&ui, &pattern, EOS_BTN_PATTERN_SET, true);
    check(ui.layer == EOS_LAYER_PATTERN, "pattern layer", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_BAR_3, true);
    check(ui.browse_page == 3, "bar 3 is browse page 3", __LINE__);
    eos_ui_pad(&ui, &pattern, 2, true);
    check(eos_ui_slot_of(&ui) == 50, "page 3 pad 2 is slot 50", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_LEFT, true);
    check(eos_ui_slot_of(&ui) == 34, "left steps the browse page", __LINE__);
    ui.browse_page = 15;
    ui.browse_slot = 15;
    check(eos_ui_slot_of(&ui) == 249, "slot index is clamped", __LINE__);

    /* Knob pages: TRIGGER steps the eleven knobs through six rows. */
    ui.layer = EOS_LAYER_PART;
    ui.part_page = 0;
    check(eos_ui_knob_param_for(0, 0) == EOS_P_PAN,
          "page one starts at the pan", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TRIGGER, true);
    check(ui.part_page == 1, "trigger steps the page", __LINE__);
    check(eos_ui_knob_param_for(ui.part_page, 0) == EOS_P_OSC1_TYPE,
          "page two starts at osc one type", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TRIGGER, true);
    check(eos_ui_knob_param_for(ui.part_page, 0) == EOS_P_OSC2_PITCH,
          "page three starts at osc two pitch", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TRIGGER, true);
    check(eos_ui_knob_param_for(ui.part_page, 0) == EOS_P_AMP_ATTACK,
          "page four starts the envelopes", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TRIGGER, true);
    check(eos_ui_knob_param_for(ui.part_page, 0) == EOS_P_PITCH_DEPTH,
          "page five starts the modulation", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TRIGGER, true);
    check(eos_ui_knob_param_for(ui.part_page, 0) == EOS_P_SAMPLE_SLOT,
          "page six starts the sampler", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TRIGGER, true);
    check(ui.part_page == 0, "the pages wrap", __LINE__);

    /* AMP_EG is the one press route to the envelopes, and back. */
    eos_ui_button(&ui, &pattern, EOS_BTN_AMP_EG, true);
    check(ui.part_page == EOS_PAGE_ENVELOPES, "amp eg opens the envelopes",
          __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_AMP_EG, true);
    check(ui.part_page == EOS_PAGE_SOUND, "amp eg goes back to the sound",
          __LINE__);

    /* Every part parameter is on a knob: 60 parameters, six full rows. */
    {
        uint8_t seen[EOS_PART_PARAM_COUNT];
        uint8_t page;
        uint8_t knob;
        uint8_t param;
        uint8_t reachable = 0;

        memset(seen, 0, sizeof(seen));

        for (page = 0; page < EOS_PART_PAGES; page++) {
            for (knob = 0; knob < 11; knob++) {

                uint16_t target = eos_ui_knob_param_for(page, knob);

                if (target == 0xffffu) {
                    continue;
                }

                check(target < EOS_PART_PARAM_COUNT,
                      "a knob names a real parameter", __LINE__);
                seen[target] = 1;
            }
        }

        for (param = 0; param < EOS_PART_PARAM_COUNT; param++) {
            reachable = (uint8_t)(reachable + seen[param]);
        }

        check(reachable == EOS_PART_PARAM_COUNT,
              "every parameter is reachable from a knob", __LINE__);
    }

    /* ENTER copies the part, SHIFT + ENTER pastes it onto another part. */
    ui.layer = EOS_LAYER_PART;
    ui.part = 3;
    eos_patch_set(&pattern.part[3], EOS_P_CUTOFF, 777);
    check(eos_ui_copy_part(&ui, &pattern), "the part copies", __LINE__);
    ui.part = 5;
    check(eos_ui_paste_part(&ui, &pattern), "the part pastes", __LINE__);
    check(eos_patch_get(&pattern.part[5], EOS_P_CUTOFF) == 777,
          "the pasted part carries the value", __LINE__);

    /* A plain ENTER copy does not mark the pattern dirty. */
    ui.layer = EOS_LAYER_PART;
    check(!eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true),
          "copying alone changes nothing", __LINE__);

    /* A fresh panel has nothing to paste. */
    {
        t_eos_ui blank;

        eos_ui_init(&blank);
        check(!eos_ui_paste_part(&blank, &pattern),
              "an empty clipboard pastes nothing", __LINE__);
    }

    ui.part = 0;

    /* MFX_HOLD lets the first four knobs edit the master effect. */
    check(!eos_ui_master_knob(&ui, &pattern, 0, 200),
          "the master stays locked until the key is lit", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_MFX_HOLD, true);
    check(ui.master_edit, "mfx hold lights the master edit", __LINE__);
    check(eos_ui_master_knob(&ui, &pattern, 0, 200), "knob one edits the mix",
          __LINE__);
    check(pattern.master[EOS_M_FX_MIX] == 200, "mix stored", __LINE__);
    check(eos_ui_master_knob(&ui, &pattern, 2, 900), "knob three edits B",
          __LINE__);
    check(pattern.master[EOS_M_FX_B] == 900, "B stored", __LINE__);
    check(!eos_ui_master_knob(&ui, &pattern, 4, 400),
          "the fifth knob is not a master target", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_MFX_HOLD, true);
    check(!ui.master_edit, "mfx hold releases", __LINE__);

    /* TOUCH_SCALE in performance hands the first two knobs to the mod wheel
     * and aftertouch; the rest of the row still edits parameters. */
    {
        ui.layer = EOS_LAYER_PERFORM;
        ui.perform_mod = false;
        ui.modwheel = 0;
        ui.aftertouch = 0;

        check(!eos_ui_perform_knob(&ui, 0, 255),
              "a knob is a parameter until the mode is on", __LINE__);

        check(eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true) == false,
              "arming the controls changes no note", __LINE__);
        check(ui.perform_mod, "touch scale arms the performance controls",
              __LINE__);

        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(leds.touch_led, "the lit key shows the mode is on", __LINE__);

        check(eos_ui_perform_knob(&ui, 0, 255), "knob one is the wheel",
              __LINE__);
        check(ui.modwheel == 127, "a fully turned knob is 127", __LINE__);
        check(ui.aftertouch == 0, "the wheel leaves aftertouch alone",
              __LINE__);

        check(eos_ui_perform_knob(&ui, 1, 64), "knob two is aftertouch",
              __LINE__);
        check(ui.aftertouch == 32, "64 halves to 32", __LINE__);

        check(!eos_ui_perform_knob(&ui, 2, 200),
              "knob three stays a parameter", __LINE__);

        eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
        check(!ui.perform_mod, "touch scale puts the knobs back", __LINE__);

        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(!leds.touch_led, "the key goes dark with the mode off",
              __LINE__);

        check(!eos_ui_perform_knob(NULL, 0, 100),
              "no panel state means no control", __LINE__);

        /* In the sequencer the same key still marks fill steps. */
        ui.layer = EOS_LAYER_SEQUENCER;
        ui.fill_edit = false;
        eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
        check(ui.fill_edit && !ui.perform_mod,
              "the sequencer keeps fill marking", __LINE__);

        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(!leds.touch_led, "fill marking does not light the key",
              __LINE__);
        ui.fill_edit = false;

        ui.layer = EOS_LAYER_PERFORM;
        ui.perform_mod = true;
        eos_ui_button(&ui, &pattern, EOS_BTN_EXIT, true);
        check(!ui.perform_mod, "leaving performance puts the knobs back",
              __LINE__);
    }

    /* MFX_SEND steps the master effect through every model and wraps. */
    {
        uint16_t type;
        uint16_t steps;

        pattern.master[EOS_M_FX_TYPE] = EOS_FX_NONE;

        for (steps = 1; steps < EOS_FX_COUNT; steps++) {
            check(eos_ui_button(&ui, &pattern, EOS_BTN_MFX_SEND, true),
                  "mfx key changes the master", __LINE__);
        }

        type = pattern.master[EOS_M_FX_TYPE];
        check(type == (EOS_FX_COUNT - 1), "the last model is reached",
              __LINE__);

        check(eos_ui_button(&ui, &pattern, EOS_BTN_MFX_SEND, true),
              "mfx key wraps", __LINE__);
        check(pattern.master[EOS_M_FX_TYPE] == EOS_FX_NONE,
              "back at no effect", __LINE__);
    }

    /* The bar LEDs show the knob page in the part layer. */
    {
        static t_eos_ui_leds leds;
        uint8_t bar;

        ui.layer = EOS_LAYER_PART;
        ui.part_page = 1;
        eos_ui_refresh_leds(&ui, &pattern, &leds);

        for (bar = 0; bar < EOS_BAR_COUNT; bar++) {
            check(leds.bar_red[bar] == (bar == 1), "only page two is lit",
                  __LINE__);
            check(!leds.bar_blue[bar], "no blue bar on page two", __LINE__);
        }

        /* The fifth and sixth pages move the indication to the blue bars. */
        ui.part_page = EOS_PAGE_MOD;
        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(leds.bar_blue[0] && !leds.bar_red[0],
              "page five is the first blue bar", __LINE__);
        check(!leds.bar_blue[1], "page five leaves the second blue bar dark",
              __LINE__);

        ui.part_page = EOS_PAGE_SAMPLER;
        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(leds.bar_blue[1] && !leds.bar_red[1],
              "page six is the second blue bar", __LINE__);

        ui.layer = EOS_LAYER_PERFORM;
        ui.scene = 1;
        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(leds.bar_red[1], "performing goes back to the scene", __LINE__);
        check(!leds.bar_red[0], "the other bars stay dark in perform",
              __LINE__);
    }

    /* With the mute layer armed ENTER copies the scene, SHIFT pastes it and
     * PART_ERASE clears it. */
    {
        eos_scene_clear(&pattern.scene[2]);
        pattern.scene[2].mute = 0x0300;
        pattern.scene[2].trim[5] = 64;

        ui.layer = EOS_LAYER_PERFORM;
        ui.scene = 2;
        ui.mute_armed = false;

        /* A plain ENTER still copies the part while the mute layer is off. */
        eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true);
        check(ui.part_clip_valid && !ui.scene_clip_valid,
              "enter copies the part until the mute layer is armed", __LINE__);

        ui.mute_armed = true;
        eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true);
        check(ui.scene_clip_valid, "enter copies the scene", __LINE__);

        eos_scene_clear(&pattern.scene[5]);
        ui.scene = 5;
        eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
        check(eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true),
              "shift enter pastes the scene", __LINE__);
        eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, false);

        check(pattern.scene[5].mute == 0x0300, "the mutes arrive", __LINE__);
        check(pattern.scene[5].trim[5] == 64, "the trims arrive", __LINE__);

        check(eos_ui_button(&ui, &pattern, EOS_BTN_PART_ERASE, true),
              "part erase clears the armed scene", __LINE__);
        check(pattern.scene[5].mute == 0, "the mutes are gone", __LINE__);
        check(pattern.scene[5].trim[5] == 255, "the trims are reset",
              __LINE__);

        ui.mute_armed = false;
    }

    /* Scene names: SHIFT + PART_ERASE opens the editor with the mute layer
     * armed, the pads type, ENTER keeps and EXIT puts the old name back. */
    {
        t_eos_ui name_ui;

        eos_ui_init(&name_ui);
        name_ui.layer = EOS_LAYER_PERFORM;
        name_ui.mute_armed = true;
        name_ui.part = 7;
        name_ui.scene = 3;

        check(eos_ui_name_char(0, 1) == 'A', "pad 1 of page one is A",
              __LINE__);
        check(eos_ui_name_char(1, 11) == '0', "page two holds the digits",
              __LINE__);
        check(eos_ui_name_char(2, 15) == '#', "page three ends in hash",
              __LINE__);
        check(eos_ui_name_char(EOS_NAME_PAGES, 0) == 0,
              "no character page past the last", __LINE__);
        check(eos_ui_name_char(0, EOS_PAD_COUNT) == 0,
              "no character past the sixteenth pad", __LINE__);

        eos_scene_defaults(&pattern.scene[3], 3);

        check(!name_ui.name_edit, "names start closed", __LINE__);

        /* SHIFT is still the shift key while the editor is closed. */
        name_ui.shift = true;
        check(eos_ui_button(&name_ui, &pattern, EOS_BTN_PART_ERASE, true),
              "shift erase opens the editor", __LINE__);
        check(name_ui.name_edit, "the editor is open", __LINE__);
        check(pattern.scene[3].name[0] == '\0', "the name starts empty",
              __LINE__);
        name_ui.shift = false;

        check(eos_ui_pad(&name_ui, &pattern, 1, true), "pad types a letter",
              __LINE__);
        check(eos_ui_pad(&name_ui, &pattern, 2, true), "pad types another",
              __LINE__);
        check(strcmp(pattern.scene[3].name, "AB") == 0, "A then B is typed",
              __LINE__);
        check(name_ui.part == 7, "typing does not move the part", __LINE__);

        check(eos_ui_name_backspace(&name_ui, &pattern),
              "erase deletes the last character", __LINE__);
        check(strcmp(pattern.scene[3].name, "A") == 0, "only the A is left",
              __LINE__);

        /* The bar keys pick the character page while typing. */
        check(eos_ui_button(&name_ui, &pattern, EOS_BTN_BAR_1, true) == false,
              "a bar pick changes no note", __LINE__);
        check(name_ui.name_page == 1, "bar two is character page two",
              __LINE__);
        check(eos_ui_pad(&name_ui, &pattern, 11, true), "a digit is typed",
              __LINE__);
        check(strcmp(pattern.scene[3].name, "A0") == 0, "the zero arrives",
              __LINE__);

        check(eos_ui_button(&name_ui, &pattern, EOS_BTN_ENTER, true),
              "enter closes the editor", __LINE__);
        check(!name_ui.name_edit, "the editor is closed", __LINE__);
        check(strcmp(pattern.scene[3].name, "A0") == 0, "enter keeps the name",
              __LINE__);

        /* A name that is cancelled leaves the scene exactly as it was. */
        name_ui.scene = 4;
        eos_scene_defaults(&pattern.scene[4], 4);
        name_ui.mute_armed = true;
        name_ui.shift = true;
        check(eos_ui_button(&name_ui, &pattern, EOS_BTN_PART_ERASE, true),
              "the editor opens again", __LINE__);
        name_ui.shift = false;
        (void)eos_ui_pad(&name_ui, &pattern, 1, true);
        check(eos_ui_button(&name_ui, &pattern, EOS_BTN_EXIT, true),
              "exit closes the editor", __LINE__);
        check(strcmp(pattern.scene[4].name, "SCENE5") == 0,
              "exit restores the old name", __LINE__);

        /* Eleven characters fit; the twelfth is refused, not truncated. */
        name_ui.scene = 5;
        eos_scene_defaults(&pattern.scene[5], 5);
        name_ui.shift = true;
        (void)eos_ui_button(&name_ui, &pattern, EOS_BTN_PART_ERASE, true);
        name_ui.shift = false;
        name_ui.name_page = 0;

        {
            uint8_t typed;

            for (typed = 0; typed < (EOS_SCENE_NAME_LEN - 1u); typed++) {
                check(eos_ui_pad(&name_ui, &pattern, 1, true),
                      "characters fit until the name is full", __LINE__);
            }

            check(!eos_ui_pad(&name_ui, &pattern, 1, true),
                  "a full name refuses another character", __LINE__);
            check(strlen(pattern.scene[5].name) == (EOS_SCENE_NAME_LEN - 1u),
                  "the name is exactly the long limit", __LINE__);
        }

        (void)eos_ui_button(&name_ui, &pattern, EOS_BTN_ENTER, true);
        name_ui.mute_armed = false;
    }

    check(eos_ui_knob_param_for(EOS_PART_PAGES, 0) == 0xffffu,
          "no page past the last", __LINE__);
    check(eos_ui_knob_param_for(0, 11) == 0xffffu, "no knob past the eleventh",
          __LINE__);

    /* The filter keys pick the part's filter model. */
    ui.layer = EOS_LAYER_PERFORM;
    check(eos_ui_button(&ui, &pattern, EOS_BTN_HPF, true),
          "high pass key changes the part", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_FILTER_TYPE) == EOS_FILTER_HP,
          "high pass selected", __LINE__);

    check(eos_ui_button(&ui, &pattern, EOS_BTN_BPF, true),
          "band pass key changes the part", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_FILTER_TYPE) == EOS_FILTER_BP,
          "band pass selected", __LINE__);

    check(eos_ui_button(&ui, &pattern, EOS_BTN_LPF, true),
          "low pass key changes the part", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_FILTER_TYPE) == EOS_FILTER_LP,
          "low pass selected", __LINE__);

    /* IFX_ON bypasses the insert effect and brings it back. */
    eos_patch_set(&pattern.part[ui.part], EOS_P_IFX_TYPE, EOS_FX_DELAY);
    check(eos_ui_button(&ui, &pattern, EOS_BTN_IFX_ON, true),
          "ifx key changes the part", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_IFX_TYPE) == EOS_FX_NONE,
          "insert bypassed", __LINE__);
    check(eos_ui_button(&ui, &pattern, EOS_BTN_IFX_ON, true),
          "ifx key restores", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_IFX_TYPE) == EOS_FX_OVERDRIVE,
          "insert back on", __LINE__);

    /* Parameter locks: the step focused in the sequencer takes the knob. */
    ui.layer = EOS_LAYER_SEQUENCER;
    ui.page = 0;
    ui.part = 0;
    ui.lock_focus = false;
    check(!eos_ui_lock_knob(&ui, &pattern, 0, 400),
          "no lock without a focused step", __LINE__);

    eos_ui_pad(&ui, &pattern, 2, true);
    check(ui.lock_focus, "a pad focuses a step", __LINE__);
    check(ui.lock_step == 2, "the focused step is remembered", __LINE__);

    check(eos_ui_lock_knob(&ui, &pattern, 0, 400),
          "a knob writes a lock", __LINE__);
    check(pattern.pattern[0].steps[2].lock_count == 1, "one lock on the step",
          __LINE__);
    check(pattern.pattern[0].steps[2].locks[0].value == 400,
          "lock value stored", __LINE__);

    /* A second turn of the same knob updates instead of piling up. */
    check(eos_ui_lock_knob(&ui, &pattern, 0, 512),
          "the same knob updates", __LINE__);
    check(pattern.pattern[0].steps[2].lock_count == 1, "still one lock",
          __LINE__);
    check(pattern.pattern[0].steps[2].locks[0].value == 512,
          "lock value updated", __LINE__);

    /* ENTER copies the focused step's locks, SHIFT + ENTER pastes them. */
    check(eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true),
          "enter copies the locks", __LINE__);
    check(ui.lock_clip_count == 1, "clipboard holds one lock", __LINE__);

    eos_ui_pad(&ui, &pattern, 6, true);
    check(ui.lock_step == 6, "another step focused", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    check(eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true),
          "shift enter pastes", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, false);

    check(pattern.pattern[0].steps[6].lock_count == 1, "pasted one lock",
          __LINE__);
    check(pattern.pattern[0].steps[6].locks[0].value == 512,
          "pasted the copied value", __LINE__);

    /* PART_ERASE in the sequencer clears the focused step's locks. */
    ui.lock_step = 2;
    ui.lock_focus = true;
    check(eos_ui_clear_lock(&ui, &pattern), "part erase clears the lock",
          __LINE__);
    check(pattern.pattern[0].steps[2].lock_count == 0, "locks cleared",
          __LINE__);
    check(!eos_ui_clear_lock(&ui, &pattern), "nothing left to clear", __LINE__);

    /* In the perform layer the knob goes back to the part. */
    ui.layer = EOS_LAYER_PERFORM;
    check(!eos_ui_lock_knob(&ui, &pattern, 0, 100),
          "no locks outside the sequencer", __LINE__);
    ui.layer = EOS_LAYER_SEQUENCER;

    /* Fill steps: TOUCH_SCALE in the sequencer flips the pads to fill mode. */
    ui.layer = EOS_LAYER_PERFORM;
    eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
    check(!ui.fill_edit, "fill edit stays off outside the sequencer",
          __LINE__);

    ui.layer = EOS_LAYER_SEQUENCER;
    ui.page = 0;
    eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
    check(ui.fill_edit, "fill edit switches on", __LINE__);

    check(eos_ui_pad(&ui, &pattern, 5, true), "marking a fill step changes the pattern",
          __LINE__);
    check((pattern.pattern[ui.part].steps[5].flags & EOS_STEP_FILL) != 0,
          "fill flag set", __LINE__);
    check(eos_ui_pad(&ui, &pattern, 5, true), "unmarking changes the pattern",
          __LINE__);
    check((pattern.pattern[ui.part].steps[5].flags & EOS_STEP_FILL) == 0,
          "fill flag cleared", __LINE__);

    eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
    check(!ui.fill_edit, "fill edit switches off", __LINE__);

    /* MASTER_FX marks slide steps the same way, one mode at a time. */
    eos_ui_button(&ui, &pattern, EOS_BTN_MASTER_FX, true);
    check(ui.slide_edit, "slide edit switches on", __LINE__);
    check(eos_ui_pad(&ui, &pattern, 7, true), "marking a slide step", __LINE__);
    check((pattern.pattern[ui.part].steps[7].flags & EOS_STEP_SLIDE) != 0,
          "slide flag set", __LINE__);

    eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
    check(ui.fill_edit && !ui.slide_edit, "fill takes over from slide",
          __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_TOUCH_SCALE, true);
    ui.layer = EOS_LAYER_PERFORM;

    check(!ui.gate_arp, "gate arp starts off", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_GATE_ARP, true);
    check(ui.gate_arp, "gate arp arms", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_GATE_ARP, true);
    check(!ui.gate_arp, "gate arp disarms", __LINE__);

    /* Chaining: SHIFT + pad appends the slot, PART_ERASE clears it. */
    ui.layer = EOS_LAYER_PATTERN;
    ui.browse_page = 0;
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    check(eos_ui_pad(&ui, &pattern, 4, true), "chain append changes pattern",
          __LINE__);
    check(pattern.chain_length == 1, "one chain entry", __LINE__);
    check(pattern.chain[0].pattern == 4, "chained slot recorded", __LINE__);
    check(pattern.chain[0].bars == 1, "chain entry is one bar", __LINE__);
    check(pattern.chain_active == 1, "chaining switches on", __LINE__);

    /* SHIFT + BAR sets how long that entry lasts. */
    check(eos_ui_button(&ui, &pattern, EOS_BTN_BAR_2, true),
          "bar count edit changes the pattern", __LINE__);
    check(pattern.chain[0].bars == 3, "three bars on the last entry",
          __LINE__);
    check(ui.browse_page == 0, "bar count does not move the browser",
          __LINE__);

    eos_ui_button(&ui, &pattern, EOS_BTN_ENTER, true);
    check(pattern.chain_active == 0, "shift enter toggles chaining off",
          __LINE__);

    eos_ui_button(&ui, &pattern, EOS_BTN_PART_ERASE, true);
    check(pattern.chain_length == 0, "erase clears the chain", __LINE__);
    check(pattern.chain_active == 0, "erase stops chaining", __LINE__);

    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, false);
    eos_ui_button(&ui, &pattern, EOS_BTN_EXIT, true);
    check(ui.layer == EOS_LAYER_PERFORM, "exit returns to perform", __LINE__);

    /* Parts wrap in both directions. */
    ui.part = 0;
    eos_ui_button(&ui, &pattern, EOS_BTN_PART_PREV, true);
    check(ui.part == EOS_PART_COUNT - 1, "prev wraps", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_PART_NEXT, true);
    check(ui.part == 0, "next wraps", __LINE__);
}

static uint32_t g_sync_calls;
static uint16_t g_sync_index;
static uint16_t g_sync_value;
static uint16_t g_probe_index;
static uint16_t g_probe_value;

static void _sync_sink(void *ctx, uint16_t index, uint16_t value) {

    g_sync_calls++;
    g_sync_index = index;
    g_sync_value = value;

    if (ctx != 0) {
        *(uint32_t *)ctx += 1;
    }
}

static void _probe_sink(void *ctx, uint16_t index, uint16_t value) {

    (void)ctx;

    if (index == g_probe_index) {
        g_probe_value = value;
    }
}

static void test_sync(void) {

    static t_eos_pattern pattern;
    t_eos_sync sync;
    uint32_t ctx_calls = 0;

    eos_patch_defaults(&pattern);
    eos_sync_init(&sync, _sync_sink, &ctx_calls);

    pattern.part[2].p[EOS_P_CUTOFF] = 512;
    g_sync_calls = 0;

    check(eos_sync_part(&sync, &pattern, 2) == EOS_PART_PARAM_COUNT,
          "sync sends every part param", __LINE__);
    check(g_sync_calls == EOS_PART_PARAM_COUNT, "sink saw every param", __LINE__);
    check(g_sync_index == ((2u << 8) | (EOS_PART_PARAM_COUNT - 1)),
          "sync packs the part index", __LINE__);
    check(ctx_calls == EOS_PART_PARAM_COUNT, "sink context passed", __LINE__);

    /* A single parameter reaches the right slot with the right value. */
    g_sync_calls = 0;
    eos_sync_part(&sync, &pattern, 1);
    check(g_sync_calls == EOS_PART_PARAM_COUNT, "part 1 synced", __LINE__);

    g_sync_calls = 0;
    check(eos_sync_all(&sync, &pattern) ==
              (uint32_t)EOS_PART_COUNT * EOS_PART_PARAM_COUNT,
          "sync all parts", __LINE__);
    check(g_sync_calls == (uint32_t)EOS_PART_COUNT * EOS_PART_PARAM_COUNT,
          "sink saw all parts", __LINE__);

    /* Master parameters map onto the master effect slots. */
    pattern.master[EOS_M_FX_TYPE] = EOS_FX_DELAY;
    pattern.master[EOS_M_FX_MIX] = 600;
    g_sync_calls = 0;

    check(eos_sync_master(&sync, &pattern) == 5, "five master params", __LINE__);
    check(g_sync_index == EOS_DSP_MFX_C_PARAM, "last master slot", __LINE__);

    g_sync_calls = 0;
    eos_sync_master(&sync, &pattern);
    (void)g_sync_calls;

    /* Values above the engine range are clamped, not wrapped. */
    pattern.part[0].p[EOS_P_AMP_LEVEL] = 5000;
    {
        t_eos_sync probe;

        g_probe_index = EOS_P_AMP_LEVEL;
        g_probe_value = 0;
        eos_sync_init(&probe, _probe_sink, 0);
        eos_sync_part(&probe, &pattern, 0);
        check(g_probe_value == EOS_PARAM_MAX, "clamped value", __LINE__);
    }

    /* A missing sink must not crash or claim work. */
    eos_sync_init(&sync, 0, 0);
    check(eos_sync_part(&sync, &pattern, 0) == 0, "no sink no work", __LINE__);
    check(eos_sync_all(&sync, &pattern) == 0, "no sink no work all", __LINE__);
    check(eos_sync_master(&sync, &pattern) == 0, "no sink no master", __LINE__);
}

#define TEST_RAM_PATTERN_SLOTS 250
#define TEST_RAM_STAGING TEST_RAM_PATTERN_SLOTS
#define TEST_RAM_BACKUP_BASE (TEST_RAM_STAGING + 1)
#define TEST_RAM_SLOTS (TEST_RAM_BACKUP_BASE + TEST_RAM_PATTERN_SLOTS)
#define TEST_RAM_SIZE (32 * 1024)

/* One backup per slot, as the card would have. The index needs to hold
 * more than 255, which is why it is not a uint8_t. */
static uint16_t _ram_bak_slot(uint8_t slot) {

    return (uint16_t)(TEST_RAM_BACKUP_BASE + slot);
}

struct t_eos_file {
    uint16_t slot;
};

typedef struct {
    uint32_t length;
    uint32_t pos;
    bool used;
    uint8_t data[TEST_RAM_SIZE];
} t_ram_slot;

static t_ram_slot g_ram[TEST_RAM_SLOTS];

/* What the card would say if it were nearly full, or failing. */
static uint64_t g_ram_free = 8u * 1024u * 1024u;
static int g_ram_write_budget = -1;
static bool g_ram_rename_fails;
static bool g_ram_remove_fails;
static bool g_ram_remove_missing_fails;
static int g_ram_lock_depth;
static bool g_ram_remove_saw_lock;

/* Which pattern a temporary in the staging slot belongs to, for the listing. */
static int g_ram_tmp_for = -1;

/* "/EOS/PAT_007.eospat", "...tmp" or "...bak": temporaries and backups
 * get their own slots so a listing can report them. */
static uint16_t _ram_slot_of(const char *path) {

    const char *name = strrchr(path, '/');
    uint16_t slot;

    name = (name != NULL) ? (name + 1) : path;

    slot = (uint16_t)(((name[4] - '0') * 100) + ((name[5] - '0') * 10) +
                      (name[6] - '0'));

    if (strstr(name, ".tmp") != NULL) {
        return TEST_RAM_STAGING;
    }

    if (strstr(name, ".bak") != NULL) {
        return _ram_bak_slot(slot);
    }

    return slot;
}

static t_eos_file *_ram_open(void *ctx, const char *path, bool write) {

    static struct t_eos_file file;
    uint16_t slot = _ram_slot_of(path);

    (void)ctx;

    if (write) {
        g_ram[slot].length = 0;
        g_ram[slot].used = true;
    } else if (!g_ram[slot].used) {
        return NULL;
    }

    if ((slot == TEST_RAM_STAGING) && (strstr(path, ".tmp") != NULL)) {
        g_ram_tmp_for = (int)(((path[9] - '0') * 100) + ((path[10] - '0') * 10) +
                              (path[11] - '0'));
    }

    g_ram[slot].pos = 0;
    file.slot = slot;

    return &file;
}

static int _ram_read(t_eos_file *file, uint8_t *data, uint32_t length) {

    t_ram_slot *slot = &g_ram[file->slot];

    if ((slot->pos + length) > slot->length) {
        return -1;
    }

    memcpy(data, &slot->data[slot->pos], length);
    slot->pos += length;

    return 0;
}

static int _ram_write(t_eos_file *file, const uint8_t *data, uint32_t length) {

    t_ram_slot *slot = &g_ram[file->slot];

    if ((slot->pos + length) > TEST_RAM_SIZE) {
        return -1;
    }

    if ((g_ram_write_budget >= 0) && (length > (uint32_t)g_ram_write_budget)) {
        return -1;
    }

    if (g_ram_write_budget >= 0) {
        g_ram_write_budget -= (int)length;
    }

    memcpy(&slot->data[slot->pos], data, length);
    slot->pos += length;

    if (slot->pos > slot->length) {
        slot->length = slot->pos;
    }

    return 0;
}

static int _ram_close(t_eos_file *file) {

    (void)file;

    return 0;
}

static bool _ram_exists(void *ctx, const char *path) {

    (void)ctx;

    return g_ram[_ram_slot_of(path)].used;
}

static int _ram_remove(void *ctx, const char *path) {

    uint16_t slot = _ram_slot_of(path);

    (void)ctx;

    if (g_ram_lock_depth > 0) {
        g_ram_remove_saw_lock = true;
    }

    if (g_ram_remove_fails) {
        return -1;
    }

    /* FatFS returns FR_NO_FILE for a missing file. A backend that does the
     * same must not make erase fail when only the backup is left. */
    if (g_ram_remove_missing_fails && !g_ram[slot].used) {
        return -1;
    }

    g_ram[slot].used = false;
    g_ram[slot].length = 0;

    if (slot == TEST_RAM_STAGING) {
        g_ram_tmp_for = -1;
    }

    return 0;
}

static int _ram_rename(void *ctx, const char *from, const char *to) {

    uint16_t src = _ram_slot_of(from);
    uint16_t dst = _ram_slot_of(to);

    (void)ctx;

    if (g_ram_rename_fails || !g_ram[src].used) {
        return -1;
    }

    /* f_rename returns FR_EXIST rather than replacing: the storage layer
     * moves the old file aside first, and this backend has to be as strict
     * as the card or the tests would prove nothing. */
    if (g_ram[dst].used && (src != dst)) {
        return -1;
    }

    memcpy(&g_ram[dst], &g_ram[src], sizeof(g_ram[0]));
    g_ram[dst].pos = 0;
    g_ram[src].used = false;
    g_ram[src].length = 0;

    return 0;
}

static int _ram_free_space(void *ctx, uint64_t *bytes) {

    (void)ctx;

    *bytes = g_ram_free;

    return 0;
}

static void _ram_lock(void *ctx) {

    (void)ctx;

    g_ram_lock_depth++;
}

static void _ram_unlock(void *ctx) {

    (void)ctx;

    if (g_ram_lock_depth > 0) {
        g_ram_lock_depth--;
    }
}

static int _ram_list(void *ctx, void (*visit)(void *user, const char *name),
                     void *user) {

    char name[32];
    int slot;

    (void)ctx;

    for (slot = 0; slot < TEST_RAM_PATTERN_SLOTS; slot++) {

        if (!g_ram[slot].used) {
            continue;
        }

        snprintf(name, sizeof(name), "PAT_%03d.eospat", slot);
        visit(user, name);
    }

    for (slot = 0; slot < TEST_RAM_PATTERN_SLOTS; slot++) {

        if (!g_ram[_ram_bak_slot((uint8_t)slot)].used) {
            continue;
        }

        snprintf(name, sizeof(name), "PAT_%03d.bak", slot);
        visit(user, name);
    }

    if (g_ram[TEST_RAM_STAGING].used && (g_ram_tmp_for >= 0)) {

        snprintf(name, sizeof(name), "PAT_%03d.tmp", g_ram_tmp_for);
        visit(user, name);
    }

    return 0;
}

static void test_storage(void) {

    static t_eos_pattern saved;
    static t_eos_pattern loaded;
    static const t_eos_storage storage = {
        "ram",
        _ram_open,
        _ram_read,
        _ram_write,
        _ram_close,
        _ram_exists,
        _ram_remove,
        _ram_rename,
        _ram_free_space,
        _ram_list,
        _ram_lock,
        _ram_unlock,
    };
    /* The shape every backend had before rename existed: it still works,
     * it just cannot save atomically. */
    static const t_eos_storage plain = {
        "plain", _ram_open, _ram_read, _ram_write,
        _ram_close, _ram_exists, _ram_remove,
        NULL, NULL, NULL,
        NULL, NULL,
    };
    /* An atomic backend that cannot answer exists: erase must refuse it. */
    static const t_eos_storage rename_only = {
        "rename-only", _ram_open, _ram_read, _ram_write,
        _ram_close, NULL, _ram_remove,
        _ram_rename, NULL, NULL,
        NULL, NULL,
    };

    eos_patch_defaults(&saved);
    saved.bpm = 143;
    saved.part[3].p[EOS_P_CUTOFF] = 700;
    saved.pattern[3].length = 32;
    saved.pattern[3].steps[5].flags |= EOS_STEP_ACTIVE;

    check(eos_storage_is_atomic(&storage), "ram backend saves atomically",
          __LINE__);
    check(!eos_storage_is_atomic(&plain), "plain backend does not", __LINE__);

    check(eos_storage_save_pattern(&storage, 0, 7, &saved) == 0,
          "pattern saves", __LINE__);
    check(eos_storage_has_pattern(&storage, 0, 7), "pattern exists", __LINE__);
    check(!g_ram[TEST_RAM_STAGING].used, "temporary renamed away", __LINE__);

    memset(&loaded, 0, sizeof(loaded));
    check(eos_storage_load_pattern(&storage, 0, 7, &loaded) == 0,
          "pattern loads", __LINE__);
    check(loaded.bpm == 143, "bpm survives", __LINE__);
    check(loaded.part[3].p[EOS_P_CUTOFF] == 700, "param survives", __LINE__);
    check(loaded.pattern[3].length == 32, "length survives", __LINE__);
    check((loaded.pattern[3].steps[5].flags & EOS_STEP_ACTIVE) != 0,
          "step survives", __LINE__);

    /* A corrupt file must leave the live pattern alone, not reset it. */
    {
        static t_eos_pattern untouched;

        memcpy(&untouched, &loaded, sizeof(untouched));
        g_ram[7].data[20] ^= 0xff;
        check(eos_storage_load_pattern(&storage, 0, 7, &loaded) != 0,
              "corrupt load refused", __LINE__);
        check(memcmp(&loaded, &untouched, sizeof(loaded)) == 0,
              "corrupt load leaves pattern", __LINE__);
        g_ram[7].data[20] ^= 0xff;
    }

    check(!eos_storage_has_pattern(&storage, 0, 6), "empty slot empty", __LINE__);
    check(eos_storage_load_pattern(&storage, 0, 6, &loaded) < 0,
          "missing slot refused", __LINE__);
    check(eos_storage_erase_pattern(&storage, 0, 7) == 0, "erase works", __LINE__);
    check(!eos_storage_has_pattern(&storage, 0, 7), "erased slot empty", __LINE__);

    /* A slot the pattern file naming does not reach is refused, not folded
     * onto another slot. */
    check(eos_storage_save_pattern(&storage, 0, 250, &saved) ==
              EOS_STORAGE_E_ARG,
          "slot 250 refused", __LINE__);
    check(eos_storage_load_pattern(&storage, 0, 250, &loaded) ==
              EOS_STORAGE_E_ARG,
          "slot 250 cannot load", __LINE__);
    check(!eos_storage_has_pattern(&storage, 0, 250), "slot 250 does not exist",
          __LINE__);
    check(eos_storage_erase_pattern(&storage, 0, 250) == EOS_STORAGE_E_ARG,
          "slot 250 cannot erase", __LINE__);

    /* A save that fails half way leaves the file that was already there. */
    check(eos_storage_save_pattern(&storage, 0, 9, &saved) == 0,
          "second slot saves", __LINE__);

    {
        t_eos_pattern newer;

        eos_patch_defaults(&newer);
        newer.bpm = 90;

        g_ram_write_budget = 64;
        check(eos_storage_save_pattern(&storage, 0, 9, &newer) ==
                  EOS_STORAGE_E_IO,
              "a short write fails the save", __LINE__);
        g_ram_write_budget = -1;

        check(!g_ram[TEST_RAM_STAGING].used, "failed save cleans up", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 9, &loaded) == 0,
              "the old pattern still loads", __LINE__);
        check(loaded.bpm == 143, "and it is the old one", __LINE__);
    }

    /* A rename that fails is a failed save, not a corrupt one. */
    {
        t_eos_pattern newer;

        eos_patch_defaults(&newer);
        newer.bpm = 80;

        g_ram_rename_fails = true;
        check(eos_storage_save_pattern(&storage, 0, 9, &newer) ==
                  EOS_STORAGE_E_IO,
              "a failed rename fails the save", __LINE__);
        g_ram_rename_fails = false;

        check(!g_ram[TEST_RAM_STAGING].used, "rename failure cleans up",
              __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 9, &loaded) == 0,
              "the old pattern still loads after rename failure", __LINE__);
        check(loaded.bpm == 143, "and it is still the old one", __LINE__);
    }

    /* Saving over a slot that already exists: f_rename refuses to replace,
     * so the save has to move the old file aside first. */
    {
        t_eos_pattern newer;

        check(eos_storage_save_pattern(&storage, 0, 13, &saved) == 0,
              "slot 13 saves", __LINE__);

        eos_patch_defaults(&newer);
        newer.bpm = 81;

        check(eos_storage_save_pattern(&storage, 0, 13, &newer) == 0,
              "a save replaces an existing pattern", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 13, &loaded) == 0,
              "the replaced pattern loads", __LINE__);
        check(loaded.bpm == 81, "the new pattern is on the card", __LINE__);
        check(!g_ram[_ram_bak_slot(13)].used, "the backup is removed", __LINE__);
        check(!g_ram[TEST_RAM_STAGING].used, "no temporary is left", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 13) == 0,
              "slot 13 cleans up", __LINE__);
    }

    /* Power cut between moving the old pattern aside and renaming the new
     * one in: only a backup is left, and recovery restores it. */
    {
        check(eos_storage_save_pattern(&storage, 0, 11, &saved) == 0,
              "slot 11 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_011.eospat", "/EOS/PAT_011.bak") == 0,
              "an interrupted save leaves a backup", __LINE__);
        check(!eos_storage_has_pattern(&storage, 0, 11),
              "the pattern is missing", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery runs", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 11),
              "the backup is the pattern again", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 11, &loaded) == 0,
              "the recovered pattern loads", __LINE__);
        check(loaded.bpm == 143, "and it is the old one", __LINE__);
        check(!g_ram[_ram_bak_slot(11)].used, "the backup is consumed", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 11) == 0,
              "slot 11 cleans up", __LINE__);
    }

    /* A backup beside a live pattern is stale: the pattern won, the backup
     * goes. */
    {
        check(eos_storage_save_pattern(&storage, 0, 12, &saved) == 0,
              "slot 12 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_012.eospat", "/EOS/PAT_012.bak") == 0,
              "a stale backup is staged", __LINE__);
        check(eos_storage_save_pattern(&storage, 0, 12, &saved) == 0,
              "a leftover backup does not block the next save", __LINE__);
        check(g_ram[_ram_bak_slot(12)].used,
              "the only copy is kept while the new one is written", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery runs again", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 12),
              "the live pattern survives", __LINE__);
        check(!g_ram[_ram_bak_slot(12)].used,
              "recovery clears the now stale backup", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 12) == 0,
              "slot 12 cleans up", __LINE__);
    }

    /* Erasing a slot takes its backup with it: otherwise recovery would
     * rename the backup back and the erased pattern would return. */
    {
        check(eos_storage_save_pattern(&storage, 0, 14, &saved) == 0,
              "slot 14 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_014.eospat", "/EOS/PAT_014.bak") == 0,
              "slot 14 gets a backup", __LINE__);

        g_ram_remove_missing_fails = true;
        g_ram_lock_depth = 0;
        g_ram_remove_saw_lock = false;
        check(eos_storage_erase_pattern(&storage, 0, 14) == 0,
              "erase succeeds on an empty slot with a backup", __LINE__);
        g_ram_remove_missing_fails = false;
        check(g_ram_remove_saw_lock, "erase holds the storage lock", __LINE__);
        check(g_ram_lock_depth == 0, "erase releases the storage lock",
              __LINE__);
        check(!g_ram[_ram_bak_slot(14)].used, "erase takes the backup",
              __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery after erase", __LINE__);
        check(!eos_storage_has_pattern(&storage, 0, 14),
              "the erased pattern does not come back", __LINE__);
    }

    /* If the backup cannot be removed, erase must fail before it touches the
     * live pattern; otherwise the backup would restore the erased pattern. */
    {
        check(eos_storage_save_pattern(&storage, 0, 18, &saved) == 0,
              "slot 18 saves", __LINE__);
        memcpy(&g_ram[_ram_bak_slot(18)], &g_ram[18], sizeof(g_ram[0]));
        g_ram[_ram_bak_slot(18)].pos = 0;

        g_ram_lock_depth = 0;
        g_ram_remove_saw_lock = false;
        g_ram_remove_fails = true;
        check(eos_storage_erase_pattern(&storage, 0, 18) ==
                  EOS_STORAGE_E_IO,
              "an unremovable backup fails the erase", __LINE__);
        g_ram_remove_fails = false;

        check(g_ram_remove_saw_lock,
              "a failed erase held the storage lock", __LINE__);
        check(g_ram_lock_depth == 0,
              "a failed erase releases the storage lock", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 18),
              "the live pattern survives that failure", __LINE__);
        check(g_ram[_ram_bak_slot(18)].used,
              "and the backup is still there", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 18) == 0,
              "slot 18 erases once the backup can go", __LINE__);
        check(!g_ram[_ram_bak_slot(18)].used, "slot 18 takes its backup",
              __LINE__);
    }

    /* A temporary left by an interrupted save is not a pattern, and
     * recovery removes it. */
    {
        t_eos_file *temp = _ram_open(0, "/EOS/PAT_015.tmp", true);

        check(temp != NULL, "a stray temporary can be written", __LINE__);
        (void)_ram_close(temp);
        check(g_ram[TEST_RAM_STAGING].used, "the temporary exists", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery cleans temporaries", __LINE__);
        check(!g_ram[TEST_RAM_STAGING].used, "the temporary is gone", __LINE__);
        check(!eos_storage_has_pattern(&storage, 0, 15),
              "a temporary is not a pattern", __LINE__);
    }

    /* The backup is the only copy: a save that cannot complete must leave
     * it alone, and recovery must bring the pattern back. */
    {
        t_eos_pattern newer;

        check(eos_storage_save_pattern(&storage, 0, 16, &saved) == 0,
              "slot 16 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_016.eospat", "/EOS/PAT_016.bak") == 0,
              "slot 16 is a backup only", __LINE__);

        eos_patch_defaults(&newer);
        newer.bpm = 90;

        g_ram_rename_fails = true;
        check(eos_storage_save_pattern(&storage, 0, 16, &newer) ==
                  EOS_STORAGE_E_IO,
              "a failed save in that state fails", __LINE__);
        g_ram_rename_fails = false;

        check(g_ram[_ram_bak_slot(16)].used,
              "and it does not eat the only copy", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery after the failure", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 16),
              "the last copy becomes the pattern", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 16, &loaded) == 0,
              "the recovered pattern loads", __LINE__);
        check(loaded.bpm == 143, "and it is the old one", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 16) == 0,
              "slot 16 cleans up", __LINE__);
    }

    /* A stale backup that cannot be removed fails the save with the live
     * pattern intact, rather than racing the rename into FR_EXIST. */
    {
        check(eos_storage_save_pattern(&storage, 0, 17, &saved) == 0,
              "slot 17 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_017.eospat", "/EOS/PAT_017.bak") == 0,
              "slot 17 gets a backup", __LINE__);
        check(eos_storage_save_pattern(&storage, 0, 17, &saved) == 0,
              "slot 17 saves again", __LINE__);

        g_ram_remove_fails = true;
        check(eos_storage_save_pattern(&storage, 0, 17, &saved) ==
                  EOS_STORAGE_E_IO,
              "an unremovable stale backup fails the save", __LINE__);
        g_ram_remove_fails = false;

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 17, &loaded) == 0,
              "the live pattern survives that failure", __LINE__);

        check(eos_storage_save_pattern(&storage, 0, 17, &saved) == 0,
              "and saves once the backup can be removed", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 17) == 0,
              "slot 17 cleans up", __LINE__);
    }

    /* A card with no room is refused before anything is written. */
    {
        t_eos_pattern newer;

        eos_patch_defaults(&newer);
        newer.bpm = 70;

        g_ram_free = 1024;
        check(eos_storage_save_pattern(&storage, 0, 9, &newer) ==
                  EOS_STORAGE_E_NOSPACE,
              "a full card is refused", __LINE__);
        g_ram_free = 8u * 1024u * 1024u;

        check(!eos_storage_has_pattern(&storage, 0, 10),
              "a refused save writes nothing", __LINE__);
    }

    /* Space is readable when the backend offers it. */
    {
        uint64_t free_bytes = 0;

        check(eos_storage_free_space(&storage, 0, &free_bytes),
              "free space is readable", __LINE__);
        check(free_bytes == g_ram_free, "free space is the backend's", __LINE__);
        check(!eos_storage_free_space(&plain, 0, &free_bytes),
              "a backend without it says so", __LINE__);
    }

    /* The slot map says which files exist without opening 250 of them. */
    {
        uint8_t map[(TEST_RAM_PATTERN_SLOTS + 7) / 8];
        size_t i;
        unsigned bits = 0;

        check(eos_storage_save_pattern(&storage, 0, 0, &saved) == 0,
              "slot 0 saves", __LINE__);
        check(eos_storage_save_pattern(&storage, 0, 249, &saved) == 0,
              "slot 249 saves", __LINE__);

        memset(map, 0, sizeof(map));
        check(eos_storage_pattern_map(&storage, 0, map, sizeof(map)) == 0,
              "the map lists", __LINE__);

        check((map[0] & 1u) != 0, "slot 0 is set", __LINE__);
        check((map[9 >> 3] & (1u << (9 & 7))) != 0, "slot 9 is set",
              __LINE__);
        check((map[249 >> 3] & (1u << (249 & 7))) != 0, "slot 249 is set",
              __LINE__);
        check((map[1] & 1u) == 0, "a gap is not set", __LINE__);

        for (i = 0; i < sizeof(map); i++) {
            unsigned j;

            for (j = 0; j < 8; j++) {
                bits += (map[i] >> j) & 1u;
            }
        }

        check(bits == 3, "exactly three slots are marked", __LINE__);
        check(eos_storage_pattern_map(&storage, 0, map, 2) ==
                  EOS_STORAGE_E_ARG,
              "a short map is refused", __LINE__);
        check(eos_storage_pattern_map(&plain, 0, map, sizeof(map)) ==
                  EOS_STORAGE_E_ARG,
              "a backend that cannot list says so", __LINE__);
    }

    /* A backend without rename still saves and loads, without atomicity. */
    check(eos_storage_save_pattern(&plain, 0, 3, &saved) == 0,
          "plain backend saves", __LINE__);
    check(eos_storage_has_pattern(&plain, 0, 3), "plain backend exists",
          __LINE__);
    check(eos_storage_erase_pattern(&plain, 0, 3) == 0,
          "plain backend erases", __LINE__);
    check(!eos_storage_has_pattern(&plain, 0, 3),
          "plain backend erase removes the pattern", __LINE__);

    /* An atomic backend that cannot answer exists cannot remove a backup
     * safely, so erase refuses it rather than claiming success. */
    check(eos_storage_erase_pattern(&rename_only, 0, 3) ==
              EOS_STORAGE_E_ARG,
          "an atomic backend without exists refuses erase", __LINE__);

    /* Sample sources live beside the patterns. */
    {
        char path[EOS_STORAGE_PATH_LEN];

        eos_storage_sample_path(path, sizeof(path), 7);
        check(strcmp(path, "/EOS/SMP_007.wav") == 0, "sample path", __LINE__);

        eos_storage_sample_path(path, sizeof(path), 249);
        check(strcmp(path, "/EOS/SMP_249.wav") == 0, "sample path 249", __LINE__);

        eos_storage_path(path, sizeof(path), 42);
        check(strcmp(path, "/EOS/PAT_042.eospat") == 0, "pattern path", __LINE__);

        eos_storage_temp_path(path, sizeof(path), 42);
        check(strcmp(path, "/EOS/PAT_042.tmp") == 0, "temporary path", __LINE__);
    }

    /* A bad backend is refused rather than dereferenced. */
    check(eos_storage_save_pattern(NULL, 0, 0, &saved) < 0, "no backend", __LINE__);
    check(eos_storage_load_pattern(NULL, 0, 0, &loaded) < 0, "no backend load",
          __LINE__);
}

static void test_dsp_guard(void) {

    t_dsp_guard guard;

    memset(&guard, 0, sizeof(guard));

    /* Nothing outstanding: no overrun, at any time. */
    check(!dev_dsp_guard_overrun(&guard, 0), "an idle guard never overruns",
          __LINE__);
    check(!dev_dsp_guard_overrun(NULL, 0), "a null guard is not a crash",
          __LINE__);
    dev_dsp_guard_required(NULL, 0, 100);
    dev_dsp_guard_received(NULL);

    /* A reply that arrives in time: no overrun, even much later. */
    dev_dsp_guard_required(&guard, 1000, 100);
    check(!dev_dsp_guard_overrun(&guard, 1099), "not before the limit",
          __LINE__);
    check(!dev_dsp_guard_overrun(&guard, 1100),
          "an answer on the limit is in time", __LINE__);
    dev_dsp_guard_received(&guard);
    check(!dev_dsp_guard_overrun(&guard, 99999),
          "an answered request is closed", __LINE__);

    /* The overrun path: past the limit the guard fires, once, and forgets
     * the outstanding request so the channel can be aborted and reused. */
    dev_dsp_guard_required(&guard, 2000, 100);
    check(!dev_dsp_guard_overrun(&guard, 2100), "still on the limit", __LINE__);
    check(dev_dsp_guard_overrun(&guard, 2101), "past the limit it overruns",
          __LINE__);
    check(!dev_dsp_guard_overrun(&guard, 2102), "and only once", __LINE__);

    /* Two requests, one answer: one is still waiting, and the deadline is
     * the later request's. */
    dev_dsp_guard_required(&guard, 3000, 100);
    dev_dsp_guard_required(&guard, 3050, 100);
    dev_dsp_guard_received(&guard);
    check(!dev_dsp_guard_overrun(&guard, 3150),
          "one answer is not both answers", __LINE__);
    check(dev_dsp_guard_overrun(&guard, 3151),
          "the later request is the one that times out", __LINE__);

    /* The millisecond counter wraps every 49 days; the deadline must not
     * fire on the wrap. */
    dev_dsp_guard_required(&guard, 0xfffffff0u, 32);
    check(!dev_dsp_guard_overrun(&guard, 0x00000010u),
          "32 ms across the wrap is in time", __LINE__);
    check(dev_dsp_guard_overrun(&guard, 0x00000011u),
          "33 ms across the wrap is not", __LINE__);

    /* A zero limit allows one millisecond, then overruns. */
    dev_dsp_guard_required(&guard, 500, 0);
    check(!dev_dsp_guard_overrun(&guard, 500),
          "a zero limit at the same millisecond is in time", __LINE__);
    check(dev_dsp_guard_overrun(&guard, 501),
          "a zero limit expires the next millisecond", __LINE__);

    /* An answer that arrives after the abort cannot rearm anything or take
     * the count below zero. */
    dev_dsp_guard_received(&guard);
    check(!dev_dsp_guard_overrun(&guard, 600),
          "a stray answer does not rearm the guard", __LINE__);
}

static void test_live(void) {

    t_eos_live_ring ring;
    t_eos_live_entry out[4];
    uint8_t i;

    eos_live_init(&ring);
    check(eos_live_pending(&ring) == 0, "live ring empty", __LINE__);

    check(eos_live_note_on(&ring, 3, 60, 100), "note on queued", __LINE__);
    check(eos_live_pending(&ring) == 1, "one pending", __LINE__);

    /* Velocity zero is a release, not a silent note. */
    check(eos_live_note_on(&ring, 3, 60, 0), "vel 0 is a release", __LINE__);
    check(eos_live_pending(&ring) == 2, "release queued", __LINE__);

    check(eos_live_drain(&ring, out, 1) == 1, "drain one", __LINE__);
    check(out[0].on == 1, "first is note on", __LINE__);
    check(out[0].part == 3, "part kept", __LINE__);
    check(out[0].note == 60, "note kept", __LINE__);
    check(out[0].vel == 100, "velocity kept", __LINE__);

    check(eos_live_drain(&ring, out, 4) == 1, "drain rest", __LINE__);
    check(out[0].on == 0, "second is release", __LINE__);
    check(eos_live_drain(&ring, out, 4) == 0, "drained", __LINE__);

    /* Overflow drops the newest event instead of a waiting release. */
    for (i = 0; i < EOS_LIVE_RING; i++) {
        check(eos_live_note_off(&ring, 0, (uint8_t)i), "queue release", __LINE__);
    }
    check(eos_live_pending(&ring) == EOS_LIVE_RING, "ring full", __LINE__);
    check(!eos_live_note_on(&ring, 0, 1, 1), "full ring refuses", __LINE__);

    check(eos_live_drain(&ring, out, 4) == 4, "drain capped", __LINE__);
    check(out[0].note == 0, "order kept", __LINE__);

    check(!eos_live_note_on(&ring, EOS_PART_COUNT, 1, 1),
          "bad part refused", __LINE__);
    check(!eos_live_note_on(&ring, 0, 200, 1), "bad note refused", __LINE__);

    /* Pads are chromatic from C3. */
    check(eos_ui_note_of(0) == 48, "pad 1 is C3", __LINE__);
    check(eos_ui_note_of(15) == 63, "pad 16 is D#4", __LINE__);

    /* Keys without latch: press sounds, release stops. */
    {
        static t_eos_pattern pattern;
        t_eos_ui ui;
        uint8_t note = 0;
        bool on = false;

        eos_ui_init(&ui);
        eos_patch_defaults(&pattern);

        check(eos_ui_key(&ui, 4, true, &note, &on), "key press is an event",
              __LINE__);
        check(on && (note == 52), "press starts the right note", __LINE__);
        check(eos_ui_key(&ui, 4, false, &note, &on), "release is an event",
              __LINE__);
        check(!on, "release stops the note", __LINE__);

        /* Latch: the release is swallowed, the second press stops it. */
        eos_ui_button(&ui, &pattern, EOS_BTN_CHORD, true);
        check(ui.chord_latch, "chord latches", __LINE__);

        check(eos_ui_key(&ui, 7, true, &note, &on), "latched press", __LINE__);
        check(on && (note == 55), "latched note", __LINE__);
        check(!eos_ui_key(&ui, 7, false, &note, &on),
              "release swallowed while latched", __LINE__);
        check(eos_ui_key(&ui, 7, true, &note, &on), "second press releases",
              __LINE__);
        check(!on, "second press sends note off", __LINE__);

        eos_ui_button(&ui, &pattern, EOS_BTN_CHORD, true);
        check(!ui.chord_latch, "chord toggles off", __LINE__);
    }
}

static uint32_t g_up_chunks;
static uint32_t g_up_bytes;
static uint32_t g_up_address;
static uint32_t g_up_allow = 0xffffffffu;

static bool _upload_sink(void *ctx, uint32_t address, const uint32_t *words,
                         uint16_t count) {

    (void)ctx;
    (void)words;

    if (g_up_chunks >= g_up_allow) {
        return false;
    }

    g_up_chunks++;
    g_up_bytes += (uint32_t)count * 4u;
    g_up_address = address;

    return true;
}

static void test_sample(void) {

    static int16_t pcm[3000];
    uint8_t bytes[sizeof(t_eos_sample_header)];
    t_eos_sample_header header;
    t_eos_sample_header parsed;
    t_eos_sample sample;
    uint32_t i;

    for (i = 0; i < 3000; i++) {
        pcm[i] = (int16_t)(i * 7);
    }

    memset(&header, 0, sizeof(header));
    header.magic = EOS_SAMPLE_MAGIC;
    header.version = EOS_SAMPLE_VERSION;
    header.channels = 1;
    header.root_note = 60;
    header.rate = 48000;
    header.frames = 3000;
    header.loop_start = 100;
    header.loop_end = 2900;
    header.crc = eos_sample_crc(pcm, 3000);
    memcpy(header.name, "KICK", 4);

    check(sizeof(t_eos_sample_header) == 44, "header is 44 bytes", __LINE__);
    check(eos_sample_header_write(bytes, sizeof(bytes), &header) == 44,
          "header writes", __LINE__);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == 0,
          "header reads", __LINE__);
    check(parsed.magic == header.magic, "magic survives", __LINE__);
    check(parsed.frames == 3000, "frames survive", __LINE__);
    check(parsed.rate == 48000, "rate survives", __LINE__);
    check(memcmp(parsed.name, "KICK", 4) == 0, "name survives", __LINE__);

    sample.header = parsed;
    sample.pcm = pcm;
    sample.samples = 3000;
    check(eos_sample_verify(&sample), "crc verifies", __LINE__);

    parsed.crc ^= 1u;
    sample.header = parsed;
    check(!eos_sample_verify(&sample), "bad crc rejected", __LINE__);
    parsed.crc ^= 1u;

    /* Header validation rejects what the engine cannot play. */
    bytes[0] = 0;
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -2,
          "bad magic", __LINE__);

    eos_sample_header_write(bytes, sizeof(bytes), &header);
    header.channels = 3;
    eos_sample_header_write(bytes, sizeof(bytes), &header);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -4,
          "bad channels", __LINE__);

    header.channels = 1;
    header.frames = 0;
    eos_sample_header_write(bytes, sizeof(bytes), &header);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -5,
          "no frames", __LINE__);

    header.frames = 3000;
    header.loop_end = 4000;
    eos_sample_header_write(bytes, sizeof(bytes), &header);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -6,
          "loop past end", __LINE__);

    /* Upload: 3000 samples is 6000 bytes, in 4096 and 1904 byte chunks. */
    g_up_chunks = 0;
    g_up_bytes = 0;
    g_up_allow = 0xffffffffu;
    check(eos_sample_upload(_upload_sink, 0, 0x100000, pcm, 3000) == 6000,
          "upload covers the sample", __LINE__);
    check(g_up_chunks == 2, "two chunks", __LINE__);
    check(g_up_bytes == 6000, "chunk bytes add up", __LINE__);
    check(g_up_address == 0x101000, "second chunk address", __LINE__);

    /* An odd sample count is padded to a whole word. */
    g_up_chunks = 0;
    check(eos_sample_upload(_upload_sink, 0, 0x200000, pcm, 3) == 8,
          "odd count padded", __LINE__);
    check(g_up_chunks == 1, "one padded chunk", __LINE__);

    /* A refused chunk stops the upload where it is. */
    g_up_chunks = 0;
    g_up_allow = 1;
    check(eos_sample_upload(_upload_sink, 0, 0x300000, pcm, 3000) == 4096,
          "refused chunk stops upload", __LINE__);
    check(g_up_chunks == 1, "only one chunk accepted", __LINE__);

    g_up_allow = 0xffffffffu;
    check(eos_sample_upload(_upload_sink, 0, 0x300000 + 4096, pcm + 2048,
                            952) == 1904,
          "upload resumes", __LINE__);
}

static void test_sample_bank(void) {

    static t_eos_sample_bank bank;
    static int16_t mono[16];
    static int16_t stereo[16];
    uint32_t i;

    for (i = 0; i < 16; i++) {
        mono[i] = (int16_t)(i * 1000);
    }

    for (i = 0; i < 8; i++) {
        stereo[i * 2] = (int16_t)(i * 1000);
        stereo[(i * 2) + 1] = (int16_t)(-(int16_t)i * 1000);
    }

    eos_sample_bank_init(&bank);
    check(!eos_sample_bank_used(&bank, 0), "bank starts empty", __LINE__);

    check(eos_sample_bank_set(&bank, 0, mono, 16, 48000, 4, 12, 1, 60),
          "slot set", __LINE__);
    check(eos_sample_bank_used(&bank, 0), "slot used", __LINE__);

    check(fabsf(eos_sample_bank_read(&bank, 0, 0, 0.0f, false)) < 1e-6f,
          "first frame", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 0, 0, 2.5f, false) -
                (2500.0f / 32768.0f)) < 1e-4f,
          "interpolates between frames", __LINE__);

    /* Looping wraps inside the loop points: 13 is 5 in a 4..12 loop. */
    check(fabsf(eos_sample_bank_read(&bank, 0, 0, 13.0f, true) -
                (5000.0f / 32768.0f)) < 1e-4f,
          "loop wraps", __LINE__);
    check(eos_sample_bank_read(&bank, 0, 0, 20.0f, false) == 0.0f,
          "past the end is silent", __LINE__);

    /* Zero loop end means the whole sample loops. */
    check(eos_sample_bank_set(&bank, 1, mono, 16, 48000, 0, 0, 1, 60),
          "open loop set", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 1, 0, 15.5f, true)) > 1e-4f,
          "open loop reads", __LINE__);

    /* Geometry that would read another sample is refused. */
    check(!eos_sample_bank_set(&bank, 2, mono, 16, 48000, 10, 5, 1, 60),
          "loop inverted refused", __LINE__);
    check(!eos_sample_bank_set(&bank, 2, mono, 16, 48000, 0, 17, 1, 60),
          "loop past end refused", __LINE__);
    check(!eos_sample_bank_set(&bank, 2, mono, 0, 48000, 0, 0, 1, 60),
          "empty sample refused", __LINE__);
    check(!eos_sample_bank_set(&bank, 2, mono, 16, 48000, 0, 16, 3, 60),
          "bad channels refused", __LINE__);

    /* Stereo keeps its channels apart. */
    check(eos_sample_bank_set(&bank, 3, stereo, 8, 48000, 0, 8, 2, 60),
          "stereo set", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 3, 0, 4.0f, false) -
                (4000.0f / 32768.0f)) < 1e-4f,
          "left channel", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 3, 1, 4.0f, false) +
                (4000.0f / 32768.0f)) < 1e-4f,
          "right channel", __LINE__);

    eos_sample_bank_clear(&bank, 0);
    check(!eos_sample_bank_used(&bank, 0), "slot cleared", __LINE__);
    check(!eos_sample_bank_used(&bank, EOS_SAMPLE_BANK_SLOTS),
          "slot range checked", __LINE__);
    check(eos_sample_bank_read(&bank, 0, 0, 0.0f, false) == 0.0f,
          "empty slot silent", __LINE__);
}

static void test_sample_arena(void) {

    static t_eos_sample_registry registry;
    static t_eos_sample_bank bank;
    static int16_t arena[4096];
    t_eos_sample_header header;
    uint32_t first;
    uint32_t second;
    uint32_t i;

    memset(&header, 0, sizeof(header));
    header.magic = EOS_SAMPLE_MAGIC;
    header.version = EOS_SAMPLE_VERSION;
    header.channels = 1;
    header.rate = 48000;
    header.frames = 100;
    header.loop_end = 100;
    header.root_note = 60;

    check(eos_sample_bytes(&header) == 200, "bytes are word aligned",
          __LINE__);

    eos_sample_registry_init(&registry);
    check(registry.seq == 1, "init bumps the sequence", __LINE__);

    first = eos_sample_arena_alloc(&registry, 200);
    check(first == 4, "first sample starts after the guard word", __LINE__);
    check(eos_sample_register(&registry, 0, &header, first), "registers",
          __LINE__);
    check(registry.seq == 2, "register bumps the sequence", __LINE__);

    second = eos_sample_arena_alloc(&registry, 200);
    check(second == 204, "second sample packs after the first", __LINE__);

    /* Freeing the first sample lets the next one reuse the gap. */
    eos_sample_unregister(&registry, 0);
    check(eos_sample_arena_alloc(&registry, 200) == 4, "gap is reused",
          __LINE__);

    check(eos_sample_arena_alloc(&registry, EOS_SAMPLE_ARENA_BYTES) == 0,
          "oversize refused", __LINE__);
    check(!eos_sample_register(&registry, 0, &header, 0), "offset 0 refused",
          __LINE__);
    check(!eos_sample_register(&registry, 0, &header, EOS_SAMPLE_ARENA_BYTES),
          "past the arena refused", __LINE__);

    /* Bank rebuilding reads the PCM at its offset in the arena. */
    eos_sample_registry_init(&registry);
    header.frames = 16;
    header.loop_end = 16;

    for (i = 0; i < 16; i++) {
        arena[2 + i] = (int16_t)(i * 1000);
    }

    check(eos_sample_register(&registry, 5, &header, 4), "register at offset 4",
          __LINE__);

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_apply(&bank, &registry, arena) == 1,
          "one slot applied", __LINE__);
    check(eos_sample_bank_used(&bank, 5), "applied slot is used", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 5, 0, 3.0f, false) -
                (3000.0f / 32768.0f)) < 1e-4f,
          "applied slot reads its PCM", __LINE__);
    check(!eos_sample_bank_used(&bank, 0), "unused slot stays empty", __LINE__);
}

typedef struct {
    const uint8_t *data;
    uint32_t length;
    uint32_t pos;
} t_mem_source;

static int _mem_read(void *ctx, uint8_t *out, uint32_t length) {

    t_mem_source *source = (t_mem_source *)ctx;

    if ((source->pos + length) > source->length) {
        return -1;
    }

    memcpy(out, &source->data[source->pos], length);
    source->pos += length;

    return 0;
}

static void _put_le16(uint8_t *out, uint16_t value) {

    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
}

static void _put_le32(uint8_t *out, uint32_t value) {

    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
    out[2] = (uint8_t)((value >> 16) & 0xff);
    out[3] = (uint8_t)((value >> 24) & 0xff);
}

static uint32_t _make_wav(uint8_t *out, uint32_t frames, uint8_t channels,
                          uint8_t bits, uint32_t extra_chunk) {

    uint32_t data_bytes = frames * channels * 2u;
    uint32_t total = 12u + 24u + data_bytes + extra_chunk;
    uint32_t pos = 0;
    uint32_t i;

    memcpy(&out[pos], "RIFF", 4);
    _put_le32(&out[pos + 4], total - 8u);
    memcpy(&out[pos + 8], "WAVE", 4);
    pos += 12;

    memcpy(&out[pos], "fmt ", 4);
    _put_le32(&out[pos + 4], 16);
    _put_le16(&out[pos + 8], 1);
    _put_le16(&out[pos + 10], channels);
    _put_le32(&out[pos + 12], 48000);
    _put_le32(&out[pos + 16], 48000u * channels * 2u);
    _put_le16(&out[pos + 20], (uint16_t)(channels * 2u));
    _put_le16(&out[pos + 22], bits);
    pos += 24;

    if (extra_chunk != 0) {
        memcpy(&out[pos], "LIST", 4);
        _put_le32(&out[pos + 4], extra_chunk - 8u);
        memset(&out[pos + 8], 0, extra_chunk - 8u);
        pos += extra_chunk;
    }

    memcpy(&out[pos], "data", 4);
    _put_le32(&out[pos + 4], data_bytes);
    pos += 8;

    for (i = 0; i < data_bytes; i += 2u) {
        _put_le16(&out[pos + i], (uint16_t)((i / 2u) * 11u));
    }

    return pos + data_bytes;
}

static uint32_t g_wav_sent_bytes;
static uint32_t g_wav_words;
static uint32_t g_wav_first_word;

static bool _wav_sink(void *ctx, uint32_t address, const uint32_t *words,
                      uint16_t count) {

    (void)ctx;
    (void)address;

    if (g_wav_words == 0) {
        g_wav_first_word = words[0];
    }

    g_wav_words += count;
    g_wav_sent_bytes += (uint32_t)count * 4u;

    return true;
}

static void test_wav(void) {

    static uint8_t wav[4096];
    static int16_t pcm[1000];
    t_mem_source source;
    t_eos_wav_info info;
    t_eos_sample_header header;
    uint32_t length;
    uint32_t i;

    length = _make_wav(wav, 1000, 1, 16, 0);
    check(length == 44u + 2000u, "canonical wav size", __LINE__);

    source.data = wav;
    source.length = length;
    source.pos = 0;

    check(eos_wav_parse(_mem_read, &source, &info) == 0, "wav parses", __LINE__);
    check(info.rate == 48000, "rate", __LINE__);
    check(info.channels == 1, "channels", __LINE__);
    check(info.frames == 1000, "frames", __LINE__);
    check(info.data_bytes == 2000, "data bytes", __LINE__);

    /* A LIST chunk before the data must be skipped, not mistaken for PCM. */
    length = _make_wav(wav, 100, 1, 16, 18);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == 0, "list chunk skipped",
          __LINE__);
    check(info.frames == 100, "frames after list", __LINE__);

    /* Formats the engine cannot play are refused. */
    length = _make_wav(wav, 100, 1, 8, 0);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -5, "8 bit refused",
          __LINE__);

    length = _make_wav(wav, 100, 3, 16, 0);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -5, "3 channels refused",
          __LINE__);

    wav[0] = 'X';
    length = _make_wav(wav, 100, 1, 16, 0);
    wav[0] = 'X';
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -3, "bad riff refused",
          __LINE__);

    /* Import streams the PCM and produces a header that matches it. */
    length = _make_wav(wav, 1000, 1, 16, 0);

    for (i = 0; i < 1000; i++) {
        pcm[i] = (int16_t)((uint16_t)(i * 11u));
    }

    source.data = wav;
    source.length = length;
    source.pos = 0;
    g_wav_words = 0;
    g_wav_sent_bytes = 0;

    check(eos_wav_import(_mem_read, &source, _wav_sink, 0, 0x1000, 0, "wav",
                         &header) == 2000,
          "import reports bytes", __LINE__);
    check(header.frames == 1000, "import frames", __LINE__);
    check(header.channels == 1, "import channels", __LINE__);
    check(header.rate == 48000, "import rate", __LINE__);
    check(header.crc == eos_sample_crc(pcm, 1000), "import crc", __LINE__);
    check(g_wav_sent_bytes == 2000, "sink bytes", __LINE__);
    check(g_wav_words == 500, "sink words", __LINE__);
    check((g_wav_first_word & 0xffffu) == 0u, "first sample packed", __LINE__);
    check((g_wav_first_word >> 16) == 11u, "second sample packed", __LINE__);

    /* A byte budget truncates the import. */
    source.pos = 0;
    g_wav_words = 0;
    check(eos_wav_import(_mem_read, &source, _wav_sink, 0, 0x2000, 800, "wav",
                         &header) == 800,
          "import respects budget", __LINE__);
    check(header.frames == 400, "budget frames", __LINE__);
}

static void _seek_cb(void *user, uint8_t part, uint8_t step, uint8_t note,
                     uint8_t vel, uint32_t gate, uint8_t flags,
                     uint8_t instance, uint8_t instances) {

    (void)user;
    (void)part;
    (void)step;
    (void)note;
    (void)vel;
    (void)gate;
    (void)flags;
    (void)instance;
    (void)instances;
}

static void test_seek(void) {

    static t_eos_dsp_pattern pattern;
    static t_eos_shared shared;
    t_eos_playhead playhead;
    t_eos_playhead_state state;
    t_eos_publish publish;

    memset(&pattern, 0, sizeof(pattern));
    pattern.seq = 1;
    pattern.tempo_milli = 120000;
    pattern.gate_mask = 0xffff;
    pattern.parts[0].length = 16;

    memset(&state, 0, sizeof(state));
    memset(&shared, 0, sizeof(shared));

    eos_playhead_init(&playhead, 48000);
    eos_playhead_set_state(&playhead, &state);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120, _seek_cb, 0);
    check(state.step == 1, "one step played", __LINE__);

    /* The part index is published when the step begins, not when it ends. */
    eos_playhead_advance(&playhead, 1, _seek_cb, 0);
    check(state.part_step[0] == 1, "part followed", __LINE__);

    /* A jump lands on the next boundary, and the part index follows. */
    eos_playhead_seek(&playhead, 64);
    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120, _seek_cb, 0);
    eos_playhead_advance(&playhead, 1, _seek_cb, 0);
    check(state.step == 64, "seek lands where asked", __LINE__);
    check(state.part_step[0] == 0, "part index wraps with the jump", __LINE__);

    /* A step already in flight finishes before the jump. */
    eos_playhead_seek(&playhead, 96);
    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120 / 2u, _seek_cb, 0);
    check(state.step == 64, "half a step does not jump", __LINE__);
    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120, _seek_cb, 0);
    eos_playhead_advance(&playhead, 1, _seek_cb, 0);
    check(state.step == 96, "jump waits for the boundary", __LINE__);

    /* The CPU requests a jump through the control block. */
    eos_publish_init(&publish, &shared);
    eos_publish_seek(&publish, 32);
    check(shared.control.seek_step == 32, "seek step published", __LINE__);
    check(shared.control.seek_seq == 1, "seek sequence bumped", __LINE__);
    eos_publish_seek(&publish, 48);
    check(shared.control.seek_seq == 2, "seek sequence increments", __LINE__);
}

static void test_modulation(void) {

    static t_eos_pattern pattern;
    static t_eos_shared shared;
    t_eos_mod_matrix matrix;
    t_eos_publish publish;
    int16_t sources[EOS_SRC_COUNT];

    /* Performance controls as sources: 0..127 in, 0..1024 out. */
    check(eos_mod_wheel_source(0) == 0, "a resting control is zero",
          __LINE__);
    check(eos_mod_wheel_source(127) == 1024, "a full control is 1024",
          __LINE__);
    check(eos_mod_wheel_source(64) == 516, "half is half", __LINE__);
    check(eos_mod_wheel_source(200) == 1024, "an over range value clamps",
          __LINE__);

    /* A mod wheel slot opens the filter and nothing at rest. */
    eos_mod_init(&matrix);
    memset(sources, 0, sizeof(sources));
    check(eos_mod_set_slot(&matrix, 0, EOS_SRC_MODWHEEL, EOS_P_CUTOFF, 1024),
          "a mod wheel slot is accepted", __LINE__);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) == 0,
          "a wheel at rest changes nothing", __LINE__);
    sources[EOS_SRC_MODWHEEL] = eos_mod_wheel_source(127);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) > 0,
          "a raised wheel opens the filter", __LINE__);

    /* Aftertouch goes through its own source. */
    eos_mod_init(&matrix);
    memset(sources, 0, sizeof(sources));
    check(eos_mod_set_slot(&matrix, 0, EOS_SRC_AFTERTOUCH, EOS_P_CUTOFF,
                           1024),
          "an aftertouch slot is accepted", __LINE__);
    sources[EOS_SRC_AFTERTOUCH] = eos_mod_wheel_source(100);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) > 0,
          "aftertouch opens the filter", __LINE__);
    sources[EOS_SRC_MODWHEEL] = eos_mod_wheel_source(127);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) ==
              eos_mod_offset(EOS_P_CUTOFF, eos_mod_wheel_source(100), 1024),
          "the wheel does not leak into aftertouch", __LINE__);
    check(strcmp(eos_mod_source_name(EOS_SRC_MODWHEEL), "Mod Whl") == 0,
          "the wheel is named", __LINE__);
    check(strcmp(eos_mod_source_name(EOS_SRC_AFTERTOUCH), "Aftertch") == 0,
          "aftertouch is named", __LINE__);

    /* Step value routed to cutoff sweeps the part across its pattern. */
    eos_mod_init(&matrix);
    memset(sources, 0, sizeof(sources));
    check(eos_mod_set_slot(&matrix, 0, EOS_SRC_STEP_VALUE, EOS_P_CUTOFF,
                           1024),
          "a step value slot is accepted", __LINE__);
    sources[EOS_SRC_STEP_VALUE] = eos_mod_step_value_source(0, 16);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) < 0,
          "the first step closes the filter", __LINE__);
    sources[EOS_SRC_STEP_VALUE] = eos_mod_step_value_source(15, 16);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) > 0,
          "the last step opens it", __LINE__);
    sources[EOS_SRC_STEP_VALUE] = eos_mod_step_value_source(8, 16);
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) == 0,
          "the middle step leaves the cutoff alone", __LINE__);

    /* A slot only sums into its own destination. */
    eos_mod_init(&matrix);
    check(eos_mod_set_slot(&matrix, 0, EOS_SRC_LFO1, EOS_P_CUTOFF, 1024),
          "slot set", __LINE__);

    memset(sources, 0, sizeof(sources));
    sources[EOS_SRC_LFO1] = 1024;

    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) > 0,
          "lfo opens the filter", __LINE__);
    check(eos_mod_sum(&matrix, sources, EOS_P_AMP_LEVEL) == 0,
          "other destinations untouched", __LINE__);

    sources[EOS_SRC_LFO1] = -1024;
    check(eos_mod_sum(&matrix, sources, EOS_P_CUTOFF) < 0,
          "negative lfo closes it", __LINE__);

    /* Depth scales the offset, and a disabled slot does nothing. */
    sources[EOS_SRC_LFO1] = 1024;
    check(eos_mod_set_slot(&matrix, 0, EOS_SRC_LFO1, EOS_P_CUTOFF, 512),
          "depth changed", __LINE__);

    {
        int32_t full;
        int32_t half;

        eos_mod_set_slot(&matrix, 1, EOS_SRC_LFO1, EOS_P_CUTOFF, 1024);
        full = eos_mod_sum(&matrix, sources, EOS_P_CUTOFF);
        eos_mod_set_slot(&matrix, 1, EOS_SRC_NONE, 0, 0);
        half = eos_mod_sum(&matrix, sources, EOS_P_CUTOFF);

        check(half < full, "less depth is less offset", __LINE__);
        check(half > 0, "half depth still moves", __LINE__);
    }

    /* The matrices reach the DSP through the shared block. */
    memset(&shared, 0, sizeof(shared));
    eos_patch_defaults(&pattern);
    eos_mod_set_slot(&pattern.part[3].mod, 0, EOS_SRC_LFO2, EOS_P_CUTOFF,
                     800);

    eos_publish_init(&publish, &shared);
    eos_publish_mod(&publish, &pattern);

    check(shared.mods.seq == 1, "mod publish bumps the sequence", __LINE__);
    check(shared.mods.part[3].slot[0].source == EOS_SRC_LFO2,
          "source published", __LINE__);
    check(shared.mods.part[3].slot[0].dest == EOS_P_CUTOFF,
          "destination published", __LINE__);
    check(shared.mods.part[3].slot[0].depth == 800, "depth published", __LINE__);

    eos_publish_mod(&publish, &pattern);
    check(shared.mods.seq == 2, "mod publish increments", __LINE__);
}

static void test_mod_sources(void) {

    static t_eos_mod_matrix matrix;
    int16_t sources[EOS_SRC_COUNT];

    /* Step random is stable for a step and part, and in range. */
    {
        int16_t a = eos_mod_step_random_source(7, 2, 0);
        int16_t b = eos_mod_step_random_source(7, 2, 0);
        int16_t c = eos_mod_step_random_source(8, 2, 0);

        check(a == b, "the same step gives the same value", __LINE__);
        check(a != c, "the next step gives another value", __LINE__);
        check(a >= -EOS_MOD_VALUE_MAX && a <= EOS_MOD_VALUE_MAX,
              "step random stays in range", __LINE__);
    }

    check(eos_mod_env_source(0.0f) == 0, "a closed envelope is zero",
          __LINE__);
    check(eos_mod_env_source(1.0f) == EOS_MOD_VALUE_MAX,
          "a full envelope is full source", __LINE__);
    check(eos_mod_env_source(2.0f) == EOS_MOD_VALUE_MAX,
          "envelope source clamps", __LINE__);

    check(eos_mod_velocity_source(0) == 0, "zero velocity is silent source",
          __LINE__);
    check(eos_mod_velocity_source(127) == EOS_MOD_VALUE_MAX,
          "full velocity is full source", __LINE__);
    check(eos_mod_velocity_source(200) == EOS_MOD_VALUE_MAX,
          "velocity clamps", __LINE__);
    check(eos_mod_velocity_source(64) > 400 &&
              eos_mod_velocity_source(64) < 600,
          "half velocity is about half", __LINE__);

    check(eos_mod_keytrack_source(60) == 0, "C4 is the key track centre",
          __LINE__);
    check(eos_mod_keytrack_source(72) > 0, "higher notes track up", __LINE__);
    check(eos_mod_keytrack_source(48) < 0, "lower notes track down", __LINE__);
    check(eos_mod_keytrack_source(127) == EOS_MOD_VALUE_MAX,
          "key track clamps at the top", __LINE__);

    /* Step value: the part's place in its pattern, one slice per step. */
    check(eos_mod_step_value_source(0, 16) == -EOS_MOD_VALUE_MAX,
          "the first step is the bottom of the range", __LINE__);
    check(eos_mod_step_value_source(15, 16) == 896,
          "the last of sixteen steps is high", __LINE__);
    check(eos_mod_step_value_source(8, 16) == 0,
          "half way through is the middle", __LINE__);
    check(eos_mod_step_value_source(64, 128) == 0,
          "half way through a long pattern is the middle", __LINE__);
    check(eos_mod_step_value_source(0, 1) == -EOS_MOD_VALUE_MAX,
          "a one step pattern sits at the bottom", __LINE__);
    check(eos_mod_step_value_source(9, 1) == -EOS_MOD_VALUE_MAX,
          "a step past a one step pattern clamps", __LINE__);
    check(eos_mod_step_value_source(40, 16) ==
              eos_mod_step_value_source(15, 16),
          "a step past the length clamps to the last", __LINE__);
    check(eos_mod_step_value_source(3, 0) == -EOS_MOD_VALUE_MAX,
          "a zero length counts as one step", __LINE__);
    check(strcmp(eos_mod_source_name(EOS_SRC_STEP_VALUE), "Step Val") == 0,
          "step value is named", __LINE__);

    /* A velocity slot on the level makes a soft note quieter than a hard one. */
    eos_mod_init(&matrix);
    eos_mod_set_slot(&matrix, 0, EOS_SRC_VELOCITY, EOS_P_AMP_LEVEL, 1024);

    memset(sources, 0, sizeof(sources));
    sources[EOS_SRC_VELOCITY] = eos_mod_velocity_source(40);

    check(eos_mod_amp_gain(eos_mod_sum(&matrix, sources, EOS_P_AMP_LEVEL)) >
              1.0f,
          "soft note still gains", __LINE__);

    sources[EOS_SRC_VELOCITY] = eos_mod_velocity_source(127);
    check(eos_mod_amp_gain(eos_mod_sum(&matrix, sources, EOS_P_AMP_LEVEL)) >
              1.5f,
          "hard note gains more", __LINE__);
}

static void test_mod_scaling(void) {

    float scale;
    float gain;

    check(eos_mod_pitch_scale(0) == 1.0f, "zero pitch offset is unity",
          __LINE__);

    scale = eos_mod_pitch_scale(EOS_PARAM_MAX);
    check(scale > 1.0f, "positive pitch offset rises", __LINE__);
    check(scale <= 4.0f, "pitch scale is clamped", __LINE__);

    scale = eos_mod_pitch_scale(-EOS_PARAM_MAX);
    check(scale < 1.0f, "negative pitch offset falls", __LINE__);
    check(scale >= 0.25f, "downward clamp", __LINE__);

    /* A quarter of the range is 12 semitones, one octave. */
    scale = eos_mod_pitch_scale(EOS_PARAM_MAX / 4);
    check(scale > 1.9f && scale < 2.1f, "a quarter is one octave", __LINE__);

    check(eos_mod_amp_gain(0) == 1.0f, "zero amp offset is unity", __LINE__);
    check(eos_mod_amp_gain(EOS_PARAM_MAX) == 2.0f, "full amp offset doubles",
          __LINE__);
    check(eos_mod_amp_gain(-EOS_PARAM_MAX) == 0.0f, "full negative silences",
          __LINE__);
    gain = eos_mod_amp_gain(-EOS_PARAM_MAX / 2);
    check(gain > 0.4f && gain < 0.6f, "half negative is half gain", __LINE__);
}

/* A play range with no frames in it used to read the frame after itself when
 * looped, and the two entry points disagreed about it: the range read
 * returned nothing, the fixed one played from below the start. prepare
 * refuses the range now, so every entry point is silent and no read happens
 * outside the sample. */
static void test_sample_empty_range(void) {

    t_eos_sample_bank bank;
    t_eos_sample_head head;
    int16_t pcm[8];
    int i;

    for (i = 0; i < 8; i++) {
        pcm[i] = (int16_t)(1000 + i);
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_set(&bank, 0, pcm, 8u, 48000u, 8u, 8u, 1, 60),
          "an empty loop is still stored", __LINE__);

    check(!eos_sample_bank_prepare(&bank, 0, 0, 8u, 8u,
                                   (uint64_t)7u << EOS_SAMPLE_FRAC_BITS, 0, true,
                                   &head),
          "an empty play range is not prepared", __LINE__);
    check(eos_sample_head_next(&head) == 0.0f, "a refused head is silent",
          __LINE__);
    check(eos_sample_bank_read_fixed(&bank, 0, 0,
                                     (uint64_t)7u << EOS_SAMPLE_FRAC_BITS, 8u,
                                     8u, true) == 0.0f,
          "the fixed read of an empty range is silent", __LINE__);
    check(eos_sample_bank_read_range(&bank, 0, 0, 7.5f, 8u, 8u, true) == 0.0f,
          "the range read of an empty range is silent", __LINE__);
    check(eos_sample_bank_read_range(&bank, 0, 0, 7.5f, 4u, 4u, false) ==
              0.0f,
          "an empty range is silent one shot too", __LINE__);
    check(eos_sample_bank_read_range(&bank, 0, 0, 6.0f, 0u, 8u, true) != 0.0f,
          "a range with frames still plays", __LINE__);
}

/* Positions the engine never passes can still reach the public reads. A NaN
 * or infinite position used to be cast to an integer type, which C leaves
 * undefined, and a position far outside the loop used to be walked back one
 * span at a time, which for a big enough position does not finish. */
static void test_sample_hostile_positions(void) {

    t_eos_sample_bank bank;
    int16_t pcm[8];
    int i;

    for (i = 0; i < 8; i++) {
        pcm[i] = (int16_t)(100 * (i + 1));
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_set(&bank, 0, pcm, 8u, 48000u, 1u, 2u, 1, 60),
          "the slot for the hostile reads is stored", __LINE__);

    check(eos_sample_bank_read(&bank, 0, 0, NAN, true) ==
              eos_sample_bank_read(&bank, 0, 0, 0.0f, true),
          "a NaN position reads as zero", __LINE__);
    check(eos_sample_bank_read(&bank, 0, 0, INFINITY, true) ==
              eos_sample_bank_read(&bank, 0, 0, 0.0f, true),
          "an infinite position reads as zero", __LINE__);
    check(eos_sample_bank_read_fixed(&bank, 0, 0, (uint64_t)1u << 40, 1u, 2u,
                                     true) ==
              eos_sample_bank_read_fixed(&bank, 0, 0,
                                         (uint64_t)1u << EOS_SAMPLE_FRAC_BITS,
                                         1u, 2u, true),
          "a position far outside the loop lands inside it", __LINE__);
}

/* A loop must wrap at its own end, not at the sample end. A trimmed loop
 * inside a longer sample used to read one tail frame at the seam, and a far
 * position below the start used to land below the start. */
static void test_sample_loop_seam(void) {

    static t_eos_sample_bank bank;
    static int16_t pcm16[16];
    static int16_t pcm128[128];
    uint8_t i;
    float start;
    float last;
    float seam;
    float one_shot;
    float tail;

    for (i = 0; i < 16; i++) {
        pcm16[i] = (int16_t)(i * 100);
    }

    for (i = 0; i < 128; i++) {
        pcm128[i] = (int16_t)(i * 100);
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_set(&bank, 0, pcm16, 16u, 48000u, 0u, 0u, 1, 60),
          "the seam sample is stored", __LINE__);
    check(eos_sample_bank_set(&bank, 1, pcm128, 128u, 48000u, 0u, 0u, 1, 60),
          "the far position sample is stored", __LINE__);

    start = eos_sample_bank_read_range(&bank, 0, 0, 4.0f, 4u, 12u, true);
    last = eos_sample_bank_read_range(&bank, 0, 0, 11.0f, 4u, 12u, true);
    seam = eos_sample_bank_read_range(&bank, 0, 0, 11.5f, 4u, 12u, true);
    one_shot = eos_sample_bank_read_range(&bank, 0, 0, 11.5f, 4u, 12u, false);
    tail = eos_sample_bank_read_range(&bank, 0, 0, 12.0f, 4u, 16u, false);

    check(fabsf(seam - ((start + last) * 0.5f)) < 1e-3f,
          "the loop seam uses the loop start", __LINE__);
    check(fabsf(seam - one_shot) > 1e-3f,
          "the loop seam does not use the tail", __LINE__);
    check(fabsf(one_shot - ((last + tail) * 0.5f)) < 1e-3f,
          "a one shot still uses the sample tail", __LINE__);

    check(fabsf(eos_sample_bank_read_range(&bank, 1, 0, 0.0f, 100u, 106u,
                                           true) -
                eos_sample_bank_read_range(&bank, 1, 0, 102.0f, 100u, 106u,
                                           true)) < 1e-6f,
          "a far position below the start lands inside the range", __LINE__);
}

static void test_sample_range(void) {

    static t_eos_sample_bank bank;
    static int16_t pcm[64];
    uint8_t i;

    eos_sample_bank_init(&bank);

    for (i = 0; i < 64; i++) {
        pcm[i] = (int16_t)(i * 100);
    }

    check(eos_sample_bank_set(&bank, 0, pcm, 64, 44100, 0, 0, 1, 60),
          "bank takes the sample", __LINE__);

    /* A trimmed range reads inside itself and wraps at its own loop points. */
    {
        float a = eos_sample_bank_read_range(&bank, 0, 0, 10.0f, 10u, 20u,
                                            false);
        float b = eos_sample_bank_read_range(&bank, 0, 0, 30.0f, 10u, 20u,
                                            true);
        float c = eos_sample_bank_read_range(&bank, 0, 0, 25.0f, 10u, 20u,
                                            false);

        check(a != 0.0f, "inside the range reads", __LINE__);
        check(c == 0.0f, "past the trimmed end is silent", __LINE__);
        check(b == a, "looping wraps to the same value", __LINE__);
    }

    /* Empty ranges and unused slots stay silent. */
    check(eos_sample_bank_read_range(&bank, 0, 0, 5.0f, 10u, 10u, true) ==
              0.0f,
          "empty range is silent", __LINE__);
    check(eos_sample_bank_read_range(&bank, 1, 0, 5.0f, 0u, 10u, true) ==
              0.0f,
          "unused slot is silent", __LINE__);

    /* A zero end means the end of the sample on both entry points. The fixed
     * point read used to treat it as an empty range while the float one did
     * not, and the prepared head they share now made them agree. */
    check(fabsf(eos_sample_bank_read_fixed(&bank, 0, 0,
                                           (uint64_t)5u << EOS_SAMPLE_FRAC_BITS,
                                           0u, 0u, false) -
                eos_sample_bank_read_range(&bank, 0, 0, 5.0f, 0u, 0u, false)) <
              1e-6f,
          "a zero end reads the whole sample", __LINE__);
}

static void test_filter_env(void) {

    float gain;

    check(eos_env_filter_gain(0.5f, 0.5f, 0.0f) == 0.5f,
          "no envelope leaves the cutoff alone", __LINE__);

    /* Full depth is four octaves, so half depth at the end is two octaves
     * down: a quarter of the coefficient whatever the base. */
    /* Full depth is four octaves, so a quarter of it is one octave. */
    gain = eos_env_filter_gain(0.5f, 0.25f, 1.0f);
    check(fabsf(gain - 1.0f) < 0.001f, "a quarter depth opens an octave",
          __LINE__);

    gain = eos_env_filter_gain(0.5f, 0.5f, 1.0f);
    check(gain > 0.5f, "a positive amount opens the filter", __LINE__);
    check(gain <= 1.4f, "the coefficient stays stable", __LINE__);

    gain = eos_env_filter_gain(0.5f, -0.5f, 1.0f);
    check(gain < 0.5f, "a negative amount closes it", __LINE__);
    check((gain > 0.0f) && (gain < 0.5f),
          "the coefficient never collapses", __LINE__);

    /* The sweep is even in octaves, so halfway through the attack it is two
     * octaves down, a quarter of the coefficient, and the same at every
     * point of the envelope that is halfway done. */
    check(eos_env_filter_gain(0.5f, -1.0f, 0.5f) == 0.125f,
          "halfway through the attack is two octaves down", __LINE__);
    check(eos_env_filter_gain(0.25f, -1.0f, 0.5f) == 0.0625f,
          "the sweep is the same in octaves whatever the base", __LINE__);

    gain = eos_env_filter_gain(0.5f, -1.0f, 1.0f);
    check(fabsf(gain - 0.03125f) < 0.001f,
          "full depth is four octaves down", __LINE__);

    /* The envelope is clamped, so an overshoot cannot drive the filter. */
    check(eos_env_filter_gain(0.5f, 1.0f, 5.0f) ==
              eos_env_filter_gain(0.5f, 1.0f, 1.0f),
          "envelope clamps at one", __LINE__);
}

static void test_glide(void) {

    float ratio;

    ratio = eos_glide_ratio(60, 60);
    check(ratio > 0.999f && ratio < 1.001f, "same note does not glide",
          __LINE__);

    ratio = eos_glide_ratio(60, 72);
    check(ratio > 0.49f && ratio < 0.51f, "an octave up starts half speed",
          __LINE__);

    ratio = eos_glide_ratio(72, 60);
    check(ratio > 1.99f && ratio < 2.01f, "an octave down starts double",
          __LINE__);

    ratio = eos_glide_ratio(0, 127);
    check(ratio >= 0.0625f, "huge rises clamp", __LINE__);

    check(eos_glide_increment(0) == 1.0f, "zero frames snaps", __LINE__);
    check(eos_glide_increment(100) > 0.009f &&
              eos_glide_increment(100) < 0.011f,
          "a hundred frames lands in a hundred steps", __LINE__);
}

static void test_scene_fade(void) {

    static t_eos_shared shared;
    static t_eos_pattern pattern;
    t_eos_publish publish;
    uint8_t gain[EOS_PART_COUNT];
    uint8_t part;

    check(eos_scene_mix_gain(255, 0, 0) == 255, "fade starts at from",
          __LINE__);
    check(eos_scene_mix_gain(255, 0, 255) == 0, "fade ends at to", __LINE__);
    check(eos_scene_mix_gain(0, 255, 128) == 128, "fade is linear", __LINE__);
    check(eos_scene_mix_gain(255, 255, 100) == 255, "levels hold", __LINE__);

    /* The levels reach the DSP through the shared block. */
    memset(&shared, 0, sizeof(shared));
    memset(&pattern, 0, sizeof(pattern));

    for (part = 0; part < EOS_PART_COUNT; part++) {
        gain[part] = (part == 4) ? 90u : EOS_GAIN_UNITY;
    }

    eos_publish_init(&publish, &shared);
    eos_publish_gain(&publish, gain);

    check(shared.gain.seq == 1, "gain publish bumps the sequence", __LINE__);
    check(shared.gain.gain[4] == 90, "gain published", __LINE__);
    check(shared.gain.gain[3] == EOS_GAIN_UNITY, "other parts unchanged",
          __LINE__);
}

static void test_lock_clipboard(void) {

    static t_eos_pattern pattern;
    t_eos_ui ui;

    eos_patch_defaults(&pattern);
    eos_ui_init(&ui);

    ui.layer = EOS_LAYER_SEQUENCER;
    ui.part = 0;
    ui.lock_focus = true;
    ui.lock_step = 1;

    check(!eos_ui_lock_copy(&ui, &pattern), "an empty step copies nothing",
          __LINE__);
    check(!eos_ui_lock_paste(&ui, &pattern), "an empty clipboard pastes nothing",
          __LINE__);

    pattern.pattern[0].steps[1].lock_count = 1;
    pattern.pattern[0].steps[1].locks[0].param = EOS_P_CUTOFF;
    pattern.pattern[0].steps[1].locks[0].value = 640;

    check(eos_ui_lock_copy(&ui, &pattern), "the step copies", __LINE__);

    ui.lock_step = 9;
    check(eos_ui_lock_paste(&ui, &pattern), "the clipboard pastes", __LINE__);
    check(pattern.pattern[0].steps[9].lock_count == 1, "one pasted lock",
          __LINE__);
    check(pattern.pattern[0].steps[9].locks[0].param == EOS_P_CUTOFF,
          "pasted parameter", __LINE__);
    check(pattern.pattern[0].steps[9].locks[0].value == 640,
          "pasted value", __LINE__);

    /* Pasting replaces what the step had. */
    pattern.pattern[0].steps[9].locks[1].param = EOS_P_PAN;
    pattern.pattern[0].steps[9].lock_count = 2;

    check(eos_ui_lock_paste(&ui, &pattern), "paste again", __LINE__);
    check(pattern.pattern[0].steps[9].lock_count == 1,
          "paste replaces the old locks", __LINE__);
}

static void test_lock_modes(void) {

    static t_eos_lock_ring ring;
    static t_eos_pattern pattern;

    check(eos_playhead_step_index(0, 8, EOS_PLAY_REVERSE, 0) == 7,
          "reverse starts at the last step", __LINE__);
    check(eos_playhead_step_index(1, 8, EOS_PLAY_REVERSE, 0) == 6,
          "reverse walks down", __LINE__);
    check(eos_playhead_step_index(7, 8, EOS_PLAY_PINGPONG, 0) == 7,
          "ping pong turns at the end", __LINE__);
    check(eos_playhead_step_index(8, 8, EOS_PLAY_PINGPONG, 0) == 6,
          "ping pong comes back", __LINE__);
    check(eos_playhead_step_index(3, 8, EOS_PLAY_FORWARD, 0) == 3,
          "forward is the plain index", __LINE__);

    /* A reverse part gets the locks of the step it actually plays. */
    eos_patch_defaults(&pattern);
    eos_lock_init(&ring);

    pattern.pattern[0].length = 8;
    pattern.pattern[0].play_mode = EOS_PLAY_REVERSE;
    pattern.pattern[0].steps[7].lock_count = 1;
    pattern.pattern[0].steps[7].locks[0].param = EOS_P_CUTOFF;
    pattern.pattern[0].steps[7].locks[0].value = 321;

    check(eos_lock_schedule(&ring, &pattern, 0) >= 1,
          "reverse lock scheduled", __LINE__);
    check(ring.entry[0].param == EOS_P_CUTOFF, "lock reaches the ring",
          __LINE__);
    check(ring.entry[0].value == 321, "lock value reaches the ring",
          __LINE__);

    /* Forward parts still schedule their own step. */
    eos_lock_init(&ring);
    pattern.pattern[0].play_mode = EOS_PLAY_FORWARD;

    check(eos_lock_schedule(&ring, &pattern, 7) >= 1,
          "forward lock scheduled", __LINE__);
    check(eos_lock_schedule(&ring, &pattern, 0) == 0,
          "no lock on an empty step", __LINE__);
}

static void test_chain(void) {

    static t_eos_pattern pattern;
    t_eos_chain_run run;

    eos_patch_defaults(&pattern);
    pattern.chain_active = 1;
    pattern.chain_length = 3;
    pattern.chain[0].pattern = 10;
    pattern.chain[0].bars = 1;
    pattern.chain[1].pattern = 11;
    pattern.chain[1].bars = 2;
    pattern.chain[2].pattern = 12;
    pattern.chain[2].bars = 1;

    eos_chain_start(&run);
    check(run.active, "chain starts", __LINE__);

    /* The starting bar plays out. */
    check(eos_chain_tick(&run, &pattern, 0) == -1, "first bar holds", __LINE__);
    check(eos_chain_tick(&run, &pattern, 8) == -1, "mid bar holds", __LINE__);

    /* One bar of entry 0, so the next boundary moves on. */
    check(eos_chain_tick(&run, &pattern, 16) == 11, "advance to slot 11",
          __LINE__);

    /* Entry 1 lasts two bars: hold, then advance. */
    check(eos_chain_tick(&run, &pattern, 32) == -1, "second bar of entry 1",
          __LINE__);
    check(eos_chain_tick(&run, &pattern, 48) == 12, "advance to slot 12",
          __LINE__);

    /* Entry 2 lasts one bar, then the chain wraps. */
    check(eos_chain_tick(&run, &pattern, 64) == 10, "chain wraps", __LINE__);

    /* An inactive chain or pattern never advances. */
    pattern.chain_active = 0;
    check(eos_chain_tick(&run, &pattern, 80) == -1, "inactive chain holds",
          __LINE__);

    eos_chain_stop(&run);
    pattern.chain_active = 1;
    check(eos_chain_tick(&run, &pattern, 96) == -1, "stopped chain holds",
          __LINE__);

    /* A zero bar count means one bar, not a skipped entry. */
    eos_chain_start(&run);
    pattern.chain[0].bars = 0;
    pattern.chain_length = 1;
    check(eos_chain_tick(&run, &pattern, 0) == -1, "zero bars first bar",
          __LINE__);
    check(eos_chain_tick(&run, &pattern, 16) == 10, "zero bars is one bar",
          __LINE__);
}

int main(void) {

    test_layout();
    test_shared_layout();
    test_clock();
    test_pattern_length();
    test_polyrhythm();
    test_reverse();
    test_ratchet();
    test_micro_timing();
    test_swing();
    test_probability();
    test_mute_and_fill();
    test_pattern_handoff();
    test_publish();
    test_patch_roundtrip();
    test_patch_rejects();
    test_scenes();
    test_tap_tempo();
    test_display();
    test_locks();
    test_fx();
    test_ui();
    test_sync();
    test_storage();
    test_dsp_guard();
    test_live();
    test_sample();
    test_sample_bank();
    test_sample_arena();
    test_wav();
    test_seek();
    test_modulation();
    test_chain();
    test_filter_env();
    test_glide();
    test_scene_fade();
    test_lock_clipboard();
    test_lock_modes();
    test_mod_sources();
    test_mod_scaling();
    test_sample_loop_seam();
    test_sample_range();
    test_sample_empty_range();
    test_sample_hostile_positions();

    printf("%d checks, %d failures\n", g_checks, g_failures);

    return (g_failures == 0) ? 0 : 1;
}

/*----- Static function implementations ------------------------------*/

static void check(int condition, const char *what, int line) {

    g_checks++;

    if (!condition) {
        printf("FAIL line %d: %s\n", line, what);
        g_failures++;
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_SIZE(type, want)                                                \
    check(sizeof(type) == (size_t)(want), "sizeof " #type, __LINE__)
#define CHECK_OFFSET(type, field, want)                                       \
    check(offsetof(type, field) == (size_t)(want),                            \
          "offsetof " #type "." #field, __LINE__)

static void recording_clear(t_recording *recording) {

    memset(recording, 0, sizeof(*recording));
}

static void record_trigger(void *ctx, uint8_t part, uint8_t step, uint8_t note,
                           uint8_t vel, uint32_t gate_frames, uint8_t flags,
                           uint8_t instance, uint8_t instances) {

    t_recording *recording = (t_recording *)ctx;
    int index;

    if (recording == NULL) {
        return;
    }

    index = recording->count;

    if (index < 1024) {
        recording->part[index] = part;
        recording->note[index] = note;
        recording->gate[index] = gate_frames;
        recording->flags[index] = flags;
        recording->instance[index] = instance;
        recording->instances[index] = instances;
    }

    (void)step;
    (void)vel;

    recording->count++;
}

static void pattern_default(t_eos_dsp_pattern *pattern, uint32_t seq) {

    uint8_t part;
    uint16_t step;

    memset(pattern, 0, sizeof(*pattern));

    pattern->seq = seq;
    pattern->tempo_milli = EOS_TEMPO_DEFAULT_MILLI;
    pattern->gate_mask = 0xffff;
    pattern->swing = 0;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        pattern->parts[part].length = 16;
        pattern->parts[part].play_mode = EOS_PLAY_FORWARD;
        pattern->parts[part].shuffle = 0;

        for (step = 0; step < EOS_MAX_STEPS; step++) {
            pattern->parts[part].steps[step].note = EOS_DSP_NO_NOTE;
            pattern->parts[part].steps[step].gate = 255;
            pattern->parts[part].steps[step].vel = 100;
            pattern->parts[part].steps[step].prob = 127;
            pattern->parts[part].steps[step].ratchet = 1;
        }
    }
}

static void steps_all_active(t_eos_dsp_pattern *pattern, uint8_t part,
                             uint8_t note, uint8_t ratchet, int8_t micro,
                             uint8_t prob, uint8_t flags) {

    uint16_t step;

    for (step = 0; step < EOS_MAX_STEPS; step++) {

        t_eos_dsp_step *s = &pattern->parts[part].steps[step];

        s->note = note;
        s->flags = flags;
        s->ratchet = ratchet;
        s->micro = micro;
        s->prob = prob;
        s->vel = 100;
        s->gate = 255;
    }
}

static void advance_exact(t_eos_playhead *playhead, uint32_t frames,
                          t_recording *recording) {

    eos_playhead_advance(playhead, frames, record_trigger, recording);
}

static void advance_chunks(t_eos_playhead *playhead, uint32_t total,
                           uint32_t chunk, t_recording *recording) {

    uint32_t done = 0;

    while (done < total) {

        uint32_t take = (total - done < chunk) ? (total - done) : chunk;

        advance_exact(playhead, take, recording);
        done += take;
    }
}

static void test_layout(void) {

    CHECK(sizeof(t_eos_dsp_step) == 8);
    CHECK(sizeof(t_eos_dsp_part) == (4 + (EOS_MAX_STEPS * 8)));
    CHECK(sizeof(t_eos_dsp_pattern) == (16 + (EOS_PART_COUNT * 1028)));
    CHECK(sizeof(t_eos_dsp_pattern) * 2 < 40000);
    CHECK(sizeof(t_eos_shared) < 40000);
    CHECK((EOS_SHARED_CPU_BASE - 0xC0000000u) == EOS_SHARED_DSP_BASE);
    CHECK((EOS_SHARED_OFFSET & 0x3u) == 0);
}

/*
 * The CPU and the DSP are built separately and never linked, so a field that
 * moves or grows is invisible until the two disagree at runtime. These
 * numbers change only with EOS_SHARED_VERSION: bump it, update them, and the
 * version says which pair of images belongs together.
 */
static void test_shared_layout(void) {

    CHECK(EOS_SHARED_VERSION == 2);

    /* Every record the two sides pass around. */
    CHECK_SIZE(t_eos_dsp_step, 8);
    CHECK_SIZE(t_eos_dsp_part, 1028);
    CHECK_SIZE(t_eos_dsp_pattern, 16464);
    CHECK_SIZE(t_eos_pattern_ack, 8);
    CHECK_SIZE(t_eos_pattern_ipc, 32936);
    CHECK_SIZE(t_eos_lock_entry, 8);
    CHECK_SIZE(t_eos_lock_ring, 520);
    CHECK_SIZE(t_eos_live_entry, 4);
    CHECK_SIZE(t_eos_live_ring, 136);
    CHECK_SIZE(t_eos_sample_entry, 24);
    CHECK_SIZE(t_eos_sample_registry, 1540);
    CHECK_SIZE(t_eos_mod_slot, 4);
    CHECK_SIZE(t_eos_mod_matrix, 32);
    CHECK_SIZE(t_eos_mod_publish, 516);
    CHECK_SIZE(t_eos_gain_publish, 20);
    CHECK_SIZE(t_eos_playhead_state, 40);
    CHECK_SIZE(t_eos_control, 24);
    CHECK_SIZE(t_eos_shared, 35744);

    /* The transport controls, where version 2 added wheel and aftertouch. */
    CHECK_OFFSET(t_eos_control, gate_mask, 0);
    CHECK_OFFSET(t_eos_control, fill, 2);
    CHECK_OFFSET(t_eos_control, modwheel, 3);
    CHECK_OFFSET(t_eos_control, tempo_milli, 4);
    CHECK_OFFSET(t_eos_control, control_seq, 8);
    CHECK_OFFSET(t_eos_control, seek_step, 12);
    CHECK_OFFSET(t_eos_control, seek_seq, 16);
    CHECK_OFFSET(t_eos_control, aftertouch, 20);
    CHECK_OFFSET(t_eos_control, reserved, 21);

    /* Where each block sits in the shared window. */
    CHECK_OFFSET(t_eos_shared, magic, 0);
    CHECK_OFFSET(t_eos_shared, version, 4);
    CHECK_OFFSET(t_eos_shared, control, 8);
    CHECK_OFFSET(t_eos_shared, reserved, 32);
    CHECK_OFFSET(t_eos_shared, ipc, 36);
    CHECK_OFFSET(t_eos_shared, locks, 32972);
    CHECK_OFFSET(t_eos_shared, live, 33492);
    CHECK_OFFSET(t_eos_shared, samples, 33628);
    CHECK_OFFSET(t_eos_shared, mods, 35168);
    CHECK_OFFSET(t_eos_shared, gain, 35684);
    CHECK_OFFSET(t_eos_shared, playhead, 35704);

    /* The block still ends well below the sample arena above it. */
    CHECK((EOS_SHARED_OFFSET + sizeof(t_eos_shared)) <=
          EOS_SAMPLE_ARENA_OFFSET);
}

static void test_clock(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&pattern, 1);
    steps_all_active(&pattern, 0, 60, 1, 0, 127, EOS_DSP_STEP_ACTIVE);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    CHECK(eos_playhead_frames_per_step(&playhead) == FRAMES_PER_STEP_120);

    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 1);
    CHECK(eos_playhead_step(&playhead) == 1);

    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 2);

    CHECK(eos_playhead_frames_to_next(&playhead) == FRAMES_PER_STEP_120);

    /* Tempo applies from the next step: 6000 frames now covers two steps. */
    eos_playhead_set_tempo(&playhead, 240000);
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(eos_playhead_frames_per_step(&playhead) == 3000);
    CHECK(recording.count == 4);

    eos_playhead_stop(&playhead);
    advance_exact(&playhead, 3000, &recording);
    CHECK(recording.count == 4);
}

static void test_pattern_length(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;
    uint16_t step;

    pattern_default(&pattern, 1);

    /* Notes encode the step index so wraps are visible in the recording. */
    for (step = 0; step < EOS_MAX_STEPS; step++) {
        pattern.parts[0].steps[step].note = (uint8_t)step;
        pattern.parts[0].steps[step].flags = EOS_DSP_STEP_ACTIVE;
    }

    pattern.parts[0].length = 128;

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    for (step = 0; step < EOS_MAX_STEPS; step++) {
        advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    }

    CHECK(recording.count == 128);

    CHECK(recording.note[0] == 0);
    CHECK(recording.note[127] == 127);

    /* The 128th step wraps back to step 0. */
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 129);
    CHECK(recording.note[128] == 0);
}

static void test_polyrhythm(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;
    int step;
    int part0 = 0;
    int part1 = 0;

    pattern_default(&pattern, 1);

    pattern.parts[0].length = 16;
    pattern.parts[1].length = 12;

    for (step = 0; step < EOS_MAX_STEPS; step++) {

        pattern.parts[0].steps[step].note = (uint8_t)(step % 16);
        pattern.parts[0].steps[step].flags = EOS_DSP_STEP_ACTIVE;

        pattern.parts[1].steps[step].note = (uint8_t)(step % 12);
        pattern.parts[1].steps[step].flags = EOS_DSP_STEP_ACTIVE;
    }

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    for (step = 0; step < 48; step++) {
        advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    }

    CHECK(recording.count == 96);

    for (int i = 0; i < recording.count; i++) {

        if (recording.part[i] == 0) {
            CHECK(recording.note[i] == (uint8_t)(part0 % 16));
            part0++;
        } else {
            CHECK(recording.note[i] == (uint8_t)(part1 % 12));
            part1++;
        }
    }

    CHECK(part0 == 48);
    CHECK(part1 == 48);
}

static void test_reverse(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;
    int i;

    pattern_default(&pattern, 1);

    pattern.parts[0].length = 4;
    pattern.parts[0].play_mode = EOS_PLAY_REVERSE;

    for (i = 0; i < 4; i++) {
        pattern.parts[0].steps[i].note = (uint8_t)(10 + i);
        pattern.parts[0].steps[i].flags = EOS_DSP_STEP_ACTIVE;
    }

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    for (i = 0; i < 8; i++) {
        advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    }

    CHECK(recording.count == 8);
    CHECK(recording.note[0] == 13);
    CHECK(recording.note[1] == 12);
    CHECK(recording.note[2] == 11);
    CHECK(recording.note[3] == 10);
    CHECK(recording.note[4] == 13);
}

static void test_ratchet(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&pattern, 1);
    steps_all_active(&pattern, 0, 60, 4, 0, 127, EOS_DSP_STEP_ACTIVE);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);

    CHECK(recording.count == 4);
    CHECK(recording.instances[0] == 4);
    CHECK(recording.instance[3] == 3);
    CHECK(recording.gate[0] == (FRAMES_PER_STEP_120 / 4));
}

static void test_micro_timing(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&pattern, 1);
    steps_all_active(&pattern, 0, 60, 1, 12, 127, EOS_DSP_STEP_ACTIVE);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    advance_exact(&playhead, 1000, &recording);
    advance_exact(&playhead, 1000, &recording);
    CHECK(recording.count == 0);

    advance_exact(&playhead, 1000, &recording);
    CHECK(recording.count == 1);
}

static void test_swing(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&pattern, 1);
    steps_all_active(&pattern, 0, 60, 1, 0, 127, EOS_DSP_STEP_ACTIVE);
    pattern.swing = 50;

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);

    /* Step 0 is on time. */
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 1);

    /* Step 1 is 1500 frames late: 3 x 500. */
    advance_exact(&playhead, 500, &recording);
    advance_exact(&playhead, 500, &recording);
    CHECK(recording.count == 1);

    advance_exact(&playhead, 500, &recording);
    CHECK(recording.count == 2);
}

static void test_probability(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&pattern, 1);
    steps_all_active(&pattern, 0, 60, 1, 0, 0, EOS_DSP_STEP_ACTIVE);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);
    advance_chunks(&playhead, FRAMES_PER_STEP_120 * 16, 1000, &recording);
    CHECK(recording.count == 0);

    steps_all_active(&pattern, 0, 60, 1, 0, 127, EOS_DSP_STEP_ACTIVE);
    eos_playhead_stop(&playhead);
    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);
    advance_chunks(&playhead, FRAMES_PER_STEP_120 * 16, 1000, &recording);
    CHECK(recording.count == 16);
}

static void test_mute_and_fill(void) {

    static t_eos_dsp_pattern pattern;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&pattern, 1);
    steps_all_active(&pattern, 0, 60, 1, 0, 127, EOS_DSP_STEP_ACTIVE);
    steps_all_active(&pattern, 1, 64, 1, 0, 127, EOS_DSP_STEP_ACTIVE);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_set_gate_mask(&playhead, 0x0001);
    eos_playhead_play(&playhead);

    recording_clear(&recording);
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 1);
    CHECK(recording.part[0] == 0);

    /* Fill steps stay silent until the fill is armed. */
    pattern_default(&pattern, 2);
    steps_all_active(&pattern, 0, 60, 1, 0, 127,
                     EOS_DSP_STEP_ACTIVE | EOS_DSP_STEP_FILL);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    recording_clear(&recording);
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 0);

    eos_playhead_set_fill(&playhead, true);
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 1);
}

static void test_pattern_handoff(void) {

    static t_eos_dsp_pattern first;
    static t_eos_dsp_pattern second;
    t_eos_playhead playhead;
    t_recording recording;

    pattern_default(&first, 1);
    steps_all_active(&first, 0, 60, 1, 0, 127, EOS_DSP_STEP_ACTIVE);

    pattern_default(&second, 2);
    steps_all_active(&second, 0, 67, 1, 0, 127, EOS_DSP_STEP_ACTIVE);

    eos_playhead_init(&playhead, 48000);
    eos_playhead_offer(&playhead, &first);
    eos_playhead_play(&playhead);

    recording_clear(&recording);
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 1);
    CHECK(recording.note[0] == 60);

    eos_playhead_offer(&playhead, &second);
    advance_exact(&playhead, FRAMES_PER_STEP_120, &recording);
    CHECK(recording.count == 2);
    CHECK(recording.note[1] == 67);
}

static void test_publish(void) {

    static t_eos_pattern editor;
    static t_eos_shared shared;
    t_eos_publish publish;
    volatile t_eos_dsp_pattern *dest;

    eos_patch_defaults(&editor);
    editor.bpm = 140;
    editor.swing = 60;
    editor.pattern[1].length = 128;

    editor.pattern[1].steps[5].note = 42;
    editor.pattern[1].steps[5].vel = 99;
    editor.pattern[1].steps[5].gate = 128;
    editor.pattern[1].steps[5].flags = EOS_STEP_ACTIVE | EOS_STEP_TIE;
    editor.pattern[1].steps[5].ratchet = 9;
    editor.pattern[1].steps[5].micro = 30;
    editor.pattern[1].steps[5].prob = 80;

    memset(&shared, 0, sizeof(shared));

    eos_publish_init(&publish, &shared);

    CHECK(shared.magic == EOS_ACK_MAGIC);
    CHECK(shared.version == EOS_SHARED_VERSION);

    CHECK(eos_publish_pattern(&publish, &editor, 0x00ff) == 1);

    dest = &shared.ipc.pattern[1];

    CHECK(dest->seq == 1);
    CHECK(dest->tempo_milli == 140000);
    CHECK(dest->swing == 60);
    CHECK(dest->gate_mask == 0x00ff);
    CHECK(dest->parts[1].length == 128);
    CHECK(dest->parts[1].steps[5].note == 42);
    CHECK(dest->parts[1].steps[5].vel == 99);
    CHECK(dest->parts[1].steps[5].gate == 128);
    CHECK(dest->parts[1].steps[5].flags ==
          (EOS_STEP_ACTIVE | EOS_STEP_TIE));
    CHECK(dest->parts[1].steps[5].ratchet == EOS_RATCHET_MAX);
    CHECK(dest->parts[1].steps[5].micro == 24);
    CHECK(dest->parts[1].steps[5].prob == 80);

    /* Second publish goes to the other buffer. */
    CHECK(eos_publish_pattern(&publish, &editor, 0x0001) == 2);
    CHECK(shared.ipc.pattern[0].seq == 2);
    CHECK(shared.ipc.pattern[0].gate_mask == 0x0001);

    eos_publish_control(&publish, 0x0003, true, 90, 64, 20);
    CHECK(shared.control.gate_mask == 0x0003);
    CHECK(shared.control.fill == 1);
    CHECK(shared.control.tempo_milli == 90000);
    CHECK(shared.control.control_seq == 1);

    /* The performance controls ride with the transport and are clamped. */
    CHECK(shared.control.modwheel == 64);
    CHECK(shared.control.aftertouch == 20);
    eos_publish_control(&publish, 0x0003, false, 90, 200, 200);
    CHECK(shared.control.modwheel == 127);
    CHECK(shared.control.aftertouch == 127);
    CHECK(shared.control.control_seq == 2);

    CHECK(eos_publish_playhead(&publish) == &shared.playhead);
}

static void test_patch_roundtrip(void) {

    static t_eos_pattern source;
    static t_eos_pattern restored;
    static uint8_t file[100000];
    t_memory_file memory;
    int result;

    eos_patch_defaults(&source);

    source.bpm = 137;
    source.swing = 62;
    source.scene[2].mute = 0x0003;
    source.scene[2].trim[4] = 128;

    memcpy(source.name, "Roundtrip", 9);

    source.part[3].p[EOS_P_CUTOFF] = 999;
    source.part[3].p[EOS_P_OSC1_TYPE] = EOS_OSC_FM;
    source.part[3].p[EOS_P_AMP_LEVEL] = 321;

    source.part[3].mod.slot[0].source = 1;
    source.part[3].mod.slot[0].dest = EOS_P_CUTOFF;
    source.part[3].mod.slot[0].depth = -512;

    source.pattern[3].length = 128;
    source.pattern[3].play_mode = EOS_PLAY_PINGPONG;
    source.pattern[3].steps[127].note = 12;
    source.pattern[3].steps[127].flags = EOS_STEP_ACTIVE;
    source.pattern[3].steps[127].lock_count = 2;
    source.pattern[3].steps[127].locks[0].param = EOS_P_CUTOFF;
    source.pattern[3].steps[127].locks[0].value = 700;
    source.pattern[3].steps[127].locks[1].param = EOS_P_RESONANCE;
    source.pattern[3].steps[127].locks[1].value = 300;

    source.chain_length = 2;
    source.chain[0].pattern = 1;
    source.chain[0].bars = 8;

    memset(&memory, 0, sizeof(memory));
    memory.data = file;
    memory.capacity = sizeof(file);
    memory.length = 0;
    memory.read_pos = 0;

    result = eos_patch_write(&source, memory_write, &memory);
    CHECK(result == 0);
    CHECK(memory.length > 0);
    CHECK(memory.length == (14u + eos_patch_payload_length(&source)));

    result = eos_patch_read(&restored, memory_read, &memory);
    CHECK(result == 0);

    CHECK(memcmp(&source, &restored, sizeof(source)) == 0);
}

static void test_patch_rejects(void) {

    static t_eos_pattern source;
    static t_eos_pattern restored;
    static uint8_t file[100000];
    t_memory_file memory;
    int result;

    eos_patch_defaults(&source);

    memset(&memory, 0, sizeof(memory));
    memory.data = file;
    memory.capacity = sizeof(file);

    result = eos_patch_write(&source, memory_write, &memory);
    CHECK(result == 0);

    /* Corrupt one payload byte: the CRC must reject it. */
    file[20] ^= 0xff;

    memory.read_pos = 0;
    result = eos_patch_read(&restored, memory_read, &memory);
    CHECK(result != 0);

    /* A truncated file must also be rejected. */
    memory.read_pos = 0;
    memory.length -= 10;
    result = eos_patch_read(&restored, memory_read, &memory);
    CHECK(result != 0);

    /* Bad magic. */
    eos_patch_defaults(&source);
    memset(&memory, 0, sizeof(memory));
    memory.data = file;
    memory.capacity = sizeof(file);
    memory.length = 0;
    CHECK(eos_patch_write(&source, memory_write, &memory) == 0);

    file[0] = 'X';
    memory.read_pos = 0;
    result = eos_patch_read(&restored, memory_read, &memory);
    CHECK(result != 0);
}

/*
 * The display draws into whatever pixel sink it is given, so the tests file
 * every pixel it asks for and check the glyphs and their polarity the way
 * the panel would see them.
 */
static uint8_t g_screen[EOS_DISPLAY_WIDTH * EOS_DISPLAY_HEIGHT];
static uint32_t g_pixel_writes;
static uint32_t g_pixel_outside;
static bool g_band_written[EOS_DISPLAY_ROWS];

static void test_display_pixel(uint16_t x, uint16_t y, bool lit) {

    if ((x >= EOS_DISPLAY_WIDTH) || (y >= EOS_DISPLAY_HEIGHT)) {
        g_pixel_outside++;
        return;
    }

    g_screen[(y * EOS_DISPLAY_WIDTH) + x] = lit ? 1u : 0u;
    g_band_written[y / EOS_DISPLAY_ROW_H] = true;
    g_pixel_writes++;
}

static uint8_t screen_at(uint16_t x, uint16_t y) {

    return g_screen[(y * EOS_DISPLAY_WIDTH) + x];
}

static uint16_t screen_lit_rect(uint16_t x0, uint16_t y0, uint16_t w,
                                uint16_t h) {

    uint16_t count = 0;
    uint16_t row;
    uint16_t col;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            count = (uint16_t)(count + screen_at((uint16_t)(x0 + col),
                                                 (uint16_t)(y0 + row)));
        }
    }

    return count;
}

static uint16_t screen_lit(uint16_t y, uint16_t rows) {

    uint16_t count = 0;
    uint16_t row;
    uint16_t x;

    for (row = 0; row < rows; row++) {
        for (x = 0; x < EOS_DISPLAY_WIDTH; x++) {
            count = (uint16_t)(count + screen_at(x, (uint16_t)(y + row)));
        }
    }

    return count;
}

static void test_display(void) {

    /* An A on the first line, at double size starting one pixel in. */
    memset(g_screen, 0xff, sizeof(g_screen));
    g_pixel_writes = 0;
    g_pixel_outside = 0;
    eos_display_init(test_display_pixel);
    eos_display_show(0, "A");

    check(screen_at(3, 0) == 1, "the top of the A is drawn", __LINE__);
    check(screen_at(4, 1) == 1, "and doubled in height", __LINE__);
    check(screen_at(1, 0) == 0, "the left of the first row is empty",
          __LINE__);
    check(screen_at(6, 5) == 1, "the crossbar reaches the third column",
          __LINE__);
    check(screen_at(120, 0) == 0, "the rest of the line is cleared",
          __LINE__);
    check(g_pixel_outside == 0, "nothing is drawn outside the panel",
          __LINE__);

    /* An unchanged line is not repainted. */
    g_pixel_writes = 0;
    eos_display_show(0, "A");
    check(g_pixel_writes == 0, "the same line costs no pixels", __LINE__);

    eos_display_show(0, "AB");
    check(g_pixel_writes != 0, "a changed line is painted", __LINE__);

    /* Digits: 9 ends on its left foot only, 8 is full on its middle row. */
    memset(g_screen, 0xff, sizeof(g_screen));
    eos_display_show(4, "98");
    check(screen_at(1, 46) == 1, "nine keeps its left foot", __LINE__);
    check(screen_at(5, 46) == 0, "nine loses its right foot", __LINE__);
    check(screen_at(8, 44) == 1, "eight is full in the middle", __LINE__);
    check(screen_at(1, 44) == 1, "eight starts lit", __LINE__);

    /* Rows sit where they say: line 1 starts ten pixels down. */
    memset(g_screen, 0xff, sizeof(g_screen));
    memset(g_band_written, 0, sizeof(g_band_written));
    g_pixel_writes = 0;
    eos_display_show(1, "-");
    check(screen_at(1, 14) == 1, "a dash sits on line one's middle", __LINE__);
    check(screen_at(1, 10) == 0, "and not on its top", __LINE__);
    check(!g_band_written[0], "line zero stays untouched", __LINE__);
    check(g_band_written[1], "only line one is repainted", __LINE__);

    /* Lowercase folds to uppercase, so both draw the same pixels. */
    memset(g_screen, 0xff, sizeof(g_screen));
    eos_display_show(2, "scene 5");
    {
        static uint8_t upper[sizeof(g_screen)];

        memcpy(upper, g_screen, sizeof(g_screen));
        memset(g_screen, 0xff, sizeof(g_screen));
        eos_display_init(test_display_pixel);
        eos_display_show(2, "SCENE 5");
        check(memcmp(upper, g_screen, sizeof(g_screen)) == 0,
              "the case of the name does not matter", __LINE__);
    }

    /* Text longer than the panel is clipped, not written off the edge. */
    memset(g_screen, 0xff, sizeof(g_screen));
    g_pixel_outside = 0;
    eos_display_init(test_display_pixel);
    eos_display_show(3, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    check(g_pixel_outside == 0, "long text stays on the panel", __LINE__);
    check(screen_lit(30, 10) != 0, "and still draws", __LINE__);

    /* A character the font does not have draws nothing at all. */
    memset(g_screen, 0xff, sizeof(g_screen));
    memset(g_band_written, 0, sizeof(g_band_written));
    eos_display_init(test_display_pixel);
    eos_display_show(3, "~");
    check(screen_lit(30, 10) == 0, "an unknown character is blank",
          __LINE__);
    check(g_band_written[3] && !g_band_written[0],
          "and only its own line is cleared", __LINE__);

    /* A short string does not read past its terminator: a name of one
     * character must leave every other cell empty. */
    memset(g_screen, 0xff, sizeof(g_screen));
    eos_display_init(test_display_pixel);
    eos_display_show(4, "I");
    check(screen_at(1, 40) == 1, "the one letter is drawn", __LINE__);
    check(screen_at(8, 40) == 0, "the second cell is empty", __LINE__);
    check(screen_at(22, 40) == 0, "the fourth cell is empty", __LINE__);

    /* A row past the last, and a call with no sink, do nothing. */
    g_pixel_writes = 0;
    eos_display_show(EOS_DISPLAY_ROWS, "X");
    check(g_pixel_writes == 0, "no rows past the last", __LINE__);

    eos_display_init(NULL);
    g_pixel_writes = 0;
    eos_display_show(0, "X");
    check(g_pixel_writes == 0, "no sink draws nothing", __LINE__);

    /* A NULL string is a blank line, not a crash. */
    eos_display_init(test_display_pixel);
    memset(g_screen, 0xff, sizeof(g_screen));
    eos_display_show(5, NULL);
    check(screen_lit(50, 10) == 0, "a missing line is blank", __LINE__);

    /* The scene screen's text, checked as text before it is drawn. */
    {
        char line[EOS_DISPLAY_LINE_LEN];

        eos_display_scene_title(line, 0);
        check(strcmp(line, "SCENE 1") == 0, "scene one reads as one",
              __LINE__);

        eos_display_scene_title(line, 7);
        check(strcmp(line, "SCENE 8") == 0, "the last scene reads as eight",
              __LINE__);

        eos_display_scene_title(line, 11);
        check(strcmp(line, "SCENE 12") == 0, "a two digit scene keeps both",
              __LINE__);

        eos_display_scene_name(line, "BASS", false);
        check(strcmp(line, "BASS") == 0, "a name is shown as it is",
              __LINE__);

        eos_display_scene_name(line, "BASS", true);
        check(strcmp(line, "BASS_") == 0, "the cursor follows the name",
              __LINE__);

        eos_display_scene_name(line, "", true);
        check(strcmp(line, "_") == 0, "an empty name is just the cursor",
              __LINE__);

        eos_display_scene_name(line, NULL, false);
        check(strcmp(line, "") == 0, "no name is an empty line", __LINE__);

        /* The longest name a scene may hold, plus its cursor, still fits. */
        eos_display_scene_name(line, "ABCDEFGHIJK", true);
        check(strcmp(line, "ABCDEFGHIJK_") == 0,
              "the longest scene name fits with its cursor", __LINE__);

        eos_display_scene_name(line, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", true);
        check(strlen(line) == EOS_DISPLAY_COLS,
              "an over long name is clipped to the panel", __LINE__);

        eos_display_chars_title(line, 0);
        check(strcmp(line, "CHARS PAGE 1") == 0,
              "the first character page reads as one", __LINE__);

        eos_display_chars_title(line, 2);
        check(strcmp(line, "CHARS PAGE 3") == 0,
              "the third character page reads as three", __LINE__);

        eos_display_perf_title(line);
        check(strcmp(line, "TOUCH CTL ON") == 0,
              "the performance screen says the controls are on", __LINE__);

        eos_display_perf_line(line, 0, 127);
        check(strcmp(line, "1 MOD WHEEL 127") == 0,
              "the first knob is named and shown at its peak", __LINE__);

        eos_display_perf_line(line, 1, 0);
        check(strcmp(line, "2 AFTERTOUCH 0") == 0,
              "the second knob is named at zero", __LINE__);

        eos_display_perf_line(line, 1, 64);
        check(strcmp(line, "2 AFTERTOUCH 64") == 0,
              "aftertouch reads its value", __LINE__);

        check(strlen(line) <= EOS_DISPLAY_COLS,
              "the performance lines fit the panel", __LINE__);

        /* A missing buffer is ignored, not written through. */
        eos_display_scene_title(NULL, 0);
        eos_display_scene_name(NULL, "X", true);
        eos_display_chars_title(NULL, 0);
        eos_display_perf_title(NULL);
        eos_display_perf_line(NULL, 1, 0);
        eos_display_perf_line(NULL, 0, 127);

        /* The composed lines are what the panel draws: the header fills
         * the first six cells and nothing after them. */
        memset(g_screen, 0xff, sizeof(g_screen));
        eos_display_init(test_display_pixel);
        eos_display_scene_title(line, 3);
        eos_display_show(0, line);
        check(screen_lit_rect(1, 0, 6, 10) != 0,
              "the header starts at the left", __LINE__);
        check(screen_lit_rect(50, 0, 78, 10) == 0,
              "the header stops after its text", __LINE__);
    }
}

static void test_tap_tempo(void) {

    t_eos_ui ui;

    eos_ui_init(&ui);

    CHECK(eos_ui_tap_tempo(&ui, 0) == 0);
    CHECK(eos_ui_tap_tempo(&ui, 500) == 120);
    CHECK(eos_ui_tap_tempo(&ui, 1000) == 120);
    CHECK(eos_ui_tap_tempo(&ui, 1510) == 119);
    CHECK(eos_ui_tap_tempo(&ui, 2000) == 120);
    CHECK(eos_ui_tap_tempo(&ui, 2500) == 120);

    /* A long pause starts a new run instead of averaging across it. */
    CHECK(eos_ui_tap_tempo(&ui, 6000) == 0);
    CHECK(eos_ui_tap_tempo(&ui, 6500) == 120);

    /* A stray double hit neither sets nor restarts the tempo. */
    eos_ui_init(&ui);
    CHECK(eos_ui_tap_tempo(&ui, 0) == 0);
    CHECK(eos_ui_tap_tempo(&ui, 100) == 0);
    CHECK(eos_ui_tap_tempo(&ui, 500) == 120);

    /* The tap range is the tempo range. */
    eos_ui_init(&ui);
    CHECK(eos_ui_tap_tempo(&ui, 0) == 0);
    CHECK(eos_ui_tap_tempo(&ui, 3000) == 20);
    eos_ui_init(&ui);
    CHECK(eos_ui_tap_tempo(&ui, 0) == 0);
    CHECK(eos_ui_tap_tempo(&ui, 200) == 300);

    CHECK(eos_ui_tap_tempo(NULL, 1000) == 0);
}

static void test_scenes(void) {

    static t_eos_scene scenes[EOS_SCENE_COUNT];
    t_eos_scene_ctx ctx;
    uint8_t i;

    for (i = 0; i < EOS_SCENE_COUNT; i++) {
        eos_scene_defaults(&scenes[i], i);
    }

    eos_scene_init(&ctx, scenes);

    CHECK(eos_scene_gain(&ctx, 3) == 255);
    CHECK(eos_scene_gate_mask(&ctx) == 0xffff);

    scenes[1].mute = 0x0008;
    eos_scene_select(&ctx, 1, 1000);

    CHECK(eos_scene_fading(&ctx) == true);
    CHECK(eos_scene_gate_mask(&ctx) == 0xfff7);
    CHECK(eos_scene_gain(&ctx, 3) == 255);

    eos_scene_tick(&ctx, 500);
    CHECK(eos_scene_gain(&ctx, 3) == 127);

    eos_scene_tick(&ctx, 500);
    CHECK(eos_scene_fading(&ctx) == false);
    CHECK(eos_scene_gain(&ctx, 3) == 0);

    /* Solo overrides mute. */
    eos_scene_clear(&scenes[1]);
    eos_scene_toggle_solo(&scenes[1], 2);
    CHECK(eos_scene_part_audible(&scenes[1], 2) == true);
    CHECK(eos_scene_part_audible(&scenes[1], 3) == false);

    eos_scene_select(&ctx, 0, 0);
    CHECK(eos_scene_fading(&ctx) == false);
    CHECK(eos_scene_gain(&ctx, 3) == 255);
}

static int memory_write(void *ctx, const uint8_t *data, uint32_t length) {

    t_memory_file *memory = (t_memory_file *)ctx;

    if ((memory == NULL) || (memory->length + length > memory->capacity)) {
        return -1;
    }

    memcpy(memory->data + memory->length, data, length);
    memory->length += length;

    return 0;
}

static int memory_read(void *ctx, uint8_t *data, uint32_t length) {

    t_memory_file *memory = (t_memory_file *)ctx;

    if ((memory == NULL) || (memory->read_pos + length > memory->length)) {
        return -1;
    }

    memcpy(data, memory->data + memory->read_pos, length);
    memory->read_pos += length;

    return 0;
}

/*----- End of file --------------------------------------------------*/
