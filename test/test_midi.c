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
 * @file    test_midi.c
 *
 * @brief   Transport-independent CC and NRPN input.
 *
 * The router is fed raw bytes, as a TRS or USB transport would deliver them.
 * The checks read the live part back through eos_patch_get(), so a test
 * passes only when the registry lookup and the scaling reach the part.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

#include "eos_midi.h"
#include "eos_param.h"

/*----- Static variable definitions ----------------------------------*/

static uint8_t g_change_count;
static uint16_t g_change_param;
static uint16_t g_change_value;
static uint8_t g_program_count;
static uint8_t g_program_channel;
static uint8_t g_program_value;
static uint8_t g_program_bank;
static uint8_t g_realtime_count;
static uint8_t g_realtime_last;

/*----- Static function implementations ------------------------------*/

static void _record_change(void *ctx, uint16_t param, uint16_t value) {

    (void)ctx;

    g_change_count++;
    g_change_param = param;
    g_change_value = value;
}

static void _record_program(void *ctx, uint8_t channel, uint8_t program,
                            uint8_t bank) {

    (void)ctx;

    g_program_count++;
    g_program_channel = channel;
    g_program_value = program;
    g_program_bank = bank;
}

static void _record_realtime(void *ctx, uint8_t status) {

    (void)ctx;

    g_realtime_count++;
    g_realtime_last = status;
}

static uint8_t _feed(t_eos_midi_input *input, const uint8_t *bytes,
                     uint8_t count) {

    uint8_t applied = 0u;
    uint8_t i;

    for (i = 0u; i < count; i++) {
        if (eos_midi_receive(input, bytes[i])) {
            applied++;
        }
    }

    return applied;
}

/*----- Extern function implementations ------------------------------*/

