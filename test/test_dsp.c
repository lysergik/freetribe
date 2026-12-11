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
#include "eos_publish.h"

/* The pitch table is private, but this suite links it. The module header
 * declares its own g_shared, which this file shadows, so the prototype is
 * repeated here instead of including it. */
float eos_dsp_pitch_scale(int32_t offset);
#include "eos_pattern.h"
#include "eos_proto.h"
#include "eos_sat.h"
#include "eos_shared.h"

/*----- Macros -------------------------------------------------------*/

#define CAPTURE_FRAMES 96000u ///< Two seconds at 48 kHz.
#define SAMPLE_PCM_OFFSET 0x1000u   ///< Zero means "no sample" to the bank.
#define SAMPLE_MAX_FRAMES 48000u    ///< A second of PCM is plenty here.
#define SAMPLE_ARENA_MAP_BYTES 0x00100000u ///< One MiB of the arena.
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
static float g_previous[CAPTURE_FRAMES];
static uint32_t g_written;

/*----- Static function prototypes -----------------------------------*/

static void check(bool condition, const char *what, int line);
static volatile t_eos_shared *map_shared(void);
static int16_t *map_arena(void);
static bool publish_sample(uint8_t slot, uint32_t frames, uint32_t rate,
                           uint8_t root);
static void setup_sample_part(uint16_t end_param, uint16_t loop_param);
static void setup_sine_part(void);
static float filter_rms(uint8_t type, uint16_t cutoff, uint16_t resonance);
static void setup_slow(void);
static void setup_slow_note(uint8_t note);
static float tone_of(float hz, uint32_t from, uint32_t to);
static float period_of(uint32_t from, uint32_t to, float guess);
static double correlation_at(uint32_t from, uint32_t to, float lag);
static void setup_saw_part(void);
static void setup_noise_part(void);
static uint32_t osc_crossings(uint8_t type, uint16_t shape);
static void setup_fm_part(uint16_t depth);
static void setup_osc3_part(uint16_t mode);
static void setup_karplus_part(void);
static void setup_mask_part(uint8_t mask);
static float mean_of(uint32_t from, uint32_t to);
static float mean_abs_delta_of(uint32_t from, uint32_t to);
static void setup_filter_eg(uint16_t cutoff, uint16_t amount, uint16_t attack);
static bool publish_ramp(uint8_t slot, uint32_t frames, uint32_t rate,
                         uint8_t root);
static void render(uint32_t frames);
static void test_cpu_publish(void);
static void setup_steps(uint16_t gate_mask, uint32_t tempo_milli,
                        const uint8_t *notes, const uint8_t *flags,
                        uint8_t count);
