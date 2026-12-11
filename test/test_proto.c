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
 * @file    test_proto.c
 *
 * @brief   Shared block ABI, publisher, patch file, live ring and DSP
 *          request guard checks.
 *
 * Moved out of test_eos.c unchanged when the suite was split by concern.
 */

#include "test_host.h"


typedef struct {
    uint8_t *data;
    uint32_t capacity;
    uint32_t length;
    uint32_t read_pos;
} t_memory_file;

static int memory_write(void *ctx, const uint8_t *data, uint32_t length);
static int memory_read(void *ctx, uint8_t *data, uint32_t length);


/*----- Shared block ABI, publisher, patch file, live ring, DSP guard --*/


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

    /* A release must still get through when the ring is full, or the note it
     * releases is left sounding. */
    check(eos_live_note_off(&ring, 0, 42), "full ring accepts a release",
          __LINE__);
    check(eos_live_pending(&ring) == EOS_LIVE_RING, "release replaced an event",
          __LINE__);

    check(eos_live_drain(&ring, out, 4) == 4, "drain capped", __LINE__);
    check(out[0].note == 0, "order kept", __LINE__);

    check(!eos_live_note_on(&ring, EOS_PART_COUNT, 1, 1),
          "bad part refused", __LINE__);
    check(!eos_live_note_on(&ring, 0, 200, 1), "bad note refused", __LINE__);

    /* Pads are chromatic from C4. */
    check(eos_ui_note_of(0) == 48, "pad 1 is C4", __LINE__);
    check(eos_ui_note_of(15) == 63, "pad 16 is D#5", __LINE__);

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

    CHECK(EOS_SHARED_VERSION == 3);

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
    CHECK_SIZE(t_eos_param_publish, 1936);
    CHECK_SIZE(t_eos_shared, 37680);

    /* The transport controls, where version 3 added the play request. */
    CHECK_OFFSET(t_eos_control, gate_mask, 0);
    CHECK_OFFSET(t_eos_control, fill, 2);
    CHECK_OFFSET(t_eos_control, modwheel, 3);
    CHECK_OFFSET(t_eos_control, tempo_milli, 4);
    CHECK_OFFSET(t_eos_control, control_seq, 8);
    CHECK_OFFSET(t_eos_control, seek_step, 12);
    CHECK_OFFSET(t_eos_control, seek_seq, 16);
    CHECK_OFFSET(t_eos_control, aftertouch, 20);
    CHECK_OFFSET(t_eos_control, playing, 21);
    CHECK_OFFSET(t_eos_control, reserved, 22);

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
    CHECK_OFFSET(t_eos_shared, params, 35744);

    /* The block still ends well below the sample arena above it. */
    CHECK((EOS_SHARED_OFFSET + sizeof(t_eos_shared)) <=
          EOS_SAMPLE_ARENA_OFFSET);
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

    /* The static parameters travel in their own block, so a knob move cannot
     * be lost behind a 16 KiB pattern publish. */
    editor.part[2].p[EOS_P_CUTOFF] = 777;
    editor.master[EOS_M_FX_TYPE] = 3;
    editor.master[EOS_M_FX_MIX] = 900;
    eos_publish_params(&publish, &editor);
    CHECK(shared.params.seq == 1);
    CHECK(shared.params.part[2][EOS_P_CUTOFF] == 777);
    CHECK(shared.params.master[EOS_M_FX_TYPE] == 3);
    CHECK(shared.params.master[EOS_M_FX_MIX] == 900);

    eos_publish_playing(&publish, true);
    CHECK(shared.control.playing == 1);
    CHECK(shared.control.control_seq == 3);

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


/* Write a pattern, then read it back: the return value is the parser's. */
static int _patch_read_result(const t_eos_pattern *source) {

    static t_eos_pattern restored;
    static uint8_t file[100000];
    t_memory_file memory;

    memset(&memory, 0, sizeof(memory));
    memory.data = file;
    memory.capacity = sizeof(file);

    if (eos_patch_write(source, memory_write, &memory) != 0) {
        return -1000;
    }

    memory.read_pos = 0;

    return eos_patch_read(&restored, memory_read, &memory);
}

static uint32_t _test_crc32(const uint8_t *data, uint32_t length) {

    uint32_t crc = 0xffffffffu;
    uint8_t bit;

    while (length--) {

        crc ^= *data++;

        for (bit = 0; bit < 8u; bit++) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
        }
    }

    return crc ^ 0xffffffffu;
}

/* Payload start of a section, or 0 when it is missing. */
static uint32_t _section_payload(const uint8_t *file, uint32_t length,
                                 uint8_t wanted) {

    uint32_t pos = 14u;

    while ((pos + 5u) <= length) {

        uint32_t section = (uint32_t)file[pos + 1u] |
                           ((uint32_t)file[pos + 2u] << 8) |
                           ((uint32_t)file[pos + 3u] << 16) |
                           ((uint32_t)file[pos + 4u] << 24);

        if (file[pos] == wanted) {
            return pos + 5u;
        }

        if (section > (length - pos - 5u)) {
            return 0;
        }

        pos += 5u + section;
    }

    return 0;
}

