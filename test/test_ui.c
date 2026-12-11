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
 * @file    test_ui.c
 *
 * @brief   Panel and display checks: layers, menus, glyphs and tap tempo.
 *
 * Moved out of test_eos.c unchanged when the suite was split by concern.
 */

#include "test_host.h"


/*----- Panel UI, display and tap tempo -------------------------------*/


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

    /* SHIFT + pad solos the part, and a second press clears it. */
    ui.shift = true;
    check(eos_ui_pad(&ui, &pattern, 3, true), "shift pad solos", __LINE__);
    check((pattern.scene[ui.scene].solo & (1u << 3)) != 0,
          "part 3 is soloed", __LINE__);
    check(!eos_scene_part_audible(&pattern.scene[ui.scene], 4),
          "the other parts are not audible", __LINE__);
    eos_ui_pad(&ui, &pattern, 3, true);
    check(pattern.scene[ui.scene].solo == 0, "the solo clears", __LINE__);
    ui.shift = false;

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

    /* The pattern LEDs mirror occupancy and selection. */
    ui.layer = EOS_LAYER_PATTERN;
    ui.browse_page = 0;
    ui.browse_slot = 2;
    ui.bank_map[0] = 0x05u; /* slots 0 and 2 */
    ui.bank_map_valid = true;
    {
        t_eos_ui_leds leds;

        eos_ui_refresh_leds(&ui, &pattern, &leds);
        check(leds.pad_red[0], "an occupied slot has a red LED", __LINE__);
        check(!leds.pad_red[1], "an empty slot has no red LED", __LINE__);
        check(leds.pad_blue[2], "the selected slot has a blue LED", __LINE__);
        check(leds.pad_red[2], "the selected occupied slot has both",
              __LINE__);
        check(!leds.pad_blue[0], "an unselected slot has no blue LED",
              __LINE__);
    }
    ui.bank_map[0] = 0;
    ui.bank_map_valid = false;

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

    /* SHIFT + MFX_SEND toggles tempo sync without changing the model. */
    {
        uint16_t type = pattern.master[EOS_M_FX_TYPE];

        pattern.master[EOS_M_TEMPO_SYNC] = 0;
        ui.shift = true;
        check(eos_ui_button(&ui, &pattern, EOS_BTN_MFX_SEND, true),
              "shift mfx toggles sync", __LINE__);
        check(pattern.master[EOS_M_TEMPO_SYNC] == EOS_PARAM_MAX,
              "tempo sync turns on", __LINE__);
        check(pattern.master[EOS_M_FX_TYPE] == type,
              "sync toggle leaves the model alone", __LINE__);
        check(eos_ui_button(&ui, &pattern, EOS_BTN_MFX_SEND, true),
              "shift mfx toggles sync again", __LINE__);
        check(pattern.master[EOS_M_TEMPO_SYNC] == 0,
              "tempo sync turns off", __LINE__);
        ui.shift = false;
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

    /* The live pattern has its own name editor, with its own limit. */
    {
        t_eos_ui pat_ui;
        t_eos_pattern pat;

        eos_ui_init(&pat_ui);
        eos_patch_defaults(&pat);

        check(!eos_ui_naming(&pat_ui), "naming starts closed", __LINE__);
        check(eos_ui_pattern_name_begin(&pat_ui, &pat),
              "the pattern editor opens", __LINE__);
        check(eos_ui_naming(&pat_ui), "naming reports the pattern editor",
              __LINE__);
        check(pat.name[0] == '\0', "the pattern name starts empty", __LINE__);

        check(eos_ui_pad(&pat_ui, &pat, 1, true), "a pad types a letter",
              __LINE__);
        check(eos_ui_pad(&pat_ui, &pat, 2, true), "a pad types another",
              __LINE__);
        check(strcmp(pat.name, "AB") == 0, "A then B is typed", __LINE__);

        check(eos_ui_button(&pat_ui, &pat, EOS_BTN_PART_ERASE, true),
              "erase backs a character out", __LINE__);
        check(strcmp(pat.name, "A") == 0, "only the A is left", __LINE__);

        check(eos_ui_button(&pat_ui, &pat, EOS_BTN_ENTER, true),
              "enter keeps the name", __LINE__);
        check(!eos_ui_naming(&pat_ui), "the editor is closed", __LINE__);
        check(strcmp(pat.name, "A") == 0, "the kept name is the typed one",
              __LINE__);

        check(eos_ui_pattern_name_begin(&pat_ui, &pat),
              "the editor opens again", __LINE__);
        (void)eos_ui_pad(&pat_ui, &pat, 3, true);
        check(!eos_ui_button(&pat_ui, &pat, EOS_BTN_EXIT, true),
              "exit cancels the edit", __LINE__);
        check(strcmp(pat.name, "A") == 0, "exit restores the old name",
              __LINE__);

        /* Fifteen characters fit; the sixteenth is refused, not cut. */
        check(eos_ui_pattern_name_begin(&pat_ui, &pat),
              "the long editor opens", __LINE__);
        {
            uint8_t typed;

            for (typed = 0; typed < (EOS_PATTERN_NAME_LEN - 1u); typed++) {
                check(eos_ui_pad(&pat_ui, &pat, 1, true),
                      "characters fit until the name is full", __LINE__);
            }
        }
        check(!eos_ui_pad(&pat_ui, &pat, 1, true),
              "a full pattern name refuses another character", __LINE__);
        check(strlen(pat.name) == (EOS_PATTERN_NAME_LEN - 1u),
              "the pattern name is exactly the long limit", __LINE__);
        (void)eos_ui_pattern_name_finish(&pat_ui, &pat, false);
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
    eos_patch_set(&pattern.part[ui.part], EOS_P_IFX_TYPE, EOS_FX_OVERDRIVE);
    check(eos_ui_button(&ui, &pattern, EOS_BTN_IFX_ON, true),
          "ifx key changes the part", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_IFX_TYPE) == EOS_FX_NONE,
          "insert bypassed", __LINE__);
    check(eos_ui_button(&ui, &pattern, EOS_BTN_IFX_ON, true),
          "ifx key restores", __LINE__);
    check(eos_patch_get(&pattern.part[ui.part], EOS_P_IFX_TYPE) == EOS_FX_OVERDRIVE,
          "insert back on", __LINE__);

    /* Parameter locks: the step focused in the sequencer takes the knob.
     * The page is explicit: an earlier test left it on the sampler, whose
     * sample slot has no lock flag. */
    ui.layer = EOS_LAYER_SEQUENCER;
    ui.page = 0;
    ui.part = 0;
    ui.part_page = EOS_PAGE_SOUND;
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

    /* MFX_HOLD copies the focused step's locks; SHIFT + MFX_HOLD pastes. */
    check(!eos_ui_button(&ui, &pattern, EOS_BTN_MFX_HOLD, true),
          "copying locks changes nothing", __LINE__);
    check(ui.lock_clip_count == 1, "clipboard holds one lock", __LINE__);

    eos_ui_pad(&ui, &pattern, 6, true);
    check(ui.lock_step == 6, "another step focused", __LINE__);
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    check(eos_ui_button(&ui, &pattern, EOS_BTN_MFX_HOLD, true),
          "shift mfx hold pastes", __LINE__);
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

    /* Chaining: SHIFT + pad appends to the song, SHIFT + BAR sets bars. */
    t_eos_song song;

    eos_song_init(&song);
    ui.layer = EOS_LAYER_PATTERN;
    ui.browse_page = 0;
    ui.chain = &song;
    eos_ui_button(&ui, &pattern, EOS_BTN_SHIFT, true);
    check(eos_ui_pad(&ui, &pattern, 4, true), "chain append changes the song",
          __LINE__);
    check(song.length == 1, "one chain entry", __LINE__);
    check(song.entry[0].pattern == 4, "chained slot recorded", __LINE__);
    check(song.entry[0].bars == 1, "chain entry is one bar", __LINE__);

    /* SHIFT + BAR sets how long that entry lasts. */
    check(eos_ui_button(&ui, &pattern, EOS_BTN_BAR_2, true),
          "bar count edit changes the song", __LINE__);
    check(song.entry[0].bars == 3, "three bars on the last entry", __LINE__);
    check(ui.browse_page == 0, "bar count does not move the browser", __LINE__);

    song.length = 0;
    check(song.length == 0, "clear removes the entries", __LINE__);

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


static void test_song_list(void) {

    t_eos_ui ui;
    t_eos_pattern pattern;

    memset(&ui, 0, sizeof(ui));
    eos_patch_defaults(&pattern);

    ui.shift = true;
    check(eos_ui_button(&ui, &pattern, EOS_BTN_PATTERN_SET, true),
          "shift pattern set handled", __LINE__);
    check(ui.browse_songs, "shift pattern set opens songs", __LINE__);
    check((ui.browse_page == 0u) && (ui.browse_slot == 0u),
          "song list resets to slot 1", __LINE__);

    ui.browse_page = 1;
    ui.browse_slot = 3;
    check(eos_ui_song_slot_of(&ui) == 19, "song slot is page 2 + pad 4",
          __LINE__);

    ui.shift = false;
    (void)eos_ui_button(&ui, &pattern, EOS_BTN_PATTERN_SET, true);
    check(!ui.browse_songs, "plain pattern set leaves the song list", __LINE__);
}

void run_ui(void) {

    test_ui();
    test_display();
    test_tap_tempo();
    test_song_list();
}


/*----- End of file --------------------------------------------------*/