static void setup(uint16_t gate_mask, uint8_t note);
static void start_transport(void);
static void keep(void);
static float peak_of(uint32_t from, uint32_t to);
static float rms_of(uint32_t from, uint32_t to);
static float difference_of(uint32_t from, uint32_t to);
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

    /* The ladder's saturator is a polynomial fitted to tanh, not the library
     * function, and the bound in eos_sat.h is the contract. This pins the
     * curve to it and to the shape a saturator has to have - odd, rising,
     * held at the clamp - so a coefficient cannot drift without failing the
     * suite. Regenerate them with test/fit_ladder_sat.py. */
    {
        double worst = 0.0;
        double previous = (double)eos_ladder_sat(-EOS_SAT_RANGE);
        int i;
        double worst_drop = 0.0;

        for (i = -20000; i <= 20000; i++) {

            double x = (double)i * (double)EOS_SAT_RANGE / 20000.0;
            double got = (double)eos_ladder_sat((float)x);
            double err = fabs(got - tanh(x));

            if (err > worst) {
                worst = err;
            }

            if (got < previous) {

                double drop = previous - got;

                if (drop > worst_drop) {
                    worst_drop = drop;
                }
            }

            previous = got;
        }

        CHECK(worst <= (double)EOS_SAT_BOUND);

        /* Not strictly monotone: the fit wobbles by at most 1.1e-6 near the
         * end of the range, which is a step backwards of a few ulps and 100
         * dB below the curve it is fitting. Anything larger is a bad fit. */
        CHECK(worst_drop <= 1.1e-5);

        /* Odd, and held at the clamp instead of following tanh to one. */
        CHECK(fabs((double)eos_ladder_sat(-1.0f) +
                   (double)eos_ladder_sat(1.0f)) < 1.0e-6);
        CHECK(fabs((double)eos_ladder_sat(1.0e6f) -
                   (double)eos_ladder_sat(EOS_SAT_RANGE)) < 1.0e-6);
        CHECK(fabs((double)eos_ladder_sat(-1.0e6f) +
                   (double)eos_ladder_sat(EOS_SAT_RANGE)) < 1.0e-6);
        CHECK(fabs((double)eos_ladder_sat(EOS_SAT_RANGE) -
                   tanh((double)EOS_SAT_RANGE)) <= (double)EOS_SAT_BOUND);
    }

    /* The transport is off, so nothing may sound even with a pattern. */
    setup(0xffffu, 60);

    /* The DSP pitch table must match the common function, including the
     * clamp at two octaves that a bare exponential would not have. */
    {
        float worst = 0.0f;
        int32_t offset;

        for (offset = -EOS_PARAM_MAX; offset <= EOS_PARAM_MAX; offset++) {

            float want = eos_mod_pitch_scale(offset);
            float err = fabsf(eos_dsp_pitch_scale(offset) - want) / want;

            if (err > worst) {
                worst = err;
            }
        }

        CHECK(worst < 1.0e-6f);
    }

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

    /* An insert effect on the part changes the waveform, not just the level:
     * a hundred percent ring modulation is only the product with its carrier. */
    {
        setup(0xffffu, 60);
        g_written = 0;
        start_transport();
        render(5000);
        keep();

        setup(0xffffu, 60);
        module_set_param((uint16_t)((0u << 8) | EOS_P_IFX_TYPE),
                         EOS_FX_RING_MOD);
        module_set_param((uint16_t)((0u << 8) | EOS_P_IFX_MIX),
                         EOS_PARAM_MAX);
        module_set_param((uint16_t)((0u << 8) | EOS_P_IFX_A), 400);
        g_written = 0;
        start_transport();
        render(5000);

        CHECK(difference_of(500, 5000) > 0.02f);
        CHECK(peak_of(500, 5000) > 0.02f);
        CHECK(bounded(0, g_written));
    }

    /* The master bus is a send/return: the dry part always reaches the
     * output, and a fully wet delay keeps echoing after the voice is gone. */
    {
        setup(0xffffu, 60);
        module_set_param(EOS_DSP_MFX_TYPE_PARAM, EOS_FX_DELAY);
        module_set_param(EOS_DSP_MFX_MIX_PARAM, EOS_PARAM_MAX);
        module_set_param(EOS_DSP_MFX_A_PARAM, 200);
        module_set_param(EOS_DSP_MFX_B_PARAM, 700);
        g_written = 0;
        start_transport();
        render(12000);

        /* The onset is the dry note; 118 ms later the first echo arrives. */
        CHECK(peak_of(0, 3000) > 0.02f);
        CHECK(peak_of(6000, 12000) > 0.02f);
        CHECK(bounded(0, g_written));

        module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
        render(30000);
        CHECK(peak_of(g_written - 5000u, g_written) > 0.005f);
    }

    /* MFX SEND is per part: with the send at zero the master delay never
     * hears the note and leaves no tail; at full it does. */
    {
        setup(0x0001u, 60);
        module_set_param(EOS_DSP_MFX_TYPE_PARAM, EOS_FX_DELAY);
        module_set_param(EOS_DSP_MFX_MIX_PARAM, EOS_PARAM_MAX);
        module_set_param(EOS_DSP_MFX_A_PARAM, 200);
        module_set_param(EOS_DSP_MFX_B_PARAM, 700);
        module_set_param((uint16_t)((0u << 8) | EOS_P_MFX_SEND), 0);
        g_written = 0;
        start_transport();
        render(12000);
        module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
        render(30000);
        CHECK(peak_of(g_written - 5000u, g_written) < 0.001f);

        setup(0x0001u, 60);
        module_set_param(EOS_DSP_MFX_TYPE_PARAM, EOS_FX_DELAY);
        module_set_param(EOS_DSP_MFX_MIX_PARAM, EOS_PARAM_MAX);
        module_set_param(EOS_DSP_MFX_A_PARAM, 200);
        module_set_param(EOS_DSP_MFX_B_PARAM, 700);
        module_set_param((uint16_t)((0u << 8) | EOS_P_MFX_SEND),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(12000);
        module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
        render(30000);
        CHECK(peak_of(g_written - 5000u, g_written) > 0.005f);

        /* The master mix is the return level, so a zero mix removes the
         * effect even when the part sends at full. */
        setup(0x0001u, 60);
        module_set_param(EOS_DSP_MFX_TYPE_PARAM, EOS_FX_DELAY);
        module_set_param(EOS_DSP_MFX_MIX_PARAM, 0);
        module_set_param(EOS_DSP_MFX_A_PARAM, 200);
        module_set_param(EOS_DSP_MFX_B_PARAM, 700);
        module_set_param((uint16_t)((0u << 8) | EOS_P_MFX_SEND),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(12000);
        module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
        render(30000);
        CHECK(peak_of(g_written - 5000u, g_written) < 0.001f);
    }

    /* A slide step glides from the previous note. At 20 BPM a step is three
     * quarters of a second and the glide is half a second, so the second
     * step starts near C4 and arrives at C5. */
    {
        static const uint8_t notes[2] = {60, 72};
        static const uint8_t flags[2] = {
            EOS_DSP_STEP_ACTIVE,
            EOS_DSP_STEP_ACTIVE | EOS_DSP_STEP_SLIDE};
        uint32_t early;
        uint32_t late;

        setup_steps(0xffffu, 20000u, notes, flags, 2);
        module_set_param((uint16_t)((0u << 8) | EOS_P_GLIDE),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(64000);

        early = crossings_of(36200, 38200);
        late = crossings_of(62000, 64000);

        CHECK(early > 5u);
        CHECK(late > (early * 3u) / 2u);
        CHECK(late < (early * 5u) / 2u);
        CHECK(bounded(0, g_written));
    }

    /* And downward: a slide from C5 to C4 has to sweep the other way. */
    {
        static const uint8_t notes[2] = {72, 60};
        static const uint8_t flags[2] = {
            EOS_DSP_STEP_ACTIVE,
            EOS_DSP_STEP_ACTIVE | EOS_DSP_STEP_SLIDE};
        uint32_t early;
        uint32_t late;

        setup_steps(0xffffu, 20000u, notes, flags, 2);
        module_set_param((uint16_t)((0u << 8) | EOS_P_GLIDE),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(64000);

        early = crossings_of(36200, 38200);
        late = crossings_of(62000, 64000);

        CHECK(early > 5u);
        CHECK(early > (late * 3u) / 2u);
        CHECK(early < (late * 5u) / 2u);
        CHECK(bounded(0, g_written));
    }

    /* A high pass keeps the tone that a low pass at the same cutoff removes. */
    {
        float low_pass;
        float high_pass;

        setup(0xffffu, 60);
        module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF), 100);
        module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_TYPE),
                         EOS_FILTER_LP);
        g_written = 0;
        start_transport();
        render(5000);
        low_pass = rms_of(500, 5000);

        setup(0xffffu, 60);
        module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF), 100);
        module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_TYPE),
                         EOS_FILTER_HP);
        g_written = 0;
        start_transport();
        render(5000);
        high_pass = rms_of(500, 5000);

        CHECK(low_pass > 0.0005f);
        CHECK(high_pass > low_pass * 2.0f);
        CHECK(bounded(0, g_written));
    }

    /* The other filter models. Each one returns its own thing from the same
     * state variable core, so a sine is the probe: the band pass has to pass
     * it at its cutoff and lose it below, the notch the other way round, and
     * the ladder, acid and comb all have to sound and stay put at full
     * resonance, where the loop is closest to running away. */
    {
        float low_pass;
        float band_below;
        float band_at;
        float band_high;
        float notch_below;
        float notch_at;

        low_pass = filter_rms(EOS_FILTER_LP, 321, 0);
        band_below = filter_rms(EOS_FILTER_BP, 100, 0);
        band_at = filter_rms(EOS_FILTER_BP, 321, 0);
        notch_below = filter_rms(EOS_FILTER_NOTCH, 100, 0);
        notch_at = filter_rms(EOS_FILTER_NOTCH, 321, 0);

        band_high = filter_rms(EOS_FILTER_BP, EOS_PARAM_MAX, 0);

        CHECK(low_pass > 0.002f);

        /* 321 puts the cutoff on the note. The band pass keeps it and drops
         * it once its centre sits far above; the notch does the opposite. */
        CHECK(band_at > 0.002f);
        CHECK(band_high < band_at * 0.2f);
        CHECK(band_below > 0.002f);
        CHECK(notch_at < notch_below * 0.05f);
    }

    {
        uint8_t model[3] = {EOS_FILTER_LADDER, EOS_FILTER_ACID,
                            EOS_FILTER_COMB};
        uint8_t i;

        for (i = 0; i < 3u; i++) {
            float open = filter_rms(model[i], 700, 0);
            float loud = filter_rms(model[i], 700, EOS_PARAM_MAX);

            CHECK(open > 0.002f);
            CHECK(loud > 0.002f);
            /* Full resonance must not run the filter away. */
            CHECK(bounded(0, g_written));
        }
    }

    /* Each model has to be its own path, not the low pass with a new name. */
    {
        uint8_t model[3] = {EOS_FILTER_LADDER, EOS_FILTER_ACID,
                            EOS_FILTER_COMB};
        uint8_t i;

        for (i = 0; i < 3u; i++) {

            (void)filter_rms(EOS_FILTER_LP, 321, 0);
            keep();

            (void)filter_rms(model[i], 321, 0);
            CHECK(difference_of(500, 5000) > 0.002f);
        }
    }

    /* The cutoff knob has to work over its whole range. The coefficient
     * floor once sat at 0.02, which is about 153 Hz, so every cutoff below
     * a quarter of the range produced the same filter; a sine has to get
     * quieter as the knob closes and louder as it opens. */
    {
        float closed = filter_rms(EOS_FILTER_LP, 0, 0);
        float quarter = filter_rms(EOS_FILTER_LP, 256, 0);
        float half = filter_rms(EOS_FILTER_LP, 512, 0);
        float open = filter_rms(EOS_FILTER_LP, EOS_PARAM_MAX, 0);

        CHECK(closed > 0.0f);
        CHECK(quarter > closed * 3.0f);
        CHECK(closed < quarter);
        CHECK(quarter < half);
        CHECK(half <= open * 1.05f);

        /* Thirty hertz against wide open is a dwarfed fundamental. */
        CHECK(closed < open * 0.1f);
    }

    /* A negative filter envelope amount has to close the filter over the
     * whole of its attack and hold it closed while the gate is open. Ten BPM
     * is a second and a half per step, so a one second attack sweeps inside
     * the first step; the same note with the amount centred stays put. */
    {
        float start;
        float quarter;
        float middle;
        float near;
        float late;

        setup_slow();
        setup_saw_part();
        setup_filter_eg(526, EOS_PARAM_MAX / 2, 0);
        g_written = 0;
        start_transport();
        render(36000);

        start = rms_of(1000, 5000);
        late = rms_of(26000, 34000);

        CHECK(start > 0.002f);
        CHECK(late > start * 0.5f);

        setup_slow();
        setup_saw_part();
        setup_filter_eg(526, 0, 128);
        g_written = 0;
        start_transport();
        render(36000);

        start = rms_of(1000, 5000);
        quarter = rms_of(8000, 11000);
        middle = rms_of(14000, 17000);
        near = rms_of(19000, 22000);
        late = rms_of(26000, 34000);

        CHECK(start > 0.002f);

        /* Even in octaves: the cutoff starts two octaves above the note and
         * crosses it halfway through the attack, so the level falls in steps
         * of similar size across the whole of it rather than only at the
         * end. A sweep that is linear in hertz still has most of its level
         * left four fifths of the way through, which `near` catches. */
        CHECK(quarter < start * 0.95f);
        CHECK(middle < quarter * 0.95f);
        CHECK(near < middle * 0.95f);
        CHECK(late < near * 0.95f);
        CHECK(near < start * 0.2f);
        CHECK(bounded(0, g_written));
    }

    /* The noise source has to be white and free of DC: a closed low pass
     * then goes quiet instead of passing a ramp through at full level. */
    {
        float level;
        float mean;
        float step;

        setup(0xffffu, 60);
        setup_noise_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(20000);

        level = rms_of(1000, 19000);
        mean = mean_of(1000, 19000);
        step = mean_abs_delta_of(1000, 19000);

        CHECK(level > 0.005f);
        CHECK(fabsf(mean) < level * 0.1f);
        CHECK(step > level * 0.5f);
        CHECK(bounded(0, g_written));

        setup(0xffffu, 60);
        setup_noise_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF), 0);
        g_written = 0;
        start_transport();
        render(20000);

        CHECK(rms_of(1000, 19000) < level * 0.2f);
        CHECK(bounded(0, g_written));
    }

    /* The oscillator models the harness had not listened to. */
    {
        uint32_t plain;
        uint32_t bright;

        /* Wavetable: the shape knob walks the fundamental into its third
         * harmonic, which is three times the crossings at the same note. */
        plain = osc_crossings(EOS_OSC_WAVETABLE, 0);
        bright = osc_crossings(EOS_OSC_WAVETABLE, EOS_PARAM_MAX);

        CHECK(plain > 8u);
        CHECK(bright > (plain * 5u) / 2u);
        CHECK(bright < (plain * 7u) / 2u);
        CHECK(bounded(0, g_written));

        /* Phase distortion bends the waveform rather than speeding it up:
         * the note keeps its pitch however far the shape is turned. */
        plain = osc_crossings(EOS_OSC_PHASE_DIST, 0);
        bright = osc_crossings(EOS_OSC_PHASE_DIST, EOS_PARAM_MAX / 2);

        CHECK(plain > 8u);
        CHECK(bright > (plain * 9u) / 10u);
        CHECK(bright < (plain * 11u) / 10u);
        CHECK(bounded(0, g_written));
    }

    /* FM: no depth is the carrier alone, full depth adds sidebands. */
    {
        uint32_t plain;

        setup(0xffffu, 60);
        setup_fm_part(0);
        g_written = 0;
        start_transport();
        render(5000);
        plain = crossings_of(500, 3000);
        keep();

        setup(0xffffu, 60);
        setup_fm_part(EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(5000);

        CHECK(plain > 8u);
        CHECK(peak_of(500, 3000) > 0.003f);
        CHECK(difference_of(500, 3000) > 0.01f);
        CHECK(bounded(0, g_written));
    }

    /* M6: the FM ratio moves the modulator, so the same depth makes a
     * different spectrum at the two ends of the ratio. */
    {
        setup(0xffffu, 60);
        setup_fm_part(EOS_PARAM_MAX);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_FM_RATIO), 0);
        g_written = 0;
        start_transport();
        render(5000);
        keep();

        setup(0xffffu, 60);
        setup_fm_part(EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(5000);

        CHECK(difference_of(500, 3000) > 0.005f);
        CHECK(bounded(0, g_written));
    }

    /* M6: OSC1 PHASE offsets the start of the carrier, so two notes with
     * the same pitch do not have the same first samples. The offset is half
     * a cycle: a full cycle is the same waveform again. */
    {
        setup(0xffffu, 60);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE),
                         EOS_OSC_ANALOG);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), 0);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_PHASE), 0);
        g_written = 0;
        start_transport();
        render(3000);
        keep();

        setup(0xffffu, 60);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE),
                         EOS_OSC_ANALOG);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), 0);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_PHASE),
                         EOS_PARAM_MAX / 2);
        g_written = 0;
        start_transport();
        render(3000);

        CHECK(difference_of(0, 2000) > 0.01f);
        CHECK(bounded(0, g_written));
    }

    /* M6: noise SHAPE is a one pole colour and PITCH holds the source, so
     * both controls change the high frequency content. */
    {
        float dark;
        float white;
        float held;

        setup(0xffffu, 60);
        setup_noise_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), 0);
        g_written = 0;
        start_transport();
        render(12000);
        dark = mean_abs_delta_of(1000, 11000);

        setup(0xffffu, 60);
        setup_noise_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(12000);
        white = mean_abs_delta_of(1000, 11000);

        setup(0xffffu, 60);
        setup_noise_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE),
                         EOS_PARAM_MAX);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_PITCH), 0);
        g_written = 0;
        start_transport();
        render(12000);
        held = mean_abs_delta_of(1000, 11000);

        CHECK(white > dark * 2.0f);
        CHECK(white > held * 1.5f);
        CHECK(bounded(0, g_written));
    }

    /* M6: OSC3 MODE moves the whole layer. */
    {
        uint32_t track;
        uint32_t sub;
        uint32_t fifth;

        setup(0xffffu, 60);
        setup_osc3_part(0);
        g_written = 0;
        start_transport();
        render(5000);
        track = crossings_of(500, 3000);

        setup(0xffffu, 60);
        setup_osc3_part(1);
        g_written = 0;
        start_transport();
        render(5000);
        sub = crossings_of(500, 3000);

        setup(0xffffu, 60);
        setup_osc3_part(2);
        g_written = 0;
        start_transport();
        render(5000);
        fifth = crossings_of(500, 3000);

        CHECK(track > 8u);
        CHECK(sub < (track * 3u) / 4u);
        CHECK(fifth > (track * 5u) / 4u);
        CHECK(bounded(0, g_written));
    }

    /* All eight oscillator dispatch masks: every switch case runs, makes
     * sound, and differs from the all-common mix. The special models are
     * FM on slot 1, noise on slot 2 and Karplus on slot 3. */
    {
        uint8_t mask;

        setup(0xffffu, 60);
        setup_mask_part(0);
        g_written = 0;
        start_transport();
        render(4000);

        CHECK(peak_of(500, 3000) > 0.003f);
        CHECK(bounded(0, g_written));
        keep();

        for (mask = 1; mask < 8u; mask++) {

            setup(0xffffu, 60);
            setup_mask_part(mask);
            g_written = 0;
            start_transport();
            render(4000);

            CHECK(peak_of(500, 3000) > 0.003f);
            CHECK(difference_of(500, 3000) > 0.005f);
            CHECK(bounded(0, g_written));
        }
    }

    /* The plucked string: excited at the note, ringing, and dying away
     * rather than sitting at one level or running away. */
    {
        float early;
        float late;

        setup_slow();
        setup_karplus_part();
        g_written = 0;
        start_transport();
        render(36000);

        early = rms_of(500, 3000);
        late = rms_of(24000, 30000);

        CHECK(early > 0.003f);
        CHECK(late < early * 0.5f);

        /* Damped, not a burst of noise in a comb: once the excitation has
         * gone round, the string settles and crosses zero half as often as
         * an undamped comb would. */
        CHECK(crossings_of(4000, 8000) < 400u);
        CHECK(bounded(0, g_written));
    }

    /* The string is as long as the note's period, so C4 rings at 261 Hz and
     * C5, half the length, at 523: the same line for every note would put
     * both at once place. */
    {
        float at_c4;
        float beside_c4;
        float at_c5;
        float below_c5;

        setup_slow_note(60);
        setup_karplus_part();
        g_written = 0;
        start_transport();
        render(8000);

        at_c4 = tone_of(261.63f, 1000, 8000);
        beside_c4 = tone_of(311.13f, 1000, 8000);

        setup_slow_note(72);
        setup_karplus_part();
        g_written = 0;
        start_transport();
        render(8000);

        at_c5 = tone_of(523.25f, 1000, 8000);
        below_c5 = tone_of(261.63f, 1000, 8000);

        CHECK(at_c4 > 0.00005f);
        CHECK(at_c4 > beside_c4 * 2.0f);
        CHECK(at_c5 > below_c5 * 4.0f);
        CHECK(bounded(0, g_written));
    }

    /* The ends of the range: C6 sits between two samples of the line, and
     * A2 needs more taps than a 256 tap line had, so neither worked while
     * the period was a whole number in a short buffer. */
    {
        float c6;
        float beside_c6;
        float a2;
        float beside_a2;
        float c6_period;
        float a2_period;

        setup_slow_note(84);
        setup_karplus_part();
        g_written = 0;
        start_transport();
        render(12000);

        c6 = tone_of(1046.5f, 1000, 9000);
        beside_c6 = tone_of(1108.73f, 1000, 9000);
        c6_period = period_of(100, 700, 45.87f);

        setup_slow_note(45);
        setup_karplus_part();
        g_written = 0;
        start_transport();
        render(36000);

        a2 = tone_of(110.0f, 2000, 34000);
        beside_a2 = tone_of(116.54f, 2000, 34000);
        a2_period = period_of(2000, 20000, 436.36f);

        CHECK(c6 > 0.00002f);
        CHECK(c6 > beside_c6 * 2.0f);
        CHECK(a2 > 0.00002f);
        CHECK(a2 > beside_a2 * 2.0f);

        CHECK(fabsf(c6_period - 45.87f) < 0.08f);
        CHECK(fabsf(a2_period - 436.36f) < 0.08f);
        CHECK(bounded(0, g_written));
    }

    /* M6: OSC1 pitch and detune set the string's period, and a slide bends
     * it. A string that ignored them would stay at C4's 183.5 samples. */
    {
        float plain;
        float up;
        float detuned;
        float early_period;
        float late_period;
        static const uint8_t slide_notes[2] = {60, 48};
        static const uint8_t slide_flags[2] = {
            EOS_DSP_STEP_ACTIVE,
            EOS_DSP_STEP_ACTIVE | EOS_DSP_STEP_SLIDE};

        setup(0xffffu, 60);
        setup_karplus_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_PITCH),
                         EOS_PARAM_MAX / 2);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_DETUNE),
                         EOS_PARAM_MAX / 2);
        g_written = 0;
        start_transport();
        render(12000);
        plain = period_of(2000, 10000, 183.5f);

        setup(0xffffu, 60);
        setup_karplus_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_PITCH),
                         EOS_PARAM_MAX);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_DETUNE),
                         EOS_PARAM_MAX / 2);
        g_written = 0;
        start_transport();
        render(12000);
        up = period_of(2000, 10000, 45.87f);

        setup(0xffffu, 60);
        setup_karplus_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_PITCH),
                         EOS_PARAM_MAX / 2);
        module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_DETUNE),
                         EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(12000);
        detuned = period_of(2000, 10000, 163.46f);

        CHECK(fabsf(plain - 183.5f) < 1.0f);
        CHECK(up < plain * 0.3f);
        CHECK(up > plain * 0.2f);
        CHECK(detuned < plain * 0.95f);
        CHECK(detuned > plain * 0.85f);

        setup_steps(0xffffu, 20000u, slide_notes, slide_flags, 2);
        setup_karplus_part();
        module_set_param((uint16_t)((0u << 8) | EOS_P_GLIDE), EOS_PARAM_MAX);
        g_written = 0;
        start_transport();
        render(64000);

        /* From C4 at the start of the slide to C3 at the end. A period
         * near 261 Hz would mean the string ignored the glide. */
        early_period = period_of(36200, 38200, 184.2f);
        late_period = period_of(62000, 64000, 366.9f);

        CHECK(early_period > 182.0f);
        CHECK(early_period < 190.0f);
        CHECK(fabsf(late_period - 366.9f) < 1.5f);
        CHECK(bounded(0, g_written));
    }

    /* The sampler: a sine uploaded to the arena plays through the same voice
     * at the rate the note asks for. C4 is the sample's root, so it plays at
     * the rate it was recorded at and an octave up plays it twice as fast. */
    {
        uint32_t native;
        uint32_t octave;
        float seconds = 2500.0f / 48000.0f;

        setup(0xffffu, 60);
        CHECK(publish_sample(0, 24000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        g_written = 0;
        render(SYNC_FRAMES); /* one control period adopts the registry. */
        start_transport();
        render(4000);
        native = crossings_of(500, 3000);

        CHECK(native > 8u);
        CHECK(((float)native / (2.0f * seconds)) > 195.0f);
        CHECK(((float)native / (2.0f * seconds)) < 250.0f);
        CHECK(bounded(0, g_written));

        setup(0xffffu, 72);
        CHECK(publish_sample(0, 24000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(4000);
        octave = crossings_of(500, 3000);

        CHECK(octave > (native * 3u) / 2u);
        CHECK(octave < (native * 5u) / 2u);
        CHECK(bounded(0, g_written));
    }

    /* One shot: the play range ends 4000 frames into a 6000 frame step, so
     * the rest of the step has to be silent rather than start over. */
    {
        setup(0xffffu, 60);
        CHECK(publish_sample(0, 4000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(6000);

        CHECK(peak_of(500, 3800) > 0.01f);
        CHECK(peak_of(4400, 5800) < 0.001f);
        CHECK(bounded(0, g_written));
    }

    /* Looped, the same short sample keeps sounding to the end of the step. */
    {
        setup(0xffffu, 60);
        CHECK(publish_sample(0, 4000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, EOS_PARAM_MAX);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(6000);

        CHECK(peak_of(4400, 5800) > 0.01f);
        CHECK(bounded(0, g_written));
    }

    /* The registry changes under a sounding voice: a new sample arrives in
     * the slot the note is playing, the bank rebuilds, and the play head
     * that was prepared from the old one stops instead of reading frames
     * that now belong to the new sample. */
    {
        setup(0xffffu, 60);
        CHECK(publish_sample(0, 24000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(2000);

        CHECK(peak_of(500, 1900) > 0.01f);

        CHECK(publish_ramp(0, 4000u, 48000u, 60));
        render(SYNC_FRAMES);
        render(2000);

        CHECK(peak_of(2200, 3900) < 0.002f);
        CHECK(bounded(0, g_written));
    }

    /* Start trims the head: the same rising ramp read a quarter in and half
     * way in has to begin at twice the height. */
    {
        float quarter;
        float half;

        setup(0xffffu, 60);
        CHECK(publish_ramp(0, 8000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_START),
                         EOS_PARAM_MAX / 4);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(3000);
        quarter = peak_of(300, 700);

        setup(0xffffu, 60);
        CHECK(publish_ramp(0, 8000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_START),
                         EOS_PARAM_MAX / 2);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(3000);
        half = peak_of(300, 700);

        CHECK(quarter > 0.001f);
        CHECK(half > quarter * 1.7f);
        CHECK(half < quarter * 2.3f);
    }

    /* End trims the tail: half the play range is all that sounds. */
    {
        setup(0xffffu, 60);
        CHECK(publish_ramp(0, 8000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX / 2, 0);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(6000);

        CHECK(peak_of(200, 1500) > 0.002f);
        CHECK(peak_of(4400, 5800) < 0.001f);
        CHECK(bounded(0, g_written));
    }

    /* Start at the end of the sample leaves no frames to play. The range is
     * refused, so the voice is silent rather than reading past the sample. */
    {
        setup(0xffffu, 60);
        CHECK(publish_sample(0, 4000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_START),
                         EOS_PARAM_MAX);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(3000);

        CHECK(peak_of(0, 2800) < 0.001f);
        CHECK(bounded(0, g_written));
    }

    /* LOOP is decided when the note starts, like START, END and TUNE: turning
     * it on under a sounding one shot does not resurrect the voice. */
    {
        setup(0xffffu, 60);
        CHECK(publish_sample(0, 2000u, 48000u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(600);

        CHECK(peak_of(100, 500) > 0.005f);

        module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_LOOP),
                         EOS_PARAM_MAX);
        render(4000);

        CHECK(peak_of(3200, 4600) < 0.002f);
        CHECK(bounded(0, g_written));
    }

    /* A sample recorded at 44.1 kHz plays at the pitch it was recorded at:
     * the rate ratio is compensated, so it is not 8.8 percent sharp. */
    {
        uint32_t crossings;
        float hz;

        setup(0xffffu, 60);
        CHECK(publish_sample(0, 24000u, 44100u, 60));
        setup_sample_part(EOS_PARAM_MAX, 0);
        g_written = 0;
        render(SYNC_FRAMES);
        start_transport();
        render(13000);

        crossings = crossings_of(500, 12000);
        hz = (float)crossings / (2.0f * (11500.0f / 48000.0f));

        CHECK(crossings > 50u);
        CHECK(hz > 214.0f);
        CHECK(hz < 226.0f);
        CHECK(bounded(0, g_written));
    }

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
        g_shared->mods.seq = g_shared->mods.seq + 1u;
        g_shared->control.modwheel = 127;
        g_shared->control.control_seq = g_shared->control.control_seq + 1u;
        g_written = 0;
        start_transport();
        render(5000);
        modulated = crossings_of(500, 5000);

        CHECK(plain > 10u);
        CHECK(modulated > plain * 2u);
        CHECK(bounded(0, g_written));
    }

    /* The CPU publisher and the DSP consumer meet in the shared block. */
    test_cpu_publish();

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

/**
 * @brief   Map the sample arena where the DSP expects to find it.
 *
 * The CPU writes PCM there and publishes the registry entry that points at
 * it; on the target the DSP reads the same address.
 */
static int16_t *map_arena(void) {

    static int16_t *mapped;
    void *where = (void *)(uintptr_t)EOS_SAMPLE_ARENA_DSP_BASE;

    if (mapped != 0) {
        return mapped;
    }

    mapped = mmap(where, SAMPLE_ARENA_MAP_BYTES, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (mapped == MAP_FAILED) {
        mapped = 0;
        return 0;
    }

    memset(mapped, 0, SAMPLE_ARENA_MAP_BYTES);

    return mapped;
}

/** A rising ramp, so a trimmed start is visible as a lower level. */
static bool publish_ramp(uint8_t slot, uint32_t frames, uint32_t rate,
                         uint8_t root) {

    bool ok = publish_sample(slot, frames, rate, root);
    int16_t *arena = map_arena();
    uint32_t i;

    if ((!ok) || (arena == 0)) {
        return false;
    }

    for (i = 0; i < frames; i++) {
        arena[SAMPLE_PCM_OFFSET / 2u + i] =
            (int16_t)(((double)i / (double)frames) * 30000.0);
    }

    return true;
}

/**
 * @brief   Put a sine into the arena and publish it, as the CPU does.
 *
 * The entry is written before the sequence number, because the engine
 * rebuilds its bank on the sequence changing; zero is not a valid offset,
 * so the PCM sits a page into the arena.
 */
static bool publish_sample(uint8_t slot, uint32_t frames, uint32_t rate,
                           uint8_t root) {

    static uint32_t pressed;
    static int16_t pcm[SAMPLE_MAX_FRAMES];
    t_eos_sample_entry entry;
    int16_t *arena;
    uint32_t i;

    if ((frames == 0) || (frames > SAMPLE_MAX_FRAMES) ||
        (slot >= EOS_SAMPLE_REGISTRY_SLOTS)) {
        return false;
    }

    arena = map_arena();

    if (arena == 0) {
        return false;
    }

    for (i = 0; i < frames; i++) {
        pcm[i] = (int16_t)(sin(((double)i * 2.0 * 3.14159265358979 * 220.0) /
                               (double)rate) *
                           19660.0);
    }

    memcpy((uint8_t *)arena + SAMPLE_PCM_OFFSET, pcm, frames * 2u);

    memset(&entry, 0, sizeof(entry));
    entry.offset = SAMPLE_PCM_OFFSET;
    entry.frames = frames;
    entry.rate = rate;
    entry.loop_start = 0;
    entry.loop_end = frames;
    entry.channels = 1;
    entry.root = root;
    entry.used = 1;

    memcpy((void *)&g_shared->samples.entry[slot], &entry, sizeof(entry));
    g_shared->samples.seq = ++pressed;

    return true;
}

/**
 * Sixteen steps at twenty BPM, the slowest the sequencer goes: a step of
 * three quarters of a second, which is where a slow envelope has to fit.
 */
static void setup_slow_note(uint8_t note) {

    uint8_t notes[16];
    uint8_t flags[16];
    uint8_t i;

    for (i = 0; i < 16; i++) {
        notes[i] = note;
        flags[i] = EOS_DSP_STEP_ACTIVE;
    }

    setup_steps(0xffffu, 20000u, notes, flags, 16);
}

static void setup_slow(void) {

    setup_slow_note(60);
}

/**
 * @brief   How much of the capture sits at one frequency.
 *
 * A single bin of a discrete Fourier transform, in magnitude per sample.
 * Crossing counts say nothing useful about a plucked string, whose output is
 * a burst of noise in a comb, but this says whether the comb is tuned to the
 * note or to something else.
 */
static float tone_of(float hz, uint32_t from, uint32_t to) {

    double real = 0.0;
    double imaginary = 0.0;
    uint32_t i;

    if (to <= from) {
        return 0.0f;
    }

    for (i = from; i < to; i++) {
        double phase = 2.0 * 3.14159265358979 * (double)hz *
                       (double)(i - from) / 48000.0;

        real += (double)g_left[i] * cos(phase);
        imaginary -= (double)g_left[i] * sin(phase);
    }

    return (float)(sqrt((real * real) + (imaginary * imaginary)) /
                   (double)(to - from));
}

/**
 * A saw, not a sine: its harmonics are what a falling cutoff takes away, so
 * the level follows the sweep instead of only dropping as the cutoff passes
 * one frequency.
 */
static void setup_saw_part(void) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_ANALOG);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/** The noise source on oscillator one. */
static void setup_noise_part(void) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_NOISE);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/** Filter open, envelope slow enough to hear it move. */
static void setup_filter_eg(uint16_t cutoff, uint16_t amount, uint16_t attack) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_EG_AMOUNT), amount);
    module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_ATTACK), attack);
    module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_DECAY),
                     EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_SUSTAIN),
                     EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_RELEASE),
                     EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF), cutoff);
}


