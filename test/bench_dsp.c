/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

----------------------------------------------------------------------*/

/**
 * @file    bench_dsp.c
 *
 * @brief   How much of a block the sound engine costs.
 *
 * The engine has to fill 48000 frames a second whether it is playing one
 * note or thirty two with every oscillator slot and an effect on every part.
 * Nothing in the host tests says whether that fits in the time between two
 * blocks, so this runs the real engine at a chosen load and times it.
 *
 * The number that matters is the time per 128 frame block, because the DSP
 * gets one block per interrupt: at 48 kHz a block is 2.667 ms of audio, so
 * the engine has to cost less than that on the machine it runs on. The host
 * is not that machine, but it is a fixed reference point, and the step
 * counter in icount.c turns the same block into an instruction count, which
 * is the part that does carry across a clock speed.
 *
 *   ./bench_dsp                     32 voices, 2000 blocks, effects on
 *   BENCH_VOICES=0 ./bench_dsp      the sequencer alone, no notes
 *   BENCH_VOICES=8 BENCH_BLOCKS=500 ./bench_dsp
 *   BENCH_MARK=1 ./bench_dsp        stop either side of one block for icount
 *
 * The default patch is a low pass filter and three oscillators, which is not
 * the most expensive patch the engine can be asked for. Two switches move it
 * closer to one:
 *
 *   BENCH_FILTER=ladder ./bench_dsp   any of lp hp bp notch ladder acid comb
 *   BENCH_SAMPLE=1 ./bench_dsp        oscillator 1 becomes the sampler, fed a
 *                                     half second of PCM published the way the
 *                                     CPU publishes it
 *   BENCH_OSC=noise ./bench_dsp       oscillator 1 becomes the noise source
 *   BENCH_OSC=karplus ./bench_dsp     oscillator 1 becomes a plucked string
 *   BENCH_OSC2=fm BENCH_OSC3=karplus  oscillator 2 and 3 by type, so the
 *                                     all-analog and special-heavy cases
 *                                     can be measured against each other
 */

/*----- Includes -----------------------------------------------------*/

/* -std=c99 hides the POSIX clock, signals and mapping this file needs. */
#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <sys/mman.h>
#include <unistd.h>

#include "module.h"
#include "types.h"

#include "eos_live.h"
#include "eos_param.h"
#include "eos_pattern.h"
#include "eos_proto.h"
#include "eos_shared.h"

/*----- Macros -------------------------------------------------------*/

#define BLOCK_FRAMES 128u   ///< Frames per interrupt on the DSP.
#define CONTROL_FRAMES 64u  ///< Frames between shared memory reads.
#define SHARED_MAP_BYTES 0x00040000u
#define OUTPUT_SCALE 2147483647.0
#define BLOCKS_DEFAULT 2000u
#define WARMUP_FRAMES 4800u ///< 100 ms, long enough for the envelopes.
#define LIVE_BURST 8u       ///< Notes the engine drains per control period.
#define SAMPLE_FRAMES 24000u ///< Half a second of PCM at 48 kHz.
#define SAMPLE_OFFSET 0x1000u ///< Zero means "no sample" to the bank.
#define ARENA_MAP_BYTES 0x00100000u ///< One MiB of the sample arena.

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

/*----- Static variable definitions ----------------------------------*/

static volatile t_eos_shared *g_shared;
static volatile double g_sink;

/*----- Static function prototypes -----------------------------------*/

static void *map_shared(void);
static int16_t *map_arena(void);
static double now(clockid_t clock_id);
static void render(uint32_t frames);
static void publish_rests(void);
static bool publish_sample(uint8_t slot);
static int filter_from_name(const char *name);
static int osc_from_name(const char *name);
static void setup_part(uint8_t part, uint8_t fx, uint8_t filter, bool sample,
                       uint8_t osc, uint8_t osc2, uint8_t osc3);
static void start_voices(uint32_t voices);

/*----- Extern function implementations ------------------------------*/

