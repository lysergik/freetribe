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
 * @file    test_dsp.c
 *
 * @brief   Runs the real DSP engine on the host and listens to it.
 *
 * The engine only touches hardware through the address of the shared block,
 * so this harness maps that address, publishes a pattern the way the CPU
 * does, and measures the samples the engine produces: silence, level, the
 * frequency of a note, an octave, mutes, release and a modulated pitch.
 *
 * Nothing here replaces a Blackfin. It runs the same C, so an oscillator
 * that is silent, a filter that never opens or a matrix that does not
 * reach the audio path fails here instead of on the bench.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <sys/mman.h>
#include <unistd.h>

#include "module.h"
#include "types.h"

#include "eos_mod.h"
#include "eos_param.h"
#include "eos_pattern.h"
#include "eos_proto.h"
#include "eos_shared.h"

/*----- Macros -------------------------------------------------------*/

#define CAPTURE_FRAMES 96000u ///< Two seconds at 48 kHz.
#define SYNC_FRAMES 64u      ///< The engine reads shared memory this often.
#define FRAMES_PER_STEP 6000u ///< 120 BPM sixteenths at 48 kHz.
#define OUTPUT_SCALE 2147483647.0 ///< Full scale of a fract32.

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

#define CHECK(condition) check((condition), #condition, __LINE__)

/*----- Static variable definitions ----------------------------------*/

static int g_checks;
static int g_failures;
static volatile t_eos_shared *g_shared;
static float g_left[CAPTURE_FRAMES];
static uint32_t g_written;

/*----- Static function prototypes -----------------------------------*/

static void check(bool condition, const char *what, int line);
static volatile t_eos_shared *map_shared(void);
static void render(uint32_t frames);
static void setup(uint16_t gate_mask, uint8_t note);
static void start_transport(void);
static float peak_of(uint32_t from, uint32_t to);
static float rms_of(uint32_t from, uint32_t to);
static uint32_t crossings_of(uint32_t from, uint32_t to);
static bool bounded(uint32_t from, uint32_t to);

/*----- Extern function implementations ------------------------------*/

int main(void) {

    float level;

    g_shared = map_shared();

    /* Everything below is meaningless if the engine is not looking at the
     * block this harness owns. */
    CHECK(g_shared != 0);
    CHECK((const void *)eos_shared_dsp() == (const void *)EOS_SHARED_DSP_BASE);

    if (g_shared == 0) {
        printf("%d checks, %d failures\n", g_checks, g_failures);
        return 1;
    }

    /* No part parameter may be mistaken for a global control: the engine
     * tells them apart by the top nibble, and every part address has to
     * fall outside it. */
    {
        uint8_t part;

        for (part = 0; part < EOS_PART_COUNT; part++) {
            CHECK(((uint16_t)((uint16_t)part << 8) & EOS_DSP_GLOBAL_MASK) !=
                  EOS_DSP_GLOBAL_BASE);
        }
    }

    /* The transport is off, so nothing may sound even with a pattern. */
    setup(0xffffu, 60);
    g_written = 0;
    render(1000);
    CHECK(peak_of(0, g_written) == 0.0f);

    /* A note plays, at the pitch it was written for: a square wave at
     * C4 crosses zero 523 times a second. */
    setup(0xffffu, 60);
    g_written = 0;
    start_transport();
    render(5000);

    /* The transport really reached the engine, not just this harness. */
    CHECK(g_shared->playhead.playing != 0);
    CHECK(g_shared->playhead.frames_per_step == FRAMES_PER_STEP);

    level = peak_of(500, 5000);
    CHECK(level > 0.02f);
    CHECK(level <= 1.0f);
    CHECK(rms_of(500, 5000) > 0.01f);
    CHECK(bounded(0, g_written));

    {
        uint32_t crossings = crossings_of(500, 5000);
        float seconds = (5000.0f - 500.0f) / 48000.0f;
        float hz = (float)crossings / (2.0f * seconds);

        /* C4 is 261.63 Hz. Ten percent covers the crossing count landing on
         * a sample boundary; a wrong octave or a dead oscillator does not. */
        CHECK(hz > 235.0f);
        CHECK(hz < 288.0f);
    }

    /* An octave higher is twice as many crossings in the same window. */
    {
        uint32_t low;
        uint32_t high;

        setup(0xffffu, 60);
        g_written = 0;
        start_transport();
        render(5000);
        low = crossings_of(500, 5000);

        setup(0xffffu, 72);
        g_written = 0;
        start_transport();
        render(5000);
        high = crossings_of(500, 5000);

        CHECK(low > 10u);
        CHECK(high > (low * 17u) / 10u);
        CHECK(high < (low * 23u) / 10u);
    }

    /* A muted part does not trigger at all. */
    setup(0x0000u, 60);
    g_written = 0;
    start_transport();
    render(5000);
    CHECK(peak_of(0, g_written) == 0.0f);

    /* Stopping the transport lets the gate and the release finish, then the
     * voice must be gone rather than stuck on. */
    setup(0xffffu, 60);
    g_written = 0;
    start_transport();
    render(2000);
    CHECK(peak_of(500, 2000) > 0.02f);
    module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
    render(48000);
    CHECK(peak_of(g_written - 4800u, g_written) == 0.0f);

    /* A mod wheel routed to oscillator pitch must be audible: a full wheel
     * at full depth is four octaves, which is four times the crossings. */
    {
        uint32_t plain;
        uint32_t modulated;

        setup(0xffffu, 60);
        g_written = 0;
        start_transport();
        render(5000);
        plain = crossings_of(500, 5000);

        setup(0xffffu, 60);
        g_shared->mods.part[0].slot[0].source = EOS_SRC_MODWHEEL;
        g_shared->mods.part[0].slot[0].dest = EOS_P_OSC1_PITCH;
        g_shared->mods.part[0].slot[0].depth = EOS_MOD_DEPTH_MAX;
        g_shared->control.modwheel = 127;
        g_written = 0;
        start_transport();
        render(5000);
        modulated = crossings_of(500, 5000);

        CHECK(plain > 10u);
        CHECK(modulated > plain * 2u);
        CHECK(bounded(0, g_written));
    }

    module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);

    printf("%d checks, %d failures\n", g_checks, g_failures);

    return (g_failures == 0) ? 0 : 1;
}