/** A pure sine from the note, so the filter has one thing to work on. */
static void setup_sine_part(void) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_FM);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_FM_DEPTH), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/** Render C4 through one filter model and report how much comes out. */
static float filter_rms(uint8_t type, uint16_t cutoff, uint16_t resonance) {

    setup(0xffffu, 60);
    setup_sine_part();
    module_set_param((uint16_t)((0u << 8) | EOS_P_FILTER_TYPE), type);
    module_set_param((uint16_t)((0u << 8) | EOS_P_CUTOFF), cutoff);
    module_set_param((uint16_t)((0u << 8) | EOS_P_RESONANCE), resonance);
    g_written = 0;
    start_transport();
    render(5000);

    return rms_of(500, 5000);
}

/** The part 1 settings the sampler needs, which setup() leaves analog. */
static void setup_sample_part(uint16_t end_param, uint16_t loop_param) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_SAMPLE);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_SLOT), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_START), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_END), end_param);
    module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_TUNE),
                     EOS_PARAM_MAX / 2);
    module_set_param((uint16_t)((0u << 8) | EOS_P_SAMPLE_LOOP), loop_param);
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
 * @brief   Drive the real CPU publisher into the real DSP consumer.
 *
 * The other checks write the shared pattern directly. This one uses
 * eos_publish_* so the double buffer, control sequence and parameter blocks
 * are exercised by the same code the firmware runs.
 */
