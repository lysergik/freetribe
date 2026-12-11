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
 * @file    test_engine.c
 *
 * @brief   Voice, effect and modulation checks: FX, mod matrix, filter
 *          envelope, glide and scenes.
 *
 * Moved out of test_eos.c unchanged when the suite was split by concern.
 */

#include "test_host.h"


/*----- Voice, effect and modulation logic ----------------------------*/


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

    /* Master controls: A rate, B depth, C feedback or shape. */
    {
        float sine;
        float square;
        float sum0;
        float sum1;
        float early0;
        float early1;
        float comp0;
        float comp1;
        float comp2;
        float slow;
        float fast;
        uint32_t first0;
        uint32_t first1;

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_TREMOLO, 1.0f, 0.0f, 0.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        check((l == 1.0f) && (r == 1.0f), "tremolo depth zero is dry",
              __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_TREMOLO, 1.0f, 0.0f, 1.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sine = l;
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_TREMOLO, 1.0f, 0.0f, 1.0f, 1.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        square = l;
        check(square < sine, "tremolo shape reaches square", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 0.0f, 0.0f, 0.0f);
        slow = master.lfo_inc;
        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 1.0f, 0.0f, 0.0f);
        fast = master.lfo_inc;
        check(fast > slow, "chorus rate follows A", __LINE__);
        eos_fx_master_set(&master, EOS_FX_FLANGER, 1.0f, 0.0f, 0.0f, 0.0f);
        slow = master.lfo_inc;
        eos_fx_master_set(&master, EOS_FX_FLANGER, 1.0f, 1.0f, 0.0f, 0.0f);
        fast = master.lfo_inc;
        check(fast > slow, "flanger rate follows A", __LINE__);
        eos_fx_master_set(&master, EOS_FX_PHASER, 1.0f, 0.0f, 0.0f, 0.0f);
        slow = master.lfo_inc;
        eos_fx_master_set(&master, EOS_FX_PHASER, 1.0f, 1.0f, 0.0f, 0.0f);
        fast = master.lfo_inc;
        check(fast > slow, "phaser rate follows A", __LINE__);
        eos_fx_master_set(&master, EOS_FX_TREMOLO, 1.0f, 0.0f, 0.0f, 0.0f);
        slow = master.lfo_inc;
        eos_fx_master_set(&master, EOS_FX_TREMOLO, 1.0f, 1.0f, 0.0f, 0.0f);
        fast = master.lfo_inc;
        check(fast > slow, "tremolo rate follows A", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 0.0f, 1.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sum0 = 0.0f;
        for (i = 0; i < 4000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            sum0 += fabsf(l);
        }
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 0.0f, 1.0f, 1.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sum1 = 0.0f;
        for (i = 0; i < 4000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            sum1 += fabsf(l);
        }
        check(sum1 > sum0, "chorus feedback repeats", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_FLANGER, 1.0f, 0.0f, 1.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sum0 = 0.0f;
        for (i = 0; i < 4000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            sum0 += fabsf(l);
        }
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_FLANGER, 1.0f, 0.0f, 1.0f, 1.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sum1 = 0.0f;
        for (i = 0; i < 4000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            sum1 += fabsf(l);
        }
        check(sum1 > sum0, "flanger feedback repeats", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_PHASER, 1.0f, 0.0f, 1.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sum0 = 0.0f;
        for (i = 0; i < 4000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            sum0 += fabsf(l);
        }
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_PHASER, 1.0f, 0.0f, 1.0f, 1.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        sum1 = 0.0f;
        for (i = 0; i < 4000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            sum1 += fabsf(l);
        }
        check(sum1 > sum0, "phaser feedback repeats", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_TAPE_ECHO, 1.0f, 0.0f, 0.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        first0 = 0u;
        for (i = 0; i < 3000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if ((first0 == 0u) && (fabsf(l) > 0.01f)) {
                first0 = i;
            }
        }
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_TAPE_ECHO, 1.0f, 0.0f, 0.0f, 1.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        first1 = 0u;
        for (i = 0; i < 3000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if ((first1 == 0u) && (fabsf(l) > 0.01f)) {
                first1 = i;
            }
        }
        check(first0 != first1, "tape wow moves the tap", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_PINGPONG, 1.0f, 0.0f, 0.5f, 0.0f);
        l = 1.0f;
        r = 0.0f;
        eos_fx_master_process(&master, &l, &r);
        peak = 0.0f;
        for (i = 0; i < 8000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if (fabsf(r) > peak) {
                peak = fabsf(r);
            }
        }
        check(peak < 1.0e-6f, "pingpong width zero stays dry", __LINE__);
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_PINGPONG, 1.0f, 0.0f, 0.5f, 1.0f);
        l = 1.0f;
        r = 0.0f;
        eos_fx_master_process(&master, &l, &r);
        peak = 0.0f;
        for (i = 0; i < 8000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if (fabsf(r) > peak) {
                peak = fabsf(r);
            }
        }
        check(peak > 0.05f, "pingpong width crosses", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_HALL, 1.0f, 0.0f, 0.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        peak = 0.0f;
        for (i = 0; i < 2000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if (fabsf(l) > peak) {
                peak = fabsf(l);
            }
        }
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_HALL, 1.0f, 0.0f, 1.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        early0 = 0.0f;
        for (i = 0; i < 2000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if (fabsf(l) > early0) {
                early0 = fabsf(l);
            }
        }
        check(early0 < peak, "reverb damp darkens", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_HALL, 1.0f, 0.0f, 0.0f, 0.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        early0 = 0.0f;
        for (i = 0; i < 1500u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if (fabsf(l) > early0) {
                early0 = fabsf(l);
            }
        }
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_HALL, 1.0f, 0.0f, 0.0f, 1.0f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        early1 = 0.0f;
        for (i = 0; i < 1500u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if (fabsf(l) > early1) {
                early1 = fabsf(l);
            }
        }
        check(early1 < 1.0e-6f, "reverb predelay holds", __LINE__);
        check(early0 > early1, "reverb predelay arrives later", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 0.0f, 0.5f);
        for (i = 0; i < 500u; i++) {
            l = 1.0f;
            r = 1.0f;
            eos_fx_master_process(&master, &l, &r);
        }
        comp0 = l;
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 1.0f, 0.5f);
        for (i = 0; i < 500u; i++) {
            l = 1.0f;
            r = 1.0f;
            eos_fx_master_process(&master, &l, &r);
        }
        comp1 = l;
        eos_fx_master_init(&master, 48000);
        eos_fx_master_set(&master, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 1.0f, 1.0f);
        for (i = 0; i < 500u; i++) {
            l = 1.0f;
            r = 1.0f;
            eos_fx_master_process(&master, &l, &r);
        }
        comp2 = l;
        check(comp1 < comp0, "compressor ratio compresses", __LINE__);
        check(comp2 > comp1, "compressor makeup lifts", __LINE__);
    }

    /* Tempo sync maps A to note divisions for the LFOs and delays. */
    {
        float expected;
        uint32_t first;

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set_tempo(&master, 120000, 1);
        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 0.0f, 0.5f, 0.0f);
        expected = 6.28318530718f * 0.5f / 48000.0f;
        check(fabsf(master.lfo_inc - expected) < 1.0e-8f,
              "sync whole note rate", __LINE__);

        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 1.0f, 0.5f, 0.0f);
        expected = 6.28318530718f * 48.0f / 48000.0f;
        check(fabsf(master.lfo_inc - expected) < 1.0e-8f,
              "sync fastest division", __LINE__);

        eos_fx_master_set_tempo(&master, 120000, 0);
        eos_fx_master_set(&master, EOS_FX_CHORUS, 1.0f, 0.0f, 0.5f, 0.0f);
        expected = 6.28318530718f * 0.1f / 48000.0f;
        check(fabsf(master.lfo_inc - expected) < 1.0e-8f,
              "sync off restores free rate", __LINE__);

        eos_fx_master_init(&master, 48000);
        eos_fx_master_set_tempo(&master, 120000, 1);
        eos_fx_master_set(&master, EOS_FX_DELAY, 1.0f, 0.5f, 0.5f, 0.5f);
        l = 1.0f;
        r = 1.0f;
        eos_fx_master_process(&master, &l, &r);
        first = 0u;
        for (i = 0; i < 14000u; i++) {
            l = 0.0f;
            r = 0.0f;
            eos_fx_master_process(&master, &l, &r);
            if ((first == 0u) && (fabsf(l) > 0.01f)) {
                first = i + 1u;
            }
        }
        check((first > 11900u) && (first < 12100u),
              "sync delay follows the beat", __LINE__);
    }

    /* Inserts stay bounded and actually change the signal. */
    eos_fx_insert_init(&insert, 48000);
    eos_fx_insert_set(&insert, EOS_FX_OVERDRIVE, 1.0f, 1.0f, 0.5f, 0.5f);
    l = eos_fx_insert_process(&insert, 10.0f);
    check(fabsf(l) <= 1.0f, "overdrive bounded", __LINE__);
    check(l > 0.0f, "overdrive keeps polarity", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_BITCRUSH, 1.0f, 1.0f, 0.0f, 0.5f);
    l = eos_fx_insert_process(&insert, 0.137f);
    check(fabsf(l - 0.137f) > 1.0e-4f, "bitcrush quantises", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_FOLD, 1.0f, 1.0f, 0.5f, 0.5f);
    l = eos_fx_insert_process(&insert, 3.7f);
    check((l <= 1.0f) && (l >= -1.0f), "fold bounded", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_RING_MOD, 1.0f, 0.6f, 0.0f, 0.5f);
    l = eos_fx_insert_process(&insert, 0.5f);
    check(fabsf(l - 0.5f) < 1.0e-6f, "ring depth zero is dry", __LINE__);
    eos_fx_insert_set(&insert, EOS_FX_RING_MOD, 1.0f, 0.6f, 1.0f, 0.5f);
    l = eos_fx_insert_process(&insert, 0.5f);
    check(fabsf(l) <= 0.5f, "ring mod bounded", __LINE__);

    /* Every insert B and C control has to reach the audio. */
    {
        float dark;
        float bright;
        float held;
        float open;
        float flat;
        float tilted;
        float dec0;
        float dec1;
        float clean;
        float crushed;
        float quiet;
        float loud;

        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_OVERDRIVE, 1.0f, 1.0f, 0.0f, 0.5f);
        dark = eos_fx_insert_process(&insert, 0.5f);
        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_OVERDRIVE, 1.0f, 1.0f, 1.0f, 0.5f);
        bright = eos_fx_insert_process(&insert, 0.5f);
        check(bright > dark, "overdrive tone opens", __LINE__);

        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_BITCRUSH, 1.0f, 1.0f, 0.0f, 0.5f);
        eos_fx_insert_process(&insert, 1.0f);
        open = eos_fx_insert_process(&insert, 0.0f);
        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_BITCRUSH, 1.0f, 1.0f, 1.0f, 0.5f);
        eos_fx_insert_process(&insert, 1.0f);
        held = eos_fx_insert_process(&insert, 0.0f);
        check(fabsf(open) < 1.0e-6f, "bitcrush rate follows", __LINE__);
        check(fabsf(held - 1.0f) < 1.0e-6f, "bitcrush rate holds", __LINE__);

        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_FOLD, 1.0f, 0.0f, 0.0f, 0.5f);
        flat = eos_fx_insert_process(&insert, 0.8f);
        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_FOLD, 1.0f, 0.0f, 1.0f, 0.5f);
        tilted = eos_fx_insert_process(&insert, 0.8f);
        check(fabsf(tilted - flat) > 0.01f, "fold symmetry tilts",
              __LINE__);

        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_DECIMATOR, 1.0f, 1.0f, 0.0f, 0.5f);
        dec0 = 0.0f;
        for (i = 0; i < 128u; i++) {
            dec0 += eos_fx_insert_process(&insert, (float)(i & 7u) / 7.0f);
        }
        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_DECIMATOR, 1.0f, 1.0f, 1.0f, 0.5f);
        dec1 = 0.0f;
        for (i = 0; i < 128u; i++) {
            dec1 += eos_fx_insert_process(&insert, (float)(i & 7u) / 7.0f);
        }
        check(fabsf(dec1 - dec0) > 0.01f, "decimator jitter moves",
              __LINE__);

        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 0.0f, 0.5f);
        for (i = 0; i < 100u; i++) {
            clean = eos_fx_insert_process(&insert, 1.0f);
        }
        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 1.0f, 0.5f);
        for (i = 0; i < 100u; i++) {
            crushed = eos_fx_insert_process(&insert, 1.0f);
        }
        check(crushed < clean, "compressor ratio compresses", __LINE__);

        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 1.0f, 0.0f);
        for (i = 0; i < 100u; i++) {
            quiet = eos_fx_insert_process(&insert, 1.0f);
        }
        eos_fx_insert_init(&insert, 48000);
        eos_fx_insert_set(&insert, EOS_FX_COMPRESSOR, 1.0f, 0.0f, 1.0f, 1.0f);
        for (i = 0; i < 100u; i++) {
            loud = eos_fx_insert_process(&insert, 1.0f);
        }
        check(loud > quiet, "compressor makeup lifts", __LINE__);
    }

    /* Time based effects stay off the per voice path. */
    eos_fx_insert_set(&insert, EOS_FX_DELAY, 1.0f, 0.3f, 0.5f, 0.5f);
    l = eos_fx_insert_process(&insert, 0.25f);
    check(l == 0.25f, "insert passes time based fx", __LINE__);

    /* The insert catalog is bypass plus the six shaping models. */
    check(eos_fx_insert_count() == EOS_FX_INSERT_COUNT,
          "seven insert choices", __LINE__);

    for (i = 0; i < EOS_FX_INSERT_COUNT; i++) {

        uint8_t type = eos_fx_insert_type((uint8_t)i);

        check(eos_fx_is_insert(type), "every insert choice is an insert",
              __LINE__);
        check(!eos_fx_is_time_based(type),
              "no insert choice is time based", __LINE__);
        check(eos_fx_insert_slot(type) == (uint8_t)i,
              "the insert slot reads back", __LINE__);
    }

    check(eos_fx_is_time_based(EOS_FX_TREMOLO),
          "tremolo is time based", __LINE__);
    check(!eos_fx_is_insert(EOS_FX_DELAY), "delay is not an insert",
          __LINE__);
    check(eos_fx_insert_slot(EOS_FX_DELAY) == EOS_FX_INSERT_INVALID,
          "a time based model has no insert slot", __LINE__);
    check(eos_fx_insert_type(EOS_FX_INSERT_COUNT) == EOS_FX_NONE,
          "an insert slot past the list is bypass", __LINE__);

    eos_fx_insert_set(&insert, EOS_FX_DELAY, 1.0f, 0.3f, 0.5f, 0.5f);
    check(insert.type == EOS_FX_NONE, "the insert setter refuses delay",
          __LINE__);
    eos_fx_insert_set(&insert, EOS_FX_COMPRESSOR, 1.0f, 0.3f, 0.5f, 0.5f);
    check(insert.type == EOS_FX_COMPRESSOR,
          "the insert setter accepts the compressor", __LINE__);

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

    /* The target scene's trim scales the part gain. */
    scenes[0].trim[3] = 128;
    CHECK(eos_scene_gain(&ctx, 3) == 128);
    scenes[0].trim[3] = 255;
}


void run_engine(void) {

    test_fx();
    test_modulation();
    test_mod_sources();
    test_mod_scaling();
    test_filter_env();
    test_glide();
    test_scene_fade();
    test_scenes();
}


/*----- End of file --------------------------------------------------*/