int main(void) {

    const char *env;
    uint32_t voices = 32u;
    uint32_t blocks = BLOCKS_DEFAULT;
    uint8_t fx = EOS_FX_CHORUS;
    uint8_t filter = EOS_FILTER_LP;
    uint8_t osc = EOS_OSC_ANALOG;
    uint8_t osc2 = EOS_OSC_ANALOG;
    uint8_t osc3 = EOS_OSC_FM;
    const char *filter_name = "lp";
    const char *osc_name = "analog";
    bool sample = false;
    bool mark = false;
    uint32_t i;
    double started;
    double finished;
    double cpu_started;
    double cpu_finished;
    double audio_seconds;

    if ((env = getenv("BENCH_VOICES")) != 0) {
        voices = (uint32_t)strtoul(env, 0, 10);
    }

    if ((env = getenv("BENCH_BLOCKS")) != 0) {
        blocks = (uint32_t)strtoul(env, 0, 10);
    }

    if (((env = getenv("BENCH_FX")) != 0) && (strtoul(env, 0, 10) == 0u)) {
        fx = EOS_FX_NONE;
    }

    if ((env = getenv("BENCH_FILTER")) != 0) {

        int found = filter_from_name(env);

        if (found < 0) {
            printf("bench: no filter called '%s' (lp hp bp notch ladder "
                   "acid comb)\n", env);
            return 1;
        }

        filter = (uint8_t)found;
        filter_name = env;
    }

    if ((env = getenv("BENCH_SAMPLE")) != 0) {
        sample = strtoul(env, 0, 10) != 0u;
    }

    if ((env = getenv("BENCH_OSC")) != 0) {

        if (strcmp(env, "noise") == 0) {
            osc = EOS_OSC_NOISE;
        } else if (strcmp(env, "karplus") == 0) {
            osc = EOS_OSC_KARPLUS;
        } else {
            printf("bench: no oscillator called '%s' (noise karplus)\n", env);
            return 1;
        }

        osc_name = env;
    }

    if ((env = getenv("BENCH_OSC2")) != 0) {

        int found = osc_from_name(env);

        if (found < 0) {
            printf("bench: no oscillator called '%s' (analog wavetable "
                   "phased fm noise karplus)\n", env);
            return 1;
        }

        osc2 = (uint8_t)found;
    }

    if ((env = getenv("BENCH_OSC3")) != 0) {

        int found = osc_from_name(env);

        if (found < 0) {
            printf("bench: no oscillator called '%s' (analog wavetable "
                   "phased fm noise karplus)\n", env);
            return 1;
        }

        osc3 = (uint8_t)found;
    }

    mark = (getenv("BENCH_MARK") != 0);

    g_shared = map_shared();

    if (g_shared == 0) {
        printf("bench: cannot map the shared block\n");
        return 1;
    }

    publish_rests();
    module_init();
    render(CONTROL_FRAMES);

    /* Published after the engine is up and before any voice starts, which is
     * the order the CPU uses: the bank rebuilds on the sequence number. */
    if (sample && !publish_sample(0)) {
        printf("bench: cannot map the sample arena\n");
        return 1;
    }

    for (i = 0; i < EOS_PART_COUNT; i++) {
        setup_part((uint8_t)i, fx, filter, sample, osc, osc2, osc3);
    }

    /* The master effect is part of the load: a hall on the whole bus costs
     * the same whether one part or sixteen are playing into it. */
    module_set_param(EOS_DSP_MFX_TYPE_PARAM, fx == EOS_FX_NONE ? 0u
                                                              : EOS_FX_HALL);
    module_set_param(EOS_DSP_MFX_MIX_PARAM, 255);
    module_set_param(EOS_DSP_MFX_A_PARAM, 600);
    module_set_param(EOS_DSP_MFX_B_PARAM, 400);
    module_set_param(EOS_DSP_TRANSPORT_PARAM, 1);

    render(CONTROL_FRAMES);
    start_voices(voices);
    render(WARMUP_FRAMES);

    if (mark) {
        raise(SIGSTOP);
        started = now(CLOCK_MONOTONIC);
        cpu_started = now(CLOCK_PROCESS_CPUTIME_ID);
        render(BLOCK_FRAMES);
        cpu_finished = now(CLOCK_PROCESS_CPUTIME_ID);
        finished = now(CLOCK_MONOTONIC);
        raise(SIGSTOP);
    } else {
        started = now(CLOCK_MONOTONIC);
        cpu_started = now(CLOCK_PROCESS_CPUTIME_ID);

        for (i = 0; i < blocks; i++) {
            render(BLOCK_FRAMES);
        }

        cpu_finished = now(CLOCK_PROCESS_CPUTIME_ID);
        finished = now(CLOCK_MONOTONIC);
    }

    audio_seconds = (double)(blocks * BLOCK_FRAMES) / 48000.0;

    /* Both clocks, because a wall clock on a shared machine measures being
     * descheduled as often as it measures work: the CPU time is the one that
     * follows the instruction count. */
    printf("voices=%u blocks=%u fx=%s filter=%s sample=%s osc=%s "
           "ns_block=%.1f cpu_ns_block=%.1f us_frame=%.4f "
           "realtime=%.2f%%\n",
           voices, mark ? 1u : blocks, fx == EOS_FX_NONE ? "off" : "on",
           filter_name, sample ? "on" : "off", osc_name,
           ((finished - started) * 1.0e9) / (mark ? 1.0 : (double)blocks),
           ((cpu_finished - cpu_started) * 1.0e9) /
               (mark ? 1.0 : (double)blocks),
           ((cpu_finished - cpu_started) * 1.0e6) /
               (mark ? (double)BLOCK_FRAMES : (double)(blocks * BLOCK_FRAMES)),
           ((finished - started) / (mark ? ((double)BLOCK_FRAMES / 48000.0)
                                         : audio_seconds)) * 100.0);

    /* Whatever came out, so that the render cannot be optimised away. */
    if (g_sink == 12345.6789) {
        printf("unreachable\n");
    }

    return 0;
}