static void test_cpu_publish(void) {

    static t_eos_pattern editor;
    static t_eos_publish publish;
    uint8_t gain[EOS_PART_COUNT];
    uint8_t step;

    memset(&editor, 0, sizeof(editor));
    editor.bpm = 120;

    editor.pattern[0].length = 4;
    for (step = 0; step < 4; step++) {
        editor.pattern[0].steps[step].note = 60;
        editor.pattern[0].steps[step].vel = 100;
        editor.pattern[0].steps[step].gate = 255;
        editor.pattern[0].steps[step].flags = EOS_STEP_ACTIVE;
        editor.pattern[0].steps[step].prob = 127;
        editor.pattern[0].steps[step].ratchet = 1;
    }

    editor.part[0].p[EOS_P_OSC1_TYPE] = EOS_OSC_ANALOG;
    editor.part[0].p[EOS_P_OSC1_SHAPE] = EOS_PARAM_MAX;
    editor.part[0].p[EOS_P_OSC1_LEVEL] = EOS_PARAM_MAX;
    editor.part[0].p[EOS_P_OSC2_LEVEL] = 0;
    editor.part[0].p[EOS_P_OSC3_LEVEL] = 0;
    editor.part[0].p[EOS_P_CUTOFF] = EOS_PARAM_MAX;
    editor.part[0].p[EOS_P_RESONANCE] = 0;
    editor.part[0].p[EOS_P_AMP_ATTACK] = 0;
    editor.part[0].p[EOS_P_AMP_LEVEL] = EOS_PARAM_MAX;

    for (step = 0; step < EOS_PART_COUNT; step++) {
        gain[step] = EOS_GAIN_UNITY;
    }

    memset((void *)g_shared, 0, sizeof(t_eos_shared));
    eos_publish_init(&publish, g_shared);
    CHECK(eos_publish_pattern(&publish, &editor, 0x0001u) == 1u);
    eos_publish_params(&publish, &editor);
    eos_publish_gain(&publish, gain);
    eos_publish_control(&publish, 0x0001u, false, 120, 0, 0);
    eos_publish_playing(&publish, true);

    module_init();
    module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);

    g_written = 0;
    render(13000);

    CHECK(g_shared->playhead.playing != 0);
    CHECK(g_shared->playhead.step >= 1u);
    CHECK(peak_of(0, g_written) > 0.02f);
    CHECK(bounded(0, g_written));

    eos_publish_playing(&publish, false);
    render(SYNC_FRAMES);
    CHECK(g_shared->playhead.playing == 0);
}