static void test_patch_validate(void) {

    static t_eos_pattern pattern;
    static t_eos_pattern defaults;
    static t_eos_pattern restored;

    eos_patch_defaults(&pattern);
    CHECK(eos_patch_validate(&pattern));
    CHECK(!eos_patch_validate(NULL));

    /* Every boundary is accepted, including the rest note and a 255 gate. */
    pattern.part[0].midi_ch = 15;
    pattern.part[0].pad = EOS_PAD_COUNT - 1;
    pattern.part[0].scale = EOS_SCALE_COUNT - 1;
    pattern.part[0].root = EOS_ROOT_COUNT - 1;
    pattern.pattern[0].length = EOS_MAX_STEPS;
    pattern.pattern[0].play_mode = EOS_PLAY_MODE_COUNT - 1;
    pattern.pattern[0].shuffle = 127;
    pattern.pattern[0].root_note = EOS_ROOT_COUNT - 1;
    pattern.pattern[0].scale = EOS_SCALE_COUNT - 1;
    pattern.pattern[0].steps[0].note = EOS_DSP_NO_NOTE;
    pattern.pattern[0].steps[0].vel = 127;
    pattern.pattern[0].steps[0].gate = 255;
    pattern.pattern[0].steps[0].prob = 127;
    pattern.pattern[0].steps[0].micro = -24;
    pattern.pattern[0].steps[0].ratchet = EOS_RATCHET_MAX;
    pattern.part[0].p[EOS_P_CUTOFF] = EOS_PARAM_MAX;
    pattern.swing = 100;
    pattern.root = EOS_ROOT_COUNT - 1;
    pattern.scale = EOS_SCALE_COUNT - 1;
    pattern.master[EOS_M_FX_TYPE] = EOS_FX_COUNT - 1;
    pattern.master[EOS_M_FX_MIX] = EOS_PARAM_MAX;

    /* A field that reaches the engine or names a slot is refused by the
     * read, not clamped. The parser still repairs fields it can clamp
     * safely. */
    eos_patch_defaults(&pattern);
    pattern.part[0].midi_ch = 16;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.part[0].pad = EOS_PAD_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.part[0].scale = EOS_SCALE_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.part[0].root = EOS_ROOT_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].shuffle = 128;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].root_note = EOS_ROOT_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].scale = EOS_SCALE_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].note = 128;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].vel = 0;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].vel = 128;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].gate = 0;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].flags = 0x20;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].prob = 128;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].micro = 25;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].micro = -25;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].ratchet = 0;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].ratchet = EOS_RATCHET_MAX + 1;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.swing = 101;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.root = EOS_ROOT_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.scale = EOS_SCALE_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.master[EOS_M_FX_TYPE] = EOS_FX_COUNT;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.master[EOS_M_FX_MIX] = EOS_PARAM_MAX + 1;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);
    pattern.master[EOS_M_TEMPO_SYNC] = EOS_PARAM_MAX + 1;
    CHECK(_patch_read_result(&pattern) == EOS_PATCH_E_INVALID);

    eos_patch_defaults(&pattern);

    eos_patch_defaults(&pattern);

    /* The parser normalises some fields; the validator still rejects a raw
     * struct that carries them out of range. */
    eos_patch_defaults(&pattern);
    pattern.part[0].p[EOS_P_CUTOFF] = EOS_PARAM_MAX + 1;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.part[0].p[EOS_P_VOICE_CAP] = 0;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.part[0].p[EOS_P_FILTER_TYPE] = EOS_PARAM_MAX;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.part[0].engine = EOS_ENGINE_COUNT;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.pattern[0].length = 0;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.pattern[0].play_mode = EOS_PLAY_MODE_COUNT;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].lock_count = EOS_STEP_LOCK_COUNT + 1;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);
    pattern.part[0].mod.slot[0].source = EOS_SRC_COUNT;
    CHECK(!eos_patch_validate(&pattern));

    eos_patch_defaults(&pattern);

    eos_patch_defaults(&pattern);
    pattern.pattern[0].steps[0].lock_count = 1;
    pattern.pattern[0].steps[0].locks[0].param = EOS_P_VOICE_CAP;
    pattern.pattern[0].steps[0].locks[0].value = 0;
    CHECK(!eos_patch_validate(&pattern));

    /* A step that claims more locks than the format allows is refused
     * before its stream can shift the following steps. */
    {
        static uint8_t file[100000];
        t_memory_file memory;
        uint32_t patterns;
        uint32_t lock_byte;

        eos_patch_defaults(&pattern);
        memset(&memory, 0, sizeof(memory));
        memory.data = file;
        memory.capacity = sizeof(file);
        CHECK(eos_patch_write(&pattern, memory_write, &memory) == 0);

        patterns = _section_payload(memory.data, memory.length,
                                    EOS_TAG_PATTERNS);
        CHECK(patterns != 0);

        lock_byte = patterns + 8u + 7u;
        CHECK(file[lock_byte] == 0);
        file[lock_byte] = 9;

        {
            uint32_t crc = _test_crc32(&file[14], memory.length - 14u);

            file[10] = (uint8_t)(crc & 0xff);
            file[11] = (uint8_t)((crc >> 8) & 0xff);
            file[12] = (uint8_t)((crc >> 16) & 0xff);
            file[13] = (uint8_t)((crc >> 24) & 0xff);
        }

        memory.read_pos = 0;
        CHECK(eos_patch_read(&restored, memory_read, &memory) ==
              EOS_PATCH_E_INVALID);

        eos_patch_defaults(&defaults);
        CHECK(memcmp(&restored, &defaults, sizeof(restored)) == 0);
    }
}