/*----- Static function implementations ------------------------------*/

static void *map_shared(void) {

    void *want = (void *)(uintptr_t)EOS_SHARED_DSP_BASE;
    void *got = mmap(want, SHARED_MAP_BYTES, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if ((got == MAP_FAILED) || (got != want)) {
        return 0;
    }

    return got;
}

/**
 * @brief   Map the sample arena where the engine expects to find it.
 *
 * The CPU writes PCM there and publishes the registry entry that points at
 * it; the engine on the host reads the same address it maps on target.
 */
static int16_t *map_arena(void) {

    static int16_t *mapped;
    void *where = (void *)(uintptr_t)EOS_SAMPLE_ARENA_DSP_BASE;

    if (mapped != 0) {
        return mapped;
    }

    mapped = mmap(where, ARENA_MAP_BYTES, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (mapped == MAP_FAILED) {
        mapped = 0;
        return 0;
    }

    memset(mapped, 0, ARENA_MAP_BYTES);

    return mapped;
}

/**
 * @brief   Put half a second of a 220 Hz sine in the arena and publish it.
 *
 * A single cycle would not show the cost of the reads: the sampler plays at
 * the note's rate through the loop, so the tones themselves are irrelevant,
 * but the entry has to be real or the engine skips the read entirely.
 */
static bool publish_sample(uint8_t slot) {

    static int16_t pcm[SAMPLE_FRAMES];
    t_eos_sample_entry entry;
    int16_t *arena;
    uint32_t i;

    if (slot >= EOS_SAMPLE_REGISTRY_SLOTS) {
        return false;
    }

    arena = map_arena();

    if (arena == 0) {
        return false;
    }

    for (i = 0; i < SAMPLE_FRAMES; i++) {
        pcm[i] = (int16_t)(sin(((double)i * 2.0 * 3.14159265358979 * 220.0) /
                               48000.0) *
                           19660.0);
    }

    memcpy((uint8_t *)arena + SAMPLE_OFFSET, pcm, SAMPLE_FRAMES * 2u);

    memset(&entry, 0, sizeof(entry));
    entry.offset = SAMPLE_OFFSET;
    entry.frames = SAMPLE_FRAMES;
    entry.rate = 48000;
    entry.loop_start = 0;
    entry.loop_end = SAMPLE_FRAMES;
    entry.channels = 1;
    entry.root = 60;
    entry.used = 1;

    memcpy((void *)&g_shared->samples.entry[slot], &entry, sizeof(entry));
    g_shared->samples.seq++;

    return true;
}

/**
 * @brief   The engine's filter models, by the name the knob would show.
 *
 * @return  The model, or -1 if the name is not one of them.
 */
static int filter_from_name(const char *name) {

    static const char *const names[EOS_FILTER_COUNT] = {
        "lp", "hp", "bp", "notch", "ladder", "acid", "comb"
    };

    int i;

    for (i = 0; i < (int)EOS_FILTER_COUNT; i++) {

        if (strcmp(name, names[i]) == 0) {
            return i;
        }
    }

    return -1;
}

/**
 * @brief   Oscillator types for the second and third slots.
 *
 * @return  The type, or -1 if the name is not one of them.
 */
static int osc_from_name(const char *name) {

    static const struct {
        const char *name;
        uint8_t type;
    } types[] = {
        { "analog", EOS_OSC_ANALOG },
        { "wavetable", EOS_OSC_WAVETABLE },
        { "phased", EOS_OSC_PHASE_DIST },
        { "fm", EOS_OSC_FM },
        { "noise", EOS_OSC_NOISE },
        { "karplus", EOS_OSC_KARPLUS }
    };

    uint32_t i;

    for (i = 0; i < (uint32_t)(sizeof(types) / sizeof(types[0])); i++) {

        if (strcmp(name, types[i].name) == 0) {
            return (int)types[i].type;
        }
    }

    return -1;
}

static double now(clockid_t clock_id) {

    struct timespec t;

    clock_gettime(clock_id, &t);

    return (double)t.tv_sec + ((double)t.tv_nsec * 1.0e-9);
}

static void render(uint32_t frames) {

    fract32 in[2] = {0, 0};
    fract32 out[2] = {0, 0};
    uint32_t i;

    for (i = 0; i < frames; i++) {

        module_process(in, out);
        g_sink += (double)out[0] / OUTPUT_SCALE;
    }
}

/**
 * A pattern with no notes in it. The sequencer still walks it, so the cost
 * of the playhead and the control period is included, but every voice in the
 * measurement is one this file started and can count.
 */
static void publish_rests(void) {

    static t_eos_dsp_pattern pattern;
    uint8_t part;

    memset(&pattern, 0, sizeof(pattern));

    pattern.tempo_milli = 120000u;
    pattern.gate_mask = 0xffffu;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        pattern.parts[part].length = 1u;
        pattern.parts[part].steps[0].note = EOS_DSP_NO_NOTE;
        pattern.parts[part].steps[0].prob = 127u;
    }

    memcpy((void *)&g_shared->ipc.pattern[0], &pattern, sizeof(pattern));
    g_shared->ipc.pattern[0].seq = 1u;

    g_shared->control.tempo_milli = 120000u;
    g_shared->control.gate_mask = 0xffffu;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_shared->gain.gain[part] = EOS_GAIN_UNITY;
    }
}