/**
 * @brief   Publish a pattern the way the CPU does and adopt it.
 *
 * Only part 1 plays; every other part is a one step rest, so anything that
 * sounds came from the part under test. The sequence number is written
 * last, as the double buffer rule requires.
 */
static void setup_steps(uint16_t gate_mask, uint32_t tempo_milli,
                        const uint8_t *notes, const uint8_t *flags,
                        uint8_t count) {

    static t_eos_dsp_pattern pattern;
    static uint32_t control_seq;
    static uint32_t gain_seq;
    static uint32_t mod_seq;
    uint8_t part;
    uint8_t step;

    module_set_param(EOS_DSP_TRANSPORT_PARAM, 0);
    memset((void *)g_shared, 0, sizeof(t_eos_shared));

    g_shared->magic = EOS_ACK_MAGIC;
    g_shared->version = EOS_SHARED_VERSION;
    memset(&pattern, 0, sizeof(pattern));

    pattern.tempo_milli = tempo_milli;
    pattern.gate_mask = gate_mask;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        pattern.parts[part].length = 1;
        pattern.parts[part].steps[0].note = EOS_DSP_NO_NOTE;
    }

    pattern.parts[0].length = count;

    for (step = 0; step < count; step++) {

        t_eos_dsp_step *s = &pattern.parts[0].steps[step];

        s->note = notes[step];
        s->vel = 100;
        s->gate = 255;
        s->flags = flags[step];
        s->prob = 127;
        s->ratchet = 1;
    }

    memcpy((void *)&g_shared->ipc.pattern[0], &pattern, sizeof(pattern));
    g_shared->ipc.pattern[0].seq = 1;

    g_shared->control.tempo_milli = tempo_milli;
    g_shared->control.gate_mask = gate_mask;
    g_shared->control.control_seq = ++control_seq;

    /* The CPU publishes the scene levels with the pattern; without them the
     * engine is right to treat every part as turned down. */
    for (part = 0; part < EOS_PART_COUNT; part++) {
        g_shared->gain.gain[part] = EOS_GAIN_UNITY;
    }

    g_shared->gain.seq = ++gain_seq;
    g_shared->mods.seq = ++mod_seq;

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