/*----- Static function implementations ------------------------------*/

static void check(bool condition, const char *what, int line) {

    g_checks++;

    if (!condition) {
        g_failures++;
        printf("FAIL line %d: %s\n", line, what);
    }
}

/**
 * @brief   Map the shared block where the DSP expects to find it.
 *
 * The engine calls eos_shared_dsp(), which is an address, not a pointer the
 * caller can choose. Mapping that address keeps the code under test exactly
 * as it is on target; nothing in the firmware knows this is a host.
 */
static volatile t_eos_shared *map_shared(void) {

    long page = sysconf(_SC_PAGESIZE);
    size_t length;
    void *where = (void *)(uintptr_t)EOS_SHARED_DSP_BASE;
    void *mapped;

    if (page <= 0) {
        return 0;
    }

    length = (sizeof(t_eos_shared) + (size_t)page - 1u) & ~((size_t)page - 1u);

    mapped = mmap(where, length, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (mapped == MAP_FAILED) {
        return 0;
    }

    memset(mapped, 0, length);

    return (volatile t_eos_shared *)mapped;
}

/** Run the engine, keeping the left channel of what it produced. */
static void render(uint32_t frames) {

    fract32 in[2] = {0, 0};
    fract32 out[2] = {0, 0};
    uint32_t i;

    for (i = 0; i < frames; i++) {

        module_process(in, out);

        if (g_written < CAPTURE_FRAMES) {
            g_left[g_written] = (float)((double)out[0] / OUTPUT_SCALE);
            g_written++;
        }
    }
}

/**
 * @brief   Publish a pattern the way the CPU does and adopt it.
 *
 * Part 1 plays the note on all sixteen steps; every other part is a one
 * step rest, so only the part under test can make a sound. The sequence
 * number is written last, as the double buffer rule requires.
 */
static void setup(uint16_t gate_mask, uint8_t note) {

    static t_eos_dsp_pattern pattern;
    uint8_t part;
    uint8_t step;

    module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
    memset((void *)g_shared, 0, sizeof(t_eos_shared));
    memset(pattern.parts, 0, sizeof(pattern.parts));

    pattern.seq = 0;
    pattern.tempo_milli = 120000u;
    pattern.gate_mask = gate_mask;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        pattern.parts[part].length = 1;
        pattern.parts[part].steps[0].note = EOS_DSP_NO_NOTE;
    }

    pattern.parts[0].length = 16;

    for (step = 0; step < 16; step++) {

        t_eos_dsp_step *s = &pattern.parts[0].steps[step];

        s->note = note;
        s->vel = 100;
        s->gate = 255;
        s->flags = EOS_DSP_STEP_ACTIVE;
        s->prob = 127;
        s->ratchet = 1;
    }

    memcpy((void *)&g_shared->ipc.pattern[0], &pattern, sizeof(pattern));
    g_shared->ipc.pattern[0].seq = 1;

    g_shared->control.tempo_milli = 120000u;
    g_shared->control.gate_mask = gate_mask;

    /* The CPU publishes the scene levels with the pattern; without them the
     * engine is right to treat every part as turned down. */
    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_shared->gain.gain[part] = EOS_GAIN_UNITY;
    }

    module_init();

    /* One control period with the transport off adopts the pattern, the
     * tempo and the gate mask before any note is due. */
    render(SYNC_FRAMES);

    /* A square wave at full level, filter wide open, so the measurement is
     * about the engine and not about the shape of an envelope. */
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_ANALOG);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_RESONANCE), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

static void start_transport(void) {

    module_set_param(EOS_DSP_TRANSPORT_PARAM, 1);
}

static float peak_of(uint32_t from, uint32_t to) {

    float peak = 0.0f;
    uint32_t i;

    for (i = from; i < to; i++) {

        float value = fabsf(g_left[i]);

        if (value > peak) {
            peak = value;
        }
    }

    return peak;
}

static float rms_of(uint32_t from, uint32_t to) {

    float sum = 0.0f;
    uint32_t i;

    if (to <= from) {
        return 0.0f;
    }

    for (i = from; i < to; i++) {
        sum += g_left[i] * g_left[i];
    }

    return sqrtf(sum / (float)(to - from));
}

/** Sign changes, which is twice the frequency of a square wave. */
static uint32_t crossings_of(uint32_t from, uint32_t to) {

    uint32_t count = 0;
    uint32_t i;

    for (i = from + 1u; i < to; i++) {
        if ((g_left[i - 1u] < 0.0f) != (g_left[i] < 0.0f)) {
            count++;
        }
    }

    return count;
}

/** No sample may leave the codec's range or be a NaN. */
static bool bounded(uint32_t from, uint32_t to) {

    uint32_t i;

    for (i = from; i < to; i++) {

        if (!isfinite(g_left[i])) {
            return false;
        }

        if ((g_left[i] > 1.0f) || (g_left[i] < -1.0f)) {
            return false;
        }
    }

    return true;
}

/*----- End of file --------------------------------------------------*/