void run_midi(void) {

    t_eos_pattern pattern;
    t_eos_midi_input input;
    t_eos_midi_input fresh;
    const t_eos_param_info *info;
    uint16_t cutoff = eos_param_by_cc(74u);
    uint8_t msb;
    uint8_t lsb;
    uint8_t bad_msb;
    uint8_t bad_lsb;
    uint8_t applied;

    memset(&pattern, 0, sizeof(pattern));
    eos_patch_defaults(&pattern);
    eos_midi_init(&input, &pattern.part[0], 0u);
    eos_midi_set_change(&input, _record_change, NULL);
    eos_midi_set_program(&input, _record_program, NULL);
    eos_midi_set_realtime(&input, _record_realtime, NULL);

    info = eos_param_info(cutoff);

    check((cutoff != EOS_PARAM_NONE) && (info != NULL),
          "CC 74 reaches the cutoff record", __LINE__);

    if ((cutoff == EOS_PARAM_NONE) || (info == NULL)) {
        return;
    }

    msb = eos_param_nrpn_msb(cutoff);
    lsb = eos_param_nrpn_lsb(cutoff);
    bad_msb = (uint8_t)(eos_param_count() / EOS_PARAM_NRPN_PER_PAGE);
    bad_lsb = (uint8_t)(eos_param_count() % EOS_PARAM_NRPN_PER_PAGE);

    /* A direct CC maps the full 7 bit range onto the registry range. */
    {
        const uint8_t bytes[] = {0xb0u, 74u, 0u};

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 1u, "CC 74 applies once", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->min,
              "CC zero reaches the minimum", __LINE__);
        check(g_change_count == 1u, "the change callback runs once",
              __LINE__);
        check((g_change_param == cutoff) && (g_change_value == info->min),
              "the callback names the mapped value", __LINE__);
    }

    /* Running status: the second message sends only its two data bytes. */
    {
        const uint8_t bytes[] = {74u, 127u};

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 1u, "running status applies the next CC", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->max,
              "CC 127 reaches the maximum", __LINE__);
    }

    /* A different channel is consumed but does not touch the part. */
    {
        const uint8_t bytes[] = {0xb1u, 74u, 0u};

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "a channel mismatch is ignored", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->max,
              "a channel mismatch leaves the value alone", __LINE__);
    }

    /* A non-CC channel message must not shift the CC parser. */
    {
        const uint8_t note[] = {0x90u, 60u, 100u};
        const uint8_t cc[] = {0xb0u, 74u, 127u};

        applied = _feed(&input, note, (uint8_t)sizeof(note));
        check(applied == 0u, "a note message does not apply a parameter",
              __LINE__);
        applied = _feed(&input, cc, (uint8_t)sizeof(cc));
        check(applied == 1u, "CC still parses after a note message",
              __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->max,
              "the note does not disturb the cutoff", __LINE__);
    }

    /* Realtime bytes may sit between a status and its data bytes. */
    {
        const uint8_t bytes[] = {0xb0u, 0xf8u, 74u, 0u};

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 1u, "a realtime byte does not break the message",
              __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->min,
              "the realtime byte keeps the CC data", __LINE__);
        check((g_realtime_count == 1u) && (g_realtime_last == 0xf8u),
              "the clock byte reaches the realtime callback", __LINE__);
    }

    /* Clock, start, continue and stop are reported; active sensing is not. */
    {
        const uint8_t bytes[] = {0xf8u, 0xfau, 0xfbu, 0xfcu, 0xfeu};

        g_realtime_count = 0u;
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "realtime bytes are not parameter changes",
              __LINE__);
        check((g_realtime_count == 4u) && (g_realtime_last == 0xfcu),
              "the transport bytes reach the realtime callback", __LINE__);
    }

    /* Reset clears the stream but is not a clock or transport event. */
    {
        const uint8_t bytes[] = {0xffu};

        g_realtime_count = 0u;
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "reset is not a parameter change", __LINE__);
        check(g_realtime_count == 0u,
              "reset is not a realtime callback", __LINE__);
    }

    /* A system common message clears running status, so bare data is lost. */
    {
        const uint8_t bytes[] = {0xf1u, 0x00u, 74u, 0u};

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "system common clears running status", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->min,
              "bare data after system common is ignored", __LINE__);
    }

    /* NRPN selects one registry address and applies a 14 bit value. */
    {
        const uint8_t bytes[] = {0xb0u, 99u, msb, 98u, lsb,
                                 6u,   127u, 38u, 127u};

        g_change_count = 0u;
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 2u, "NRPN data MSB and LSB each apply", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == info->max,
              "NRPN 16383 reaches the maximum", __LINE__);
        check(g_change_count == 2u, "NRPN reports both data bytes", __LINE__);
    }

    /* The 14 bit midpoint uses the full registry range. */
    {
        const uint8_t bytes[] = {0xb0u, 99u, msb, 98u, lsb,
                                 6u,   64u, 38u, 0u};
        uint16_t expected =
            eos_param_clamp(cutoff,
                            (int32_t)(info->min +
                                      (((uint32_t)(info->max - info->min) *
                                            8192u +
                                        8191u) /
                                       16383u)));

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 2u, "the NRPN midpoint applies", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == expected,
              "NRPN 8192 reaches the midpoint", __LINE__);
    }

    /* NRPN addresses every registry record, including ones with no CC. */
    {
        uint8_t glide_msb = eos_param_nrpn_msb(EOS_P_GLIDE);
        uint8_t glide_lsb = eos_param_nrpn_lsb(EOS_P_GLIDE);
        const uint8_t bytes[] = {0xb0u, 99u, glide_msb, 98u, glide_lsb,
                                 6u,   127u, 38u, 127u};

        check(eos_param_cc(EOS_P_GLIDE) == EOS_PARAM_NO_CC,
              "the glide parameter has no direct CC", __LINE__);
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 2u, "NRPN applies a parameter without a CC",
              __LINE__);
        check(eos_patch_get(&pattern.part[0], EOS_P_GLIDE) ==
                  eos_param_info(EOS_P_GLIDE)->max,
              "the NRPN value reaches the no-CC parameter", __LINE__);
    }

    /* An NRPN address past the registry does nothing. */
    {
        const uint8_t bytes[] = {0xb0u, 99u, bad_msb, 98u, bad_lsb,
                                 6u,   127u, 38u, 127u};
        uint16_t before = eos_patch_get(&pattern.part[0], cutoff);

        check(eos_param_by_nrpn(bad_msb, bad_lsb) == EOS_PARAM_NONE,
              "the test address is outside the registry", __LINE__);
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "an unknown NRPN address is ignored", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == before,
              "an unknown NRPN leaves the part alone", __LINE__);
    }

    /* Selecting an RPN cancels the NRPN, so data entry cannot hit it. */
    {
        const uint8_t bytes[] = {0xb0u, 99u, msb, 98u, lsb,
                                 101u, 0u,  100u, 0u,
                                 6u,   127u};
        uint16_t before = eos_patch_get(&pattern.part[0], cutoff);

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "an RPN selection cancels the NRPN", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == before,
              "data entry after RPN selection does nothing", __LINE__);
    }

    /* System reset clears both the message and the NRPN selection. */
    {
        const uint8_t bytes[] = {0xb0u, 99u, msb, 98u, lsb,
                                 0xffu, 6u,  127u};
        uint16_t before = eos_patch_get(&pattern.part[0], cutoff);

        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "system reset clears the NRPN", __LINE__);
        check(eos_patch_get(&pattern.part[0], cutoff) == before,
              "data entry after reset does nothing", __LINE__);
    }

    /* A data byte with no status cannot start a message. */
    {
        const uint8_t bytes[] = {74u, 127u};

        eos_midi_init(&fresh, &pattern.part[0], 0u);
        applied = _feed(&fresh, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "a data byte without a status is ignored",
              __LINE__);
    }

    /* A parsed transport can enter at CC without rebuilding the bytes. */
    {
        const uint16_t parsed_cutoff = eos_param_by_cc(74u);
        const t_eos_param_info *parsed_info = eos_param_info(parsed_cutoff);

        eos_midi_init(&fresh, &pattern.part[1], 3u);
        eos_midi_set_change(&fresh, _record_change, NULL);
        g_change_count = 0u;

        check(eos_midi_receive_cc(&fresh, 3u, 74u, 127u),
              "a parsed CC applies on the matching channel", __LINE__);
        check((parsed_info != NULL) &&
                  (eos_patch_get(&pattern.part[1], parsed_cutoff) ==
                   parsed_info->max),
              "the parsed CC reaches the target part", __LINE__);
        check(!eos_midi_receive_cc(&fresh, 4u, 74u, 0u),
              "a parsed CC on another channel is ignored", __LINE__);

        eos_midi_set_channel(&fresh, 4u);

        check(eos_midi_receive_cc(&fresh, 4u, 74u, 0u),
              "a new channel takes the parsed CC", __LINE__);
        check((parsed_info != NULL) &&
                  (eos_patch_get(&pattern.part[1], parsed_cutoff) ==
                   parsed_info->min),
              "the new channel reaches the same part", __LINE__);
        check(!eos_midi_receive_cc(NULL, 4u, 74u, 127u),
              "a missing parsed input is ignored", __LINE__);
        check(g_change_count == 2u, "only the matching parsed CCs report",
              __LINE__);
    }

    /* Bank select and program change reach the program callback. */
    {
        const uint8_t bytes[] = {0xb0u, 0u, 2u, 0xc0u, 10u};

        g_program_count = 0u;
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "a program change is not a parameter", __LINE__);
        check(g_program_count == 1u, "the program callback runs once",
              __LINE__);
        check((g_program_channel == 0u) && (g_program_value == 10u) &&
                  (g_program_bank == 2u),
              "the callback reports channel, program and bank", __LINE__);
        check(eos_midi_receive_program(&input, 1u, 3u) == false,
              "a parsed program on another channel is ignored", __LINE__);
        check(g_program_count == 1u, "the mismatch does not report", __LINE__);
        check(eos_midi_receive_program(&input, 0u, 3u) == true,
              "a parsed program on the selected channel reports", __LINE__);
        check((g_program_count == 2u) && (g_program_value == 3u),
              "the parsed program reaches the callback", __LINE__);
    }

    /* Running status carries the next program change. */
    {
        const uint8_t bytes[] = {0xc0u, 1u, 2u};

        g_program_count = 0u;
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "running program changes are not parameters",
              __LINE__);
        check(g_program_count == 2u,
              "running status reports both program changes", __LINE__);
        check((g_program_value == 2u) && (g_program_bank == 2u),
              "the bank survives running status", __LINE__);
    }

    /* A program change on another channel does nothing. */
    {
        const uint8_t bytes[] = {0xc1u, 5u};

        g_program_count = 0u;
        applied = _feed(&input, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "a channel-mismatched program is not a parameter",
              __LINE__);
        check(g_program_count == 0u, "the mismatched program is ignored",
              __LINE__);
    }

    /* A missing target consumes the stream without a write. */
    {
        const uint8_t bytes[] = {0xb0u, 74u, 127u};

        eos_midi_init(&fresh, NULL, 0u);
        applied = _feed(&fresh, bytes, (uint8_t)sizeof(bytes));
        check(applied == 0u, "a missing target does not apply", __LINE__);
    }
}

/*----- End of file --------------------------------------------------*/