/** The common case: one note repeated on all sixteen steps at 120 BPM. */
static void setup(uint16_t gate_mask, uint8_t note) {

    uint8_t notes[16];
    uint8_t flags[16];
    uint8_t i;

    for (i = 0; i < 16; i++) {
        notes[i] = note;
        flags[i] = EOS_DSP_STEP_ACTIVE;
    }

    setup_steps(gate_mask, 120000u, notes, flags, 16);
}

/** Keep the last capture, so the next run can be compared against it. */
static void keep(void) {

    memcpy(g_previous, g_left, sizeof(g_left));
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

/** Mean absolute difference between this capture and the kept one. */
static float difference_of(uint32_t from, uint32_t to) {

    float sum = 0.0f;
    uint32_t i;

    if (to <= from) {
        return 0.0f;
    }

    for (i = from; i < to; i++) {
        sum += fabsf(g_left[i] - g_previous[i]);
    }

    return sum / (float)(to - from);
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

/** Render one oscillator model at C4 and count what it produces. */
static uint32_t osc_crossings(uint8_t type, uint16_t shape) {

    setup(0xffffu, 60);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), type);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), shape);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
    g_written = 0;
    start_transport();
    render(5000);

    return crossings_of(500, 3000);
}

/** Oscillator one as two operator FM, with the ratio set high. */
static void setup_fm_part(uint16_t depth) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_FM);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_FM_DEPTH), depth);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_FM_RATIO),
                     EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/** Oscillator three alone, in one of its three pitch modes. */
