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
 along with this program.  If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    test_param.c
 *
 * @brief   Walk the parameter registry and its generated maps.
 *
 * The registry is the only table: the knob page, the lock gate and the CC
 * and NRPN maps must all agree with it. A new parameter without a page, a
 * duplicate CC or an address that does not read back fails here.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

/*----- Extern function implementations ------------------------------*/

void run_param(void) {

    uint8_t cc_seen[128];
    uint8_t nrpn_seen[EOS_PARAM_NRPN_PAGES * EOS_PARAM_NRPN_PER_PAGE];
    uint16_t i;
    uint16_t nrpn_count = 0;
    uint8_t page;

    check(eos_param_count() == EOS_PART_PARAM_COUNT,
          "one record per part parameter", __LINE__);
    check(eos_param_info(EOS_PART_PARAM_COUNT) == NULL,
          "there is no record past the table", __LINE__);
    check(eos_param_cc(EOS_PART_PARAM_COUNT) == EOS_PARAM_NO_CC,
          "an out-of-range index has no CC", __LINE__);

    memset(cc_seen, 0, sizeof(cc_seen));
    memset(nrpn_seen, 0, sizeof(nrpn_seen));

    for (i = 0; i < EOS_PART_PARAM_COUNT; i++) {

        const t_eos_param_info *info = eos_param_info(i);
        uint8_t msb;
        uint8_t lsb;

        check(info != NULL, "every index has a record", __LINE__);

        if (info == NULL) {
            continue;
        }

        check((info->name != NULL) && (info->name[0] != '\0'),
              "the record has a name", __LINE__);
        check((info->min <= info->def) && (info->def <= info->max),
              "the default is inside the range", __LINE__);
        check(info->page < EOS_PART_PAGES, "the page is one of the six",
              __LINE__);
        check(info->knob < EOS_KNOB_COUNT, "the knob is one of the eleven",
              __LINE__);
        check(eos_ui_knob_param_for(info->page, info->knob) == i,
              "the page and knob find the record", __LINE__);

        if (i > 0u) {
            check(strcmp(info->name, eos_param_name((uint16_t)(i - 1u))) != 0,
                  "the names are unique", __LINE__);
        }

        msb = eos_param_nrpn_msb(i);
        lsb = eos_param_nrpn_lsb(i);

        check(msb < EOS_PARAM_NRPN_PAGES, "the NRPN page fits the manual",
              __LINE__);
        check(lsb < EOS_PARAM_NRPN_PER_PAGE, "the NRPN index fits the page",
              __LINE__);
        check(eos_param_by_nrpn(msb, lsb) == i,
              "the NRPN address reads back", __LINE__);

        nrpn_seen[((uint16_t)msb * EOS_PARAM_NRPN_PER_PAGE) + lsb] = 1u;

        if ((info->cc != EOS_PARAM_NO_CC) && (info->cc < 128u)) {

            check(cc_seen[info->cc] == 0,
                  "no two records share a CC", __LINE__);
            cc_seen[info->cc] = 1u;
            check(eos_param_by_cc(info->cc) == i, "the CC reads back",
                  __LINE__);
        }
    }

    for (i = 0; i < (EOS_PARAM_NRPN_PAGES * EOS_PARAM_NRPN_PER_PAGE); i++) {
        nrpn_count = (uint16_t)(nrpn_count + (nrpn_seen[i] ? 1u : 0u));
    }

    check(nrpn_count == EOS_PART_PARAM_COUNT,
          "every parameter has exactly one NRPN address", __LINE__);

    /* The factory CC map in usermanual.md section 14.3. */
    check(eos_param_by_cc(7) == EOS_P_AMP_LEVEL, "CC 7 is the part level",
          __LINE__);
    check(eos_param_by_cc(10) == EOS_P_PAN, "CC 10 is the pan", __LINE__);
    check(eos_param_by_cc(71) == EOS_P_RESONANCE,
          "CC 71 is the filter resonance", __LINE__);
    check(eos_param_by_cc(72) == EOS_P_AMP_RELEASE,
          "CC 72 is the amp release", __LINE__);
    check(eos_param_by_cc(73) == EOS_P_AMP_ATTACK,
          "CC 73 is the amp attack", __LINE__);
    check(eos_param_by_cc(74) == EOS_P_CUTOFF, "CC 74 is the cutoff",
          __LINE__);
    check(eos_param_by_cc(75) == EOS_P_AMP_DECAY,
          "CC 75 is the amp decay", __LINE__);
    check(eos_param_by_cc(76) == EOS_P_LFO1_RATE,
          "CC 76 is the LFO rate", __LINE__);
    check(eos_param_by_cc(77) == EOS_P_LFO1_DEPTH,
          "CC 77 is the LFO depth", __LINE__);
    check(eos_param_by_cc(78) == EOS_P_FILTER_EG_AMOUNT,
          "CC 78 is the filter envelope amount", __LINE__);

    check(eos_param_by_cc(1) == EOS_PARAM_NONE,
          "a CC outside the map has no parameter", __LINE__);
    check(eos_param_by_cc(EOS_PARAM_NO_CC) == EOS_PARAM_NONE,
          "the no-CC marker never matches", __LINE__);

    /* NRPN bounds and the addresses past the last record. */
    check(eos_param_nrpn_msb(EOS_PART_PARAM_COUNT) == 0xffu,
          "no MSB past the table", __LINE__);
    check(eos_param_nrpn_lsb(EOS_PART_PARAM_COUNT) == 0xffu,
          "no LSB past the table", __LINE__);
    check(eos_param_by_nrpn(EOS_PARAM_NRPN_PAGES, 0) == EOS_PARAM_NONE,
          "no MSB past the manual", __LINE__);
    check(eos_param_by_nrpn(0, EOS_PARAM_NRPN_PER_PAGE) == EOS_PARAM_NONE,
          "no LSB past the page", __LINE__);
    check(eos_param_by_nrpn(4, 0) == EOS_PARAM_NONE,
          "an NRPN past the last record is ignored", __LINE__);

    /* The level knob is on every page; the sampler has one empty cell. */
    for (page = 0; page < EOS_PART_PAGES; page++) {
        check(eos_ui_knob_param_for(page, EOS_KNOB_COUNT - 1) ==
                  EOS_P_AMP_LEVEL,
              "the last knob is the level on every page", __LINE__);
    }

    check(eos_ui_knob_param_for(EOS_PAGE_SOUND, 9) == EOS_P_FILTER_EG_AMOUNT,
          "the sound page ends on the filter envelope amount", __LINE__);
    check(eos_ui_knob_param_for(EOS_PAGE_SAMPLER, 9) == EOS_PARAM_NONE,
          "the sampler page has an empty cell", __LINE__);
    check(eos_ui_knob_param_for(EOS_PART_PAGES, 0) == EOS_PARAM_NONE,
          "no page past the sixth", __LINE__);
    check(eos_ui_knob_param_for(0, EOS_KNOB_COUNT) == EOS_PARAM_NONE,
          "no knob past the eleventh", __LINE__);

    /* The insert type knob reaches only bypass and the six shapers. */
    {
        uint8_t only_insert = 1u;
        uint16_t value = EOS_FX_NONE;
        uint8_t slot;
        uint16_t knob;

        for (knob = 0; knob <= EOS_KNOB_MAX; knob++) {
            if (!eos_fx_is_insert(
                    (uint8_t)eos_param_knob_to_value(EOS_P_IFX_TYPE,
                                                     (uint8_t)knob))) {
                only_insert = 0u;
            }
        }

        check(only_insert, "the insert knob offers only shapers", __LINE__);
        check(eos_param_knob_to_value(EOS_P_IFX_TYPE, 0) == EOS_FX_NONE,
              "the insert knob starts at bypass", __LINE__);
        check(eos_param_knob_to_value(EOS_P_IFX_TYPE, EOS_KNOB_MAX) ==
                  EOS_FX_COMPRESSOR,
              "the insert knob ends at the compressor", __LINE__);

        for (slot = 0; slot < EOS_FX_INSERT_COUNT; slot++) {
            uint8_t type = eos_fx_insert_type(slot);

            check(eos_param_value_to_knob(EOS_P_IFX_TYPE, type) ==
                      (uint8_t)(((uint32_t)slot * EOS_KNOB_MAX) /
                                (EOS_FX_INSERT_COUNT - 1u)),
                  "the insert slot maps to its knob", __LINE__);
        }

        for (slot = 1; slot < EOS_FX_INSERT_COUNT; slot++) {
            value = eos_param_step(EOS_P_IFX_TYPE, value, 1);
        }

        check(value == EOS_FX_COMPRESSOR,
              "stepping forward reaches the compressor", __LINE__);
        check(eos_param_step(EOS_P_IFX_TYPE, value, 1) == EOS_FX_NONE,
              "stepping past the compressor wraps to bypass", __LINE__);
        check(eos_param_step(EOS_P_IFX_TYPE, EOS_FX_NONE, -1) ==
                  EOS_FX_COMPRESSOR,
              "stepping back from bypass wraps to the compressor", __LINE__);

        check(eos_param_clamp(EOS_P_IFX_TYPE, EOS_FX_DELAY) == EOS_FX_NONE,
              "a time based insert clamps to bypass", __LINE__);
        check(eos_param_clamp(EOS_P_IFX_TYPE, EOS_FX_OVERDRIVE) ==
                  EOS_FX_OVERDRIVE,
              "a shaping insert clamps to itself", __LINE__);
        check(eos_param_clamp(EOS_P_IFX_TYPE, -1) == EOS_FX_NONE,
              "a negative insert clamps to bypass", __LINE__);
        check(eos_param_clamp(EOS_P_IFX_TYPE, EOS_FX_COUNT) == EOS_FX_NONE,
              "an insert past the catalog clamps to bypass", __LINE__);
        check(eos_param_clamp(EOS_P_IFX_TYPE, EOS_FX_COUNT + 0x100) ==
                  EOS_FX_NONE,
              "a wide insert value clamps to bypass", __LINE__);
    }

    /* The lock flag gates the sequencer route. */
    {
        t_eos_ui ui;
        t_eos_pattern pattern;

        eos_ui_init(&ui);
        memset(&pattern, 0, sizeof(pattern));

        ui.layer = EOS_LAYER_SEQUENCER;
        ui.part_page = EOS_PAGE_SOUND;
        ui.lock_focus = true;
        ui.lock_step = 0;
        ui.part = 0;

        check(eos_ui_lock_knob(&ui, &pattern, 5, 400),
              "a lockable parameter writes a lock", __LINE__);
        check(pattern.pattern[0].steps[0].lock_count == 1,
              "the lock lands on the step", __LINE__);
        check(pattern.pattern[0].steps[0].locks[0].param == EOS_P_CUTOFF,
              "the lock names the cutoff", __LINE__);

        ui.part_page = EOS_PAGE_SAMPLER;
        check(!eos_ui_lock_knob(&ui, &pattern, 0, 10),
              "the sample slot is not lockable", __LINE__);
        check(pattern.pattern[0].steps[0].lock_count == 1,
              "the refused lock writes nothing", __LINE__);
    }
}

/*----- End of file --------------------------------------------------*/