static void test_dsp_boot(void) {

    t_dsp_boot boot;

    /* Nothing loaded yet: no attempt, no deadline, no fault. */
    dev_dsp_boot_init(&boot, 3, 500);
    check(boot.fault == DSP_FAULT_NONE, "a fresh boot has no fault",
          __LINE__);
    check(boot.attempts == 0, "a fresh boot has no attempt", __LINE__);
    check(!boot.fallback, "a fresh boot is not the fallback", __LINE__);
    check(dev_dsp_boot_poll(&boot, 0) == DSP_BOOT_WAIT,
          "a boot that has not loaded just waits", __LINE__);

    /* Success: ready ends the deadline, and no later poll faults it. */
    dev_dsp_boot_init(&boot, 3, 500);
    check(dev_dsp_boot_attempt(&boot, true, 1000) == DSP_BOOT_WAIT,
          "a loaded image starts the deadline", __LINE__);
    check(dev_dsp_boot_poll(&boot, 1500) == DSP_BOOT_WAIT,
          "ready at the limit is in time", __LINE__);
    check(dev_dsp_boot_version(&boot, DSP_PROTOCOL_VERSION) ==
          DSP_BOOT_READY, "a ready message ends the wait", __LINE__);
    check(dev_dsp_boot_poll(&boot, 99999) == DSP_BOOT_WAIT,
          "a ready DSP never times out", __LINE__);
    check(boot.attempts == 1, "a good boot takes one attempt", __LINE__);
    check(boot.seen_version == DSP_PROTOCOL_VERSION,
          "an accepted DSP records its version", __LINE__);

    /* The DSP must agree on the message protocol. A wrong number is a final
     * fault: the two images disagree and a reload cannot fix that. */
    dev_dsp_boot_init(&boot, 3, 500);
    check(boot.expected_version == DSP_PROTOCOL_VERSION,
          "a fresh boot expects this build's protocol", __LINE__);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_version(&boot, DSP_PROTOCOL_VERSION + 1) ==
          DSP_BOOT_FAULT);
    CHECK(boot.fault == DSP_FAULT_VERSION);
    check(boot.seen_version == DSP_PROTOCOL_VERSION + 1,
          "a refused DSP records the version it sent", __LINE__);
    CHECK(dev_dsp_boot_poll(&boot, 1) == DSP_BOOT_FAULT);
    check(dev_dsp_boot_attempt(&boot, true, 100) == DSP_BOOT_FAULT,
          "a version fault is not retried", __LINE__);
    check(dev_dsp_boot_version(&boot, DSP_PROTOCOL_VERSION) ==
          DSP_BOOT_FAULT, "a late good version does not clear it", __LINE__);

    /* Version 0 is a DSP that sends no version at all: an old build. */
    dev_dsp_boot_init(&boot, 3, 500);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_version(&boot, 0) == DSP_BOOT_FAULT);
    CHECK(boot.fault == DSP_FAULT_VERSION);

    dev_dsp_boot_init(&boot, 3, 500);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_version(&boot, 0xffffu) == DSP_BOOT_FAULT);
    CHECK(boot.fault == DSP_FAULT_VERSION);

    /* A silent DSP: two retries, then a named fault. */
    dev_dsp_boot_init(&boot, 3, 500);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 500) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 501) == DSP_BOOT_RETRY);
    CHECK(boot.attempts == 1);
    check(dev_dsp_boot_poll(&boot, 600) == DSP_BOOT_WAIT,
          "a retry is reported once", __LINE__);
    CHECK(dev_dsp_boot_attempt(&boot, true, 600) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 1101) == DSP_BOOT_RETRY);
    CHECK(dev_dsp_boot_attempt(&boot, true, 1200) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 1701) == DSP_BOOT_FAULT);
    CHECK(boot.attempts == 3);
    CHECK(boot.fault == DSP_FAULT_READY);
    CHECK(dev_dsp_boot_poll(&boot, 2000) == DSP_BOOT_FAULT);
    check(dev_dsp_boot_attempt(&boot, true, 3000) == DSP_BOOT_FAULT,
          "a fault is not cleared by another load", __LINE__);
    CHECK(boot.attempts == 3);
    check(dev_dsp_boot_version(&boot, DSP_PROTOCOL_VERSION) ==
          DSP_BOOT_FAULT, "a late ready does not clear a fault", __LINE__);

    /* A loader that refuses the image faults at once, without a retry. */
    dev_dsp_boot_init(&boot, 3, 500);
    CHECK(dev_dsp_boot_attempt(&boot, false, 0) == DSP_BOOT_FAULT);
    CHECK(boot.fault == DSP_FAULT_LOADER);
    CHECK(boot.attempts == 1);
    CHECK(dev_dsp_boot_poll(&boot, 0) == DSP_BOOT_FAULT);

    /* Zero attempts means one, so a missing value cannot loop for ever. */
    dev_dsp_boot_init(&boot, 0, 10);
    CHECK(boot.max_attempts == 1);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 11) == DSP_BOOT_FAULT);

    /* The fallback re-arms after a fault with one attempt. */
    dev_dsp_boot_init(&boot, 3, 500);
    CHECK(dev_dsp_boot_attempt(&boot, false, 0) == DSP_BOOT_FAULT);
    CHECK(boot.fault == DSP_FAULT_LOADER);
    check(!dev_dsp_boot_is_fallback(&boot),
          "the primary is not the fallback", __LINE__);
    dev_dsp_boot_fallback(&boot, 500);
    check(boot.fault == DSP_FAULT_NONE, "fallback clears the fault", __LINE__);
    check(boot.attempts == 0, "fallback resets the attempts", __LINE__);
    check(boot.max_attempts == 1, "fallback has one attempt", __LINE__);
    check(dev_dsp_boot_is_fallback(&boot), "fallback is marked", __LINE__);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_version(&boot, DSP_PROTOCOL_VERSION) == DSP_BOOT_READY);
    check(dev_dsp_boot_is_fallback(&boot),
          "fallback stays marked after ready", __LINE__);

    /* A silent fallback faults once: no retry loop. */
    dev_dsp_boot_init(&boot, 3, 500);
    CHECK(dev_dsp_boot_attempt(&boot, false, 0) == DSP_BOOT_FAULT);
    dev_dsp_boot_fallback(&boot, 500);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 501) == DSP_BOOT_FAULT);
    CHECK(boot.fault == DSP_FAULT_READY);
    CHECK(boot.attempts == 1);

    /* The millisecond counter wraps after 49 days; the deadline must not
     * fire early because of it. */
    dev_dsp_boot_init(&boot, 2, 32);
    CHECK(dev_dsp_boot_attempt(&boot, true, 0xfffffff0u) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 0x00000010u) == DSP_BOOT_WAIT);
    CHECK(dev_dsp_boot_poll(&boot, 0x00000011u) == DSP_BOOT_RETRY);

    /* A null state is not a crash. */
    dev_dsp_boot_init(NULL, 3, 500);
    CHECK(dev_dsp_boot_attempt(NULL, true, 0) == DSP_BOOT_FAULT);
    CHECK(dev_dsp_boot_poll(NULL, 0) == DSP_BOOT_FAULT);
    CHECK(dev_dsp_boot_version(NULL, DSP_PROTOCOL_VERSION) == DSP_BOOT_FAULT);

    /* The fault names are distinct, for the log and the fatal screen. */
    check(strcmp(dev_dsp_fault_name(DSP_FAULT_NONE),
                 dev_dsp_fault_name(DSP_FAULT_LOADER)) != 0,
          "no fault and a loader fault have different names", __LINE__);
    check(strcmp(dev_dsp_fault_name(DSP_FAULT_LOADER),
                 dev_dsp_fault_name(DSP_FAULT_READY)) != 0,
          "a loader fault and a ready fault have different names",
          __LINE__);
    check(strcmp(dev_dsp_fault_name(DSP_FAULT_READY),
                 dev_dsp_fault_name(DSP_FAULT_VERSION)) != 0,
          "a ready fault and a version fault have different names",
          __LINE__);
    CHECK(dev_dsp_fault_name((t_dsp_fault)99) != NULL);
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


void run_proto(void) {

    test_layout();
    test_shared_layout();
    test_publish();
    test_patch_roundtrip();
    test_patch_rejects();
    test_patch_validate();
    test_live();
    test_dsp_guard();
    test_dsp_boot();
}


/*----- End of file --------------------------------------------------*/