static void setup_osc3_part(uint16_t mode) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_TYPE), EOS_OSC_ANALOG);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_PITCH),
                     EOS_PARAM_MAX / 2);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_DETUNE),
                     EOS_PARAM_MAX / 2);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_MODE), mode);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/**
 * @brief   All eight dispatch masks: each slot is common or special.
 *
 * A common slot is analog; special slot 1 is FM, slot 2 is noise and slot
 * 3 is Karplus, so the eight masks also mix the three special models.
 */
static void setup_mask_part(uint8_t mask) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE),
                     ((mask & 0x01u) != 0u) ? EOS_OSC_FM : EOS_OSC_ANALOG);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_SHAPE), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_FM_DEPTH), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_TYPE),
                     ((mask & 0x02u) != 0u) ? EOS_OSC_NOISE : EOS_OSC_ANALOG);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_SHAPE),
                     EOS_PARAM_MAX / 2);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_TYPE),
                     ((mask & 0x04u) != 0u) ? EOS_OSC_KARPLUS : EOS_OSC_ANALOG);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/** A plucked string on oscillator one. */
static void setup_karplus_part(void) {

    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_TYPE), EOS_OSC_KARPLUS);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC1_LEVEL), EOS_PARAM_MAX);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC2_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_OSC3_LEVEL), 0);
    module_set_param((uint16_t)((0u << 8) | EOS_P_AMP_ATTACK), 0);
}

