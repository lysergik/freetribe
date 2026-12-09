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
 * @file    test_seq.c
 *
 * @brief   Sequencer checks: playhead, step timing, locks and chains.
 *
 * Moved out of test_eos.c unchanged when the suite was split by concern.
 */

#include "test_host.h"


typedef struct {
    int count;
    uint8_t part[1024];
    uint8_t note[1024];
    uint32_t gate[1024];
    uint8_t flags[1024];
    uint8_t instance[1024];
    uint8_t instances[1024];
} t_recording;


/*----- Sequencer: playhead, locks and chains -------------------------*/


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


void run_seq(void) {

    test_locks();
    test_lock_clipboard();
    test_lock_modes();
    test_chain();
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
}


/*----- End of file --------------------------------------------------*/