/**
 * Every oscillator slot on, filter open, an insert effect and a full amp
 * envelope: the most a part can ask of a voice.
 */
static void setup_part(uint8_t part, uint8_t fx, uint8_t filter, bool sample,
                       uint8_t osc, uint8_t osc2, uint8_t osc3) {

    uint16_t id = (uint16_t)((uint16_t)part << 8);

    module_set_param((uint16_t)(id | EOS_P_AMP_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)(id | EOS_P_AMP_ATTACK), 0);
    module_set_param((uint16_t)(id | EOS_P_AMP_SUSTAIN), EOS_PARAM_MAX);

    if (sample) {

        /* Oscillator 1 becomes the sampler, which replaces its oscillator
         * rather than adding to it: the engine reads the sample once per
         * frame and that read is the thing being measured. Looped, so it is
         * still reading at the end of the block. */
        module_set_param((uint16_t)(id | EOS_P_OSC1_TYPE), EOS_OSC_SAMPLE);
        module_set_param((uint16_t)(id | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
        module_set_param((uint16_t)(id | EOS_P_SAMPLE_SLOT), 0);
        module_set_param((uint16_t)(id | EOS_P_SAMPLE_START), 0);
        module_set_param((uint16_t)(id | EOS_P_SAMPLE_END), EOS_PARAM_MAX);
        module_set_param((uint16_t)(id | EOS_P_SAMPLE_TUNE),
                         EOS_PARAM_MAX / 2);
        module_set_param((uint16_t)(id | EOS_P_SAMPLE_LOOP), EOS_PARAM_MAX);
    } else {

        module_set_param((uint16_t)(id | EOS_P_OSC1_TYPE), osc);
        module_set_param((uint16_t)(id | EOS_P_OSC1_SHAPE), 300);
        module_set_param((uint16_t)(id | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    }

    module_set_param((uint16_t)(id | EOS_P_OSC2_TYPE), osc2);
    module_set_param((uint16_t)(id | EOS_P_OSC2_SHAPE), 0);
    module_set_param((uint16_t)(id | EOS_P_OSC2_LEVEL), EOS_PARAM_MAX);

    module_set_param((uint16_t)(id | EOS_P_OSC3_TYPE), osc3);
    module_set_param((uint16_t)(id | EOS_P_OSC3_LEVEL), EOS_PARAM_MAX);

    module_set_param((uint16_t)(id | EOS_P_CUTOFF), 900);
    module_set_param((uint16_t)(id | EOS_P_RESONANCE), 300);
    module_set_param((uint16_t)(id | EOS_P_FILTER_TYPE), filter);

    module_set_param((uint16_t)(id | EOS_P_IFX_TYPE), fx);
    module_set_param((uint16_t)(id | EOS_P_IFX_MIX), 255);
    module_set_param((uint16_t)(id | EOS_P_IFX_A), 400);
    module_set_param((uint16_t)(id | EOS_P_IFX_B), 600);
}

/**
 * Start held notes through the same ring the pads use, in bursts of eight
 * because that is how many the engine drains in a control period.
 */
static void start_voices(uint32_t voices) {

    uint32_t started = 0;

    while (started < voices) {

        uint32_t burst = voices - started;
        uint32_t i;

        if (burst > LIVE_BURST) {
            burst = LIVE_BURST;
        }

        for (i = 0; i < burst; i++) {

            uint32_t index = started + i;
            uint8_t part = (uint8_t)(index % EOS_PART_COUNT);
            uint8_t note =
                (uint8_t)(45u + (12u * (index / EOS_PART_COUNT)));

            eos_live_note_on(&g_shared->live, part,
                             (uint8_t)(note > 127u ? 127u : note), 100);
        }

        started += burst;
        render(CONTROL_FRAMES);
    }
}

/*----- End of file --------------------------------------------------*/