/**
 * @brief   The loop period of the pluck, to a fraction of a sample.
 *
 * The autocorrelation of a comb output peaks at its period; stepping the
 * lag in hundredths and interpolating the signal between samples puts the
 * peak between samples too, which is the only way to tell a period of 45.87
 * from a whole sample delay of 46 and hear what the interpolation is worth.
 */
/** One value of the normalised autocorrelation, for diagnosis. */
static double correlation_at(uint32_t from, uint32_t to, float lag) {

    uint32_t whole = (uint32_t)lag;
    float frac = lag - (float)whole;
    double product = 0.0;
    double here = 0.0;
    double there = 0.0;
    uint32_t i;

    for (i = from; i < to; i++) {

        uint32_t j = i + whole;
        float value;

        if ((j + 1u) >= g_written) {
            break;
        }

        value = g_left[j] + ((g_left[j + 1u] - g_left[j]) * frac);
        product += (double)g_left[i] * (double)value;
        here += (double)g_left[i] * (double)g_left[i];
        there += (double)value * (double)value;
    }

    return product / sqrt((here * there) + 1.0e-30);
}

static float period_of(uint32_t from, uint32_t to, float guess) {

    double best = -1.0e30;
    float best_lag = guess;
    float lag;

    for (lag = guess - 1.0f; lag <= (guess + 1.0f); lag += 0.02f) {

        double score = correlation_at(from, to, lag);

        if (score > best) {
            best = score;
            best_lag = lag;
        }
    }

    return best_lag;
}

/** Mean level: zero for a signal with no DC offset. */
static float mean_of(uint32_t from, uint32_t to) {

    float sum = 0.0f;
    uint32_t i;

    if (to <= from) {
        return 0.0f;
    }

    for (i = from; i < to; i++) {
        sum += g_left[i];
    }

    return sum / (float)(to - from);
}

/**
 * @brief   Mean step between neighbouring samples.
 *
 * White noise steps about as far from one sample to the next as it is loud,
 * so this is most of the RMS; a slow ramp barely steps at all, which is how
 * a generator that only moves every few hundred frames gives itself away.
 */
static float mean_abs_delta_of(uint32_t from, uint32_t to) {

    float sum = 0.0f;
    uint32_t i;

    if (to <= (from + 1u)) {
        return 0.0f;
    }

    for (i = from + 1u; i < to; i++) {
        sum += fabsf(g_left[i] - g_left[i - 1u]);
    }

    return sum / (float)(to - from - 1u);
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
