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
 * @file    test_screen.c
 *
 * @brief   The pixel layer, the screen stack and the 128 by 64 drawings.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

#include "eos_gfx.h"
#include "eos_screen.h"

/*----- Static variable definitions ----------------------------------*/

static t_eos_gfx g_gfx;
static t_eos_pattern g_pattern;
static t_eos_song g_song;
static t_eos_project g_project;
static t_eos_ui g_ui;
static t_eos_screen g_screen;
static t_eos_screen_status g_status;

static const uint32_t g_hashes[EOS_SCREEN_COUNT] = {
    0xad7eec40u, 0x44adbf92u, 0xdeb9cd51u, 0x1016db48u,
    0x57ab9418u, 0x121f0587u, 0x82cc6815u, 0x30d92483u,
    0x697c93ebu, 0x9e65b90fu};

static const uint32_t g_dialog_hash = 0x223391bfu;
static const uint32_t g_toast_hash = 0x31c719b6u;

/*----- Static function prototypes -----------------------------------*/

static uint32_t _hash(const t_eos_gfx *gfx);
static void _setup(void);
static void _draw(uint8_t kind);

/*----- Extern function implementations ------------------------------*/

void run_screen(void) {

    char note[8];
    char line[33];
    t_eos_screen_status status;
    uint32_t overlay_hash;
    uint8_t kind;

    _setup();

    /* Note labels follow the manual: note 0 is C0 and 127 is G10. */
    eos_screen_note_name(0, note);
    check(strcmp(note, "C0") == 0, "note 0 is C0", __LINE__);
    eos_screen_note_name(60, note);
    check(strcmp(note, "C5") == 0, "note 60 is C5", __LINE__);
    eos_screen_note_name(127, note);
    check(strcmp(note, "G10") == 0, "note 127 is G10", __LINE__);
    eos_screen_note_name(128, note);
    check(strcmp(note, "OFF") == 0, "a missing note is OFF", __LINE__);

    /* The status row is fixed and shows the manual's five fields. */
    memset(&status, 0, sizeof(status));
    status.bpm = 120;
    status.playing = true;
    eos_screen_status_line(&status, line, sizeof(line));
    check(strcmp(line, "S1 P01 120 PLAY B1") == 0,
          "the status row has the manual text", __LINE__);
    status.bpm = 99;
    status.scene = 7;
    status.part = 15;
    status.bar = 7;
    status.playing = false;
    status.recording = true;
    eos_screen_status_line(&status, line, sizeof(line));
    check(strcmp(line, "S8 P16 099 REC B8") == 0,
          "the status row follows scene, part and record", __LINE__);

    /* Pixels clip, and a clear sets every bit. */
    eos_gfx_clear(&g_gfx, false);
    check(!eos_gfx_get(&g_gfx, 0, 0), "a clear buffer is dark", __LINE__);
    eos_gfx_pixel(&g_gfx, 0, 0, true);
    check(eos_gfx_get(&g_gfx, 0, 0), "a pixel is set", __LINE__);
    eos_gfx_pixel(&g_gfx, -1, 0, true);
    eos_gfx_pixel(&g_gfx, EOS_GFX_WIDTH, 0, true);
    eos_gfx_pixel(&g_gfx, 0, EOS_GFX_HEIGHT, true);
    check(!eos_gfx_get(&g_gfx, 0, 1), "outside pixels are clipped", __LINE__);
    eos_gfx_clear(&g_gfx, true);
    check(eos_gfx_get(&g_gfx, 127, 63), "a lit clear fills the panel",
          __LINE__);
    eos_gfx_pixel(&g_gfx, 127, 63, false);
    check(!eos_gfx_get(&g_gfx, 127, 63), "the last pixel clears", __LINE__);

    /* Shapes. */
    eos_gfx_clear(&g_gfx, false);
    eos_gfx_line(&g_gfx, 0, 0, 10, 0, true);
    check(eos_gfx_get(&g_gfx, 5, 0), "a line draws its middle", __LINE__);
    eos_gfx_box(&g_gfx, 2, 2, 5, 4, true);
    check(eos_gfx_get(&g_gfx, 2, 2), "a box draws a corner", __LINE__);
    check(eos_gfx_get(&g_gfx, 6, 5), "a box draws the far corner", __LINE__);
    check(!eos_gfx_get(&g_gfx, 4, 4), "a box leaves its middle dark",
          __LINE__);
    eos_gfx_fill(&g_gfx, 3, 3, 2, 2, true);
    check(eos_gfx_get(&g_gfx, 4, 4), "a fill covers its area", __LINE__);
    eos_gfx_invert(&g_gfx, 3, 3, 2, 2);
    check(!eos_gfx_get(&g_gfx, 4, 4), "an invert flips the area", __LINE__);

    /* Bitmaps and text. */
    {
        static const uint8_t icon[8] = {0x81, 0x42, 0x24, 0x18,
                                        0x18, 0x24, 0x42, 0x81};

        eos_gfx_clear(&g_gfx, false);
        eos_gfx_bitmap(&g_gfx, 10, 10, icon, 8, 8);
        check(eos_gfx_get(&g_gfx, 10, 10), "a bitmap draws its first bit",
              __LINE__);
        check(eos_gfx_get(&g_gfx, 17, 10), "a bitmap draws its last bit",
              __LINE__);
        check(!eos_gfx_get(&g_gfx, 12, 10), "a bitmap keeps a zero bit dark",
              __LINE__);
    }

    eos_gfx_clear(&g_gfx, false);
    eos_gfx_text(&g_gfx, 0, 0, "A", 1);
    check(eos_gfx_get(&g_gfx, 1, 0), "the A starts at its top middle",
          __LINE__);
    check(eos_gfx_get(&g_gfx, 0, 4), "the A has its left foot", __LINE__);
    check(eos_gfx_text_width("AB", 1) == 8, "two letters are eight pixels",
          __LINE__);
    check(eos_gfx_text_width("AB", 2) == 14, "two large letters are fourteen",
          __LINE__);

    eos_gfx_clear(&g_gfx, true);
    eos_gfx_text_inv(&g_gfx, 0, 0, "A", 1);
    check(!eos_gfx_get(&g_gfx, 1, 0), "inverted text is dark on a lit bar",
          __LINE__);

    /* The stack backs out one level at a time. */
    eos_screen_init(&g_screen);
    check(g_screen.kind == EOS_SCREEN_HOME, "the shell starts at home",
          __LINE__);
    eos_screen_open(&g_screen, EOS_SCREEN_PARAM);
    check(g_screen.kind == EOS_SCREEN_PARAM, "a screen opens", __LINE__);
    check(eos_screen_back(&g_screen), "back leaves the screen", __LINE__);
    check(g_screen.kind == EOS_SCREEN_HOME, "back returns home", __LINE__);
    check(!eos_screen_back(&g_screen), "home has nowhere to back out to",
          __LINE__);

    /* Dialogs stack, and a full stack refuses another prompt. */
    eos_screen_dialog(&g_screen, "ONE", "1");
    eos_screen_dialog(&g_screen, "TWO", "2");
    eos_screen_dialog(&g_screen, "THREE", "3");
    eos_screen_dialog(&g_screen, "FOUR", "4");
    eos_screen_dialog(&g_screen, "FIVE", "5");
    check(g_screen.dialog_depth == EOS_SCREEN_DIALOG_MAX,
          "the dialog stack stops at its limit", __LINE__);
    check(strcmp(g_screen.dialog_title[EOS_SCREEN_DIALOG_MAX - 1], "FOUR") ==
              0,
          "the full stack keeps its top", __LINE__);

    while (g_screen.dialog_depth > 0u) {
        (void)eos_screen_dialog_answer(&g_screen, false);
    }

    /* Dialogs stack, and the newest one is the visible prompt. */
    eos_screen_dialog(&g_screen, "FIRST PROMPT", "ONE");
    eos_screen_dialog(&g_screen, "SECOND PROMPT", "TWO");
    check(g_screen.dialog_depth == 2, "dialogs stack", __LINE__);
    check(strcmp(g_screen.dialog_title[1], "SECOND PROMPT") == 0,
          "the newest dialog is on top", __LINE__);
    _draw(EOS_SCREEN_HOME);
    check(strcmp(g_screen.dialog_title[g_screen.dialog_depth - 1],
                 "SECOND PROMPT") == 0,
          "the top dialog is visible", __LINE__);
    check(!eos_screen_dialog_answer(&g_screen, false),
          "EXIT answers no", __LINE__);
    check((g_screen.dialog_depth == 1) && g_screen.dialog_open,
          "the older dialog returns", __LINE__);
    check(eos_screen_dialog_answer(&g_screen, true),
          "ENTER answers yes", __LINE__);
    check(!g_screen.dialog_open, "the last answer closes the stack",
          __LINE__);

    /* A dialog takes ENTER or EXIT, and a held button acts once. */
    eos_screen_open(&g_screen, EOS_SCREEN_PARAM);
    eos_screen_dialog(&g_screen, "OVERWRITE PATTERN", "SLOT A05 IS USED");
    check(g_screen.dialog_open, "a dialog opens", __LINE__);
    check(eos_screen_button(&g_screen, EOS_BTN_EXIT, true),
          "EXIT reaches the dialog", __LINE__);
    check(!g_screen.dialog_open, "EXIT closes the dialog", __LINE__);
    check(!eos_screen_button(&g_screen, EOS_BTN_EXIT, true),
          "a held EXIT does not act twice", __LINE__);
    check(g_screen.kind == EOS_SCREEN_PARAM,
          "the held EXIT did not back out", __LINE__);
    check(!eos_screen_button(&g_screen, EOS_BTN_EXIT, false),
          "releasing a button is not an action", __LINE__);
    check(eos_screen_button(&g_screen, EOS_BTN_EXIT, true),
          "a fresh EXIT backs out", __LINE__);
    check(g_screen.kind == EOS_SCREEN_HOME, "the fresh EXIT returned home",
          __LINE__);

    eos_screen_dialog(&g_screen, "CLEAR PATTERN", "ENTER YES EXIT NO");
    check(eos_screen_button(&g_screen, EOS_BTN_ENTER, true),
          "ENTER answers the dialog", __LINE__);
    check(!g_screen.dialog_open, "the answer closes the dialog", __LINE__);
    check(!eos_screen_button(&g_screen, EOS_BTN_ENTER, false),
          "releasing ENTER is not an action", __LINE__);

    /* Every screen draws, and each drawing has a stable 128 by 64 hash. */
    for (kind = 0; kind < EOS_SCREEN_COUNT; kind++) {
        _draw(kind);
        check(_hash(&g_gfx) == g_hashes[kind],
              "the screen matches its 128 by 64 reference", __LINE__);
    }

    /* Every workspace keeps the five-row frame: status, title, body, rail,
       footer. The boot screen has no rail or footer. */
    for (kind = 0; kind < EOS_SCREEN_COUNT; kind++) {

        if (kind == EOS_SCREEN_BOOT) {
            _draw(kind);
            check(!eos_gfx_get(&g_gfx, 0, 52),
                  "the boot screen has no knob rail", __LINE__);
            continue;
        }

        _draw(kind);
        check(eos_gfx_get(&g_gfx, 0, 0), "the status row is drawn", __LINE__);
        check(eos_gfx_get(&g_gfx, 0, 6), "the title row is drawn", __LINE__);
        check(eos_gfx_get(&g_gfx, 0, 52), "the knob rail is drawn", __LINE__);
        check(eos_gfx_get(&g_gfx, 0, 58), "the footer is drawn", __LINE__);
    }

    /* The selected knob cell is inverted where the page has a knob focus. */
    g_screen.focus = 0;
    _draw(EOS_SCREEN_PARAM);
    check(!eos_gfx_get(&g_gfx, 1, 52),
          "the selected knob cell is inverted", __LINE__);
    check(eos_gfx_get(&g_gfx, 12, 52),
          "an unselected knob cell is lit", __LINE__);
    g_screen.focus = 1;
    _draw(EOS_SCREEN_PARAM);
    check(eos_gfx_get(&g_gfx, 1, 52),
          "the first knob cell is lit again", __LINE__);
    check(!eos_gfx_get(&g_gfx, 12, 52),
          "the second knob cell is inverted", __LINE__);
    g_screen.focus = 10;
    _draw(EOS_SCREEN_PARAM);
    check(!eos_gfx_get(&g_gfx, 111, 52),
          "the last knob cell is inverted", __LINE__);
    g_screen.focus = 0;

    /* The status row carries the unsaved mark. */
    {
        char line[40];

        g_status.dirty = true;
        eos_screen_status_line(&g_status, line, (uint8_t)sizeof(line));
        check(strchr(line, '*') != NULL,
              "the dirty mark is in the status line", __LINE__);

        g_status.dirty = false;
        eos_screen_status_line(&g_status, line, (uint8_t)sizeof(line));
        check(strchr(line, '*') == NULL,
              "a clean pattern has no dirty mark", __LINE__);
    }

    /* PERFORM keeps the 4 by 4 grid and adds the selected part inspector. */
    {
        uint8_t x;
        bool lit = false;

        _draw(EOS_SCREEN_HOME);
        check(eos_gfx_get(&g_gfx, 0, 12),
              "the first part cell starts at row 12", __LINE__);
        check(eos_gfx_get(&g_gfx, 0, 19),
              "a part cell is eight pixels tall", __LINE__);

        for (x = 0; x < EOS_GFX_WIDTH; x++) {
            lit = lit || eos_gfx_get(&g_gfx, x, 45);
        }

        check(lit, "the PERFORM inspector row is drawn", __LINE__);
    }

    /* The SEQUENCE grid marks state, playhead, focus and locks. */
    {
        uint32_t plain;
        uint32_t filled;

        g_ui.page = 0;
        g_screen.step = 1;
        g_status.playing = false;
        g_status.bar = 0;
        g_status.step = 0;
        _draw(EOS_SCREEN_STEPS);
        plain = _hash(&g_gfx);

        check(eos_gfx_get(&g_gfx, 30, 15),
              "the focused step is ringed", __LINE__);
        check(!eos_gfx_get(&g_gfx, 24, 15),
              "the focused step keeps its interior dark", __LINE__);

        g_status.playing = true;
        g_status.step = 2;
        _draw(EOS_SCREEN_STEPS);
        check(_hash(&g_gfx) != plain,
              "the playhead changes the grid", __LINE__);
        check(eos_gfx_get(&g_gfx, 44, 15),
              "the playhead cell is inverted", __LINE__);
        check(!eos_gfx_get(&g_gfx, 39, 15),
              "the playhead has a dark marker", __LINE__);

        g_status.playing = false;
        g_pattern.pattern[0].steps[3].lock_count = 1;
        _draw(EOS_SCREEN_STEPS);
        check(eos_gfx_get(&g_gfx, 61, 14),
              "a lock draws a dot in the cell", __LINE__);
        g_pattern.pattern[0].steps[3].lock_count = 0;
        _draw(EOS_SCREEN_STEPS);
        check(!eos_gfx_get(&g_gfx, 61, 14),
              "a step without locks has no dot", __LINE__);

        g_pattern.pattern[0].steps[4].flags = EOS_STEP_ACTIVE | EOS_STEP_FILL;
        _draw(EOS_SCREEN_STEPS);
        filled = _hash(&g_gfx);
        check(filled != plain, "a fill changes the grid", __LINE__);
        g_pattern.pattern[0].steps[4].flags = EOS_STEP_ACTIVE | EOS_STEP_SLIDE;
        _draw(EOS_SCREEN_STEPS);
        check(_hash(&g_gfx) != filled, "a slide changes the grid", __LINE__);
        g_pattern.pattern[0].steps[4].flags = EOS_STEP_ACTIVE | EOS_STEP_TIE;
        _draw(EOS_SCREEN_STEPS);
        check(_hash(&g_gfx) != filled, "a tie changes the grid", __LINE__);
        g_pattern.pattern[0].steps[4].flags = EOS_STEP_ACTIVE;

        g_ui.page = 1;
        _draw(EOS_SCREEN_STEPS);
        check(_hash(&g_gfx) != plain,
              "the page changes the grid range", __LINE__);
        g_ui.page = 0;
        g_screen.step = 0;
        g_status.playing = true;
        g_status.step = 0;
    }

    /* The SOUND graph follows the part, not a fixed shape. */
    {
        g_ui.part_page = EOS_PAGE_SOUND;
        g_screen.focus = 0;
        eos_patch_set(&g_pattern.part[0], EOS_P_CUTOFF, 900);
        eos_patch_set(&g_pattern.part[0], EOS_P_RESONANCE, 0);
        _draw(EOS_SCREEN_PARAM);
        check(eos_gfx_get(&g_gfx, 60, 30),
              "a high cutoff opens the filter graph", __LINE__);
        eos_patch_set(&g_pattern.part[0], EOS_P_CUTOFF, 100);
        _draw(EOS_SCREEN_PARAM);
        check(!eos_gfx_get(&g_gfx, 60, 30),
              "a low cutoff closes the filter graph", __LINE__);

        eos_patch_set(&g_pattern.part[0], EOS_P_CUTOFF, 512);
        eos_patch_set(&g_pattern.part[0], EOS_P_RESONANCE, 0);
        _draw(EOS_SCREEN_PARAM);
        check(!eos_gfx_get(&g_gfx, 64, 26),
              "no resonance leaves the knee flat", __LINE__);
        eos_patch_set(&g_pattern.part[0], EOS_P_RESONANCE, EOS_PARAM_MAX);
        _draw(EOS_SCREEN_PARAM);
        check(eos_gfx_get(&g_gfx, 64, 26),
              "resonance raises the knee", __LINE__);

        g_ui.part_page = EOS_PAGE_ENVELOPES;
        eos_patch_set(&g_pattern.part[0], EOS_P_AMP_ATTACK, EOS_PARAM_MAX);
        eos_patch_set(&g_pattern.part[0], EOS_P_AMP_SUSTAIN, 0);
        _draw(EOS_SCREEN_PARAM);
        check(eos_gfx_get(&g_gfx, 31, 26),
              "a long attack reaches the envelope peak", __LINE__);
        eos_patch_set(&g_pattern.part[0], EOS_P_AMP_ATTACK, 0);
        _draw(EOS_SCREEN_PARAM);
        check(!eos_gfx_get(&g_gfx, 30, 26),
              "a short attack leaves the peak early", __LINE__);

        g_ui.part_page = EOS_PAGE_OSC1;
        eos_patch_set(&g_pattern.part[0], EOS_P_OSC1_TYPE, EOS_OSC_FM);
        _draw(EOS_SCREEN_PARAM);
        check(eos_gfx_get(&g_gfx, 1, 26),
              "a square oscillator reaches the top", __LINE__);
        eos_patch_set(&g_pattern.part[0], EOS_P_OSC1_TYPE, EOS_OSC_ANALOG);
        _draw(EOS_SCREEN_PARAM);
        check(!eos_gfx_get(&g_gfx, 1, 26),
              "a triangle oscillator starts low", __LINE__);

        g_ui.part_page = EOS_PAGE_MOD;
        g_pattern.part[0].mod.slot[0].source = EOS_SRC_LFO1;
        g_pattern.part[0].mod.slot[0].dest = EOS_P_CUTOFF;
        _draw(EOS_SCREEN_PARAM);
        check(eos_gfx_get(&g_gfx, 7, 27),
              "a matrix route draws a line", __LINE__);
        g_pattern.part[0].mod.slot[0].source = EOS_SRC_NONE;
        _draw(EOS_SCREEN_PARAM);
        check(!eos_gfx_get(&g_gfx, 7, 27),
              "an empty matrix slot draws nothing", __LINE__);

        g_ui.part_page = EOS_PAGE_SAMPLER;
        eos_patch_set(&g_pattern.part[0], EOS_P_SAMPLE_START, 0);
        eos_patch_set(&g_pattern.part[0], EOS_P_SAMPLE_END, EOS_PARAM_MAX);
        _draw(EOS_SCREEN_PARAM);
        check(eos_gfx_get(&g_gfx, 20, 41),
              "the sample graph covers the sample", __LINE__);
        eos_patch_set(&g_pattern.part[0], EOS_P_SAMPLE_START, 900);
        _draw(EOS_SCREEN_PARAM);
        check(!eos_gfx_get(&g_gfx, 20, 41),
              "a late sample start leaves the head silent", __LINE__);

        g_ui.part_page = EOS_PAGE_SOUND;
        g_screen.focus = 0;
    }

    /* Every part parameter has one home in the six pages. */
    {
        uint16_t param;

        for (param = 0; param < EOS_PART_PARAM_COUNT; param++) {
            uint8_t homes = 0;
            uint8_t page;
            uint8_t knob;

            for (page = 0; page < EOS_PART_PAGES; page++) {
                for (knob = 0; knob < 11u; knob++) {
                    if (eos_ui_knob_param_for(page, knob) == param) {
                        homes++;
                    }
                }
            }

            if (param == EOS_P_AMP_LEVEL) {
                check(homes == EOS_PART_PAGES,
                      "the level is the fixed knob on every page", __LINE__);
            } else {
                check(homes == 1u, "every parameter has one home", __LINE__);
            }
        }
    }

    /* The pattern grid follows the occupancy, the selection and the dirty state. */
    {
        uint32_t clean;

        g_screen.slot = 1;
        g_ui.browse_page = 0;
        g_ui.browse_slot = 1;
        g_status.dirty = false;
        _draw(EOS_SCREEN_PATTERN);
        clean = _hash(&g_gfx);

        g_status.dirty = true;
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != clean,
              "the dirty state changes the pattern detail", __LINE__);

        g_status.dirty = false;
        g_status.bank_map[0] = 0x20u; /* only slot 5 */
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != clean,
              "the occupancy changes the pattern grid", __LINE__);

        g_status.bank_map[0] = 0x25u;
        g_status.bank_map_valid = false;
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != clean,
              "an unknown bank has no occupancy marks", __LINE__);
        g_status.bank_map_valid = true;

        g_ui.browse_page = 1;
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != clean,
              "the bank letter changes with the page", __LINE__);
        g_ui.browse_page = 0;
        g_screen.slot = 0;
    }

    /* The sample screen shows a real registry entry, not a fixed waveform. */
    {
        int16_t pcm[256];
        uint32_t loaded_hash;
        uint32_t wave_hash;
        uint16_t i;

        for (i = 0; i < 256u; i++) {
            pcm[i] = (int16_t)(((i & 1u) != 0u) ? 20000 : -20000);
        }

        g_screen.sample_valid = true;
        g_screen.sample_rate = 48000u;
        g_screen.sample_frames = 24000u;
        g_screen.sample_loop_start = 100u;
        g_screen.sample_loop_end = 20000u;
        g_screen.sample_channels = 1u;
        g_screen.sample_root = 48u;
        g_screen.sample_pcm = NULL;
        g_screen.sample_editable = true;
        g_screen.sample_start = 0u;
        g_screen.sample_end = EOS_PARAM_MAX;
        g_screen.sample_loop = 1u;
        g_screen.sample_tune = 512u;
        _draw(EOS_SCREEN_SAMPLE);
        loaded_hash = _hash(&g_gfx);

        g_screen.sample_pcm = pcm;
        g_screen.sample_frames = 256u;
        _draw(EOS_SCREEN_SAMPLE);
        wave_hash = _hash(&g_gfx);
        check(wave_hash != loaded_hash,
              "sample PCM draws a waveform", __LINE__);

        g_screen.sample_editable = false;
        _draw(EOS_SCREEN_SAMPLE);
        check(_hash(&g_gfx) != wave_hash,
              "an unassigned sample asks for assignment", __LINE__);

        g_screen.sample_valid = false;
        g_screen.sample_pcm = NULL;
        _draw(EOS_SCREEN_SAMPLE);
        check(_hash(&g_gfx) != loaded_hash,
              "a loaded sample changes the sample screen", __LINE__);
    }

    /* The step detail selects one field and shows the step's lock count. */
    {
        uint32_t first;

        g_screen.step = 4;
        g_screen.focus = 0;
        g_ui.lock_focus = false;
        _draw(EOS_SCREEN_STEP);
        first = _hash(&g_gfx);

        g_screen.focus = 7;
        _draw(EOS_SCREEN_STEP);
        check(_hash(&g_gfx) != first,
              "the selected field changes the detail", __LINE__);

        g_screen.focus = 0;
        g_pattern.pattern[0].steps[4].lock_count = 1;
        _draw(EOS_SCREEN_STEP);
        check(_hash(&g_gfx) != first,
              "the lock count changes the detail", __LINE__);

        g_pattern.pattern[0].steps[4].lock_count = 0;
        g_pattern.pattern[0].steps[4].note = EOS_DSP_NO_NOTE;
        _draw(EOS_SCREEN_STEP);
        check(_hash(&g_gfx) != first,
              "an OFF note changes the detail", __LINE__);

        g_pattern.pattern[0].steps[4].note = 60;
        g_screen.step = 0;
    }

    /* A knob overlay names the target and clears on its timer. */
    eos_screen_overlay(&g_screen, "P2 OSC1 SHAPE", 511, 1023);
    check(g_screen.overlay, "the knob overlay opens", __LINE__);
    check(strcmp(g_screen.overlay_title, "P2 OSC1 SHAPE") == 0,
          "the overlay names the target", __LINE__);
    check(g_screen.overlay_value == 511, "the overlay keeps the value",
          __LINE__);
    _draw(EOS_SCREEN_HOME);
    overlay_hash = _hash(&g_gfx);
    eos_screen_overlay(&g_screen, "P2 OSC1 SHAPE", 1023, 1023);
    check(g_screen.overlay_value == 1023,
          "the overlay keeps the top value", __LINE__);
    _draw(EOS_SCREEN_HOME);
    check(_hash(&g_gfx) != overlay_hash,
          "the top value changes the overlay", __LINE__);
    eos_screen_tick(&g_screen, 1500u);
    check(!g_screen.overlay, "the knob overlay times out", __LINE__);

    /* The dialog and toast sit over the screen. */
    _draw(EOS_SCREEN_HOME);
    eos_screen_dialog(&g_screen, "OVERWRITE PATTERN", "SLOT A05 IS USED");
    eos_screen_draw(&g_screen, &g_pattern, &g_ui, &g_status, &g_gfx);
    check(_hash(&g_gfx) == g_dialog_hash,
          "the dialog matches its 128 by 64 reference", __LINE__);
    check(eos_gfx_get(&g_gfx, 8, 12), "the dialog has a border", __LINE__);
    check(eos_gfx_get(&g_gfx, 9, 13), "the dialog title bar is inverted",
          __LINE__);
    eos_screen_toast(&g_screen, "SAVED");
    eos_screen_draw(&g_screen, &g_pattern, &g_ui, &g_status, &g_gfx);
    check(_hash(&g_gfx) == g_toast_hash,
          "the toast matches its 128 by 64 reference", __LINE__);
    check(eos_gfx_get(&g_gfx, 8, 44), "the toast has a bar", __LINE__);
    eos_screen_tick(&g_screen, 1500u);
    check(!g_screen.toast, "the toast expires", __LINE__);
    eos_screen_toast(&g_screen, "SAVE FAILED");
    check(strcmp(g_screen.toast_text, "SAVE FAILED") == 0,
          "a panel error has exact text", __LINE__);
    eos_screen_toast(&g_screen, NULL);
    eos_screen_dialog(&g_screen, "SAVE FAILED", "SLOT UNCHANGED");
    check(strcmp(g_screen.dialog_title[g_screen.dialog_depth - 1],
                 "SAVE FAILED") == 0,
          "a save error names the failure", __LINE__);
    check(strcmp(g_screen.dialog_body[g_screen.dialog_depth - 1],
                 "SLOT UNCHANGED") == 0,
          "a save error says the slot is unchanged", __LINE__);
    (void)eos_screen_dialog_answer(&g_screen, true);
    eos_screen_draw(&g_screen, &g_pattern, &g_ui, &g_status, &g_gfx);
    check(_hash(&g_gfx) == g_dialog_hash,
          "the expired toast leaves the dialog", __LINE__);

    /* Every parameter and utility page draws a different screen. */
    {
        uint32_t previous = 0;
        uint8_t page;

        g_screen.dialog_open = false;
        g_screen.toast = false;

        for (page = 0; page < EOS_PART_PAGES; page++) {
            g_ui.part_page = page;
            _draw(EOS_SCREEN_PARAM);
            check(_hash(&g_gfx) != previous,
                  "each parameter page draws a new screen", __LINE__);
            previous = _hash(&g_gfx);
        }

        for (page = 0; page < 6u; page++) {
            g_screen.system_page = page;
            _draw(EOS_SCREEN_SYSTEM);
            check(_hash(&g_gfx) != previous,
                  "each utility page draws a new screen", __LINE__);
            previous = _hash(&g_gfx);
        }

        /* The project page reads its slot, so a pad changes the drawing. */
        g_screen.overlay = false;
        g_screen.overlay_ms = 0u;
        g_screen.dialog_open = false;
        g_screen.dialog_depth = 0u;
        g_screen.system_page = 5u;
        g_screen.project = 0u;
        _draw(EOS_SCREEN_SYSTEM);
        {
            uint32_t first = _hash(&g_gfx);

            g_screen.project = 1u;
            _draw(EOS_SCREEN_SYSTEM);
            check(_hash(&g_gfx) != first,
                  "the project page shows the selected slot", __LINE__);
        }
        g_screen.project = 0u;

        g_ui.part_page = EOS_PAGE_SOUND;
        g_screen.system_page = 0;
    }

    /* The song list and editor follow the live song and card map. */
    {
        uint32_t list_hash;
        uint32_t editor_hash;

        g_screen.dialog_open = false;
        g_screen.toast = false;
        g_screen.overlay = false;
        g_ui.browse_songs = true;
        g_screen.slot = 0;
        g_screen.song = 0;
        g_status.song = &g_song;
        g_status.song_map[0] = 0x05u;
        g_status.song_map_valid = true;
        _draw(EOS_SCREEN_PATTERN);
        list_hash = _hash(&g_gfx);

        g_status.song_map[0] = 0x01u;
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != list_hash,
              "the song list follows the card map", __LINE__);

        g_status.song_map[0] = 0x05u;
        g_screen.slot = 1;
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != list_hash,
              "the song list follows the selected slot", __LINE__);

        g_screen.slot = 0;
        g_song.length = 2;
        _draw(EOS_SCREEN_PATTERN);
        list_hash = _hash(&g_gfx);
        g_song.length = 3;
        _draw(EOS_SCREEN_PATTERN);
        check(_hash(&g_gfx) != list_hash,
              "the song list follows the live length", __LINE__);

        g_song.length = 2;
        g_screen.kind = EOS_SCREEN_SONG;
        g_screen.song = 0;
        g_screen.entry = 0;
        _draw(EOS_SCREEN_SONG);
        editor_hash = _hash(&g_gfx);
        g_song.entry[0].repeats = 3;
        _draw(EOS_SCREEN_SONG);
        check(_hash(&g_gfx) != editor_hash,
              "the song editor follows the live entry", __LINE__);

        g_song.entry[0].repeats = 1;
        g_ui.browse_songs = false;
    }

    /* The project page follows the loaded project, and says when it is empty. */
    {
        uint32_t loaded_hash;
        uint32_t other_hash;

        g_screen.kind = EOS_SCREEN_SYSTEM;
        g_screen.system_page = 5u;
        g_screen.project = 2u;
        g_status.project = &g_project;
        g_status.project_loaded = true;
        g_status.project_slot = 2u;
        _draw(EOS_SCREEN_SYSTEM);
        loaded_hash = _hash(&g_gfx);

        g_project.bpm = 140;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != loaded_hash,
              "the project page follows the live tempo", __LINE__);

        g_project.bpm = 128;
        g_status.project = NULL;
        g_status.project_loaded = false;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != loaded_hash,
              "the project page shows the empty state", __LINE__);

        g_status.project = &g_project;
        g_status.project_loaded = true;
        g_status.project_slot = 2u;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) == loaded_hash,
              "the loaded slot shows the project again", __LINE__);

        g_screen.project = 3u;
        _draw(EOS_SCREEN_SYSTEM);
        other_hash = _hash(&g_gfx);
        check(other_hash != loaded_hash,
              "a different project slot shows empty", __LINE__);

        g_status.project = NULL;
        g_status.project_loaded = false;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) == other_hash,
              "the different slot matches the empty state", __LINE__);

        g_status.project = &g_project;
        g_status.project_loaded = true;
        g_status.project_slot = 2u;
        g_screen.project = 2u;
    }

    /* The utility page shows live swing, card and version values. */
    {
        uint32_t system_hash;

        g_screen.kind = EOS_SCREEN_SYSTEM;
        g_screen.system_page = 0u;
        g_status.swing = 0u;
        g_status.card_ready = true;
        g_status.version = 3u;
        _draw(EOS_SCREEN_SYSTEM);
        system_hash = _hash(&g_gfx);

        g_status.swing = 7u;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != system_hash,
              "the system page follows swing", __LINE__);

        g_status.swing = 0u;
        g_status.card_ready = false;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != system_hash,
              "the system page follows the card state", __LINE__);

        g_status.card_ready = true;
        g_status.version = 4u;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != system_hash,
              "the system page shows the version", __LINE__);

        g_status.version = 3u;
        g_screen.system_page = 0u;
    }

    /* The MIDI page shows the live clock source and send switch. */
    {
        uint32_t midi_hash;

        g_screen.kind = EOS_SCREEN_SYSTEM;
        g_screen.system_page = 1u;
        g_status.clock_external = false;
        g_status.clock_send = false;
        _draw(EOS_SCREEN_SYSTEM);
        midi_hash = _hash(&g_gfx);

        g_status.clock_external = true;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != midi_hash,
              "the MIDI page shows the clock source", __LINE__);

        g_status.clock_external = false;
        g_status.clock_send = true;
        _draw(EOS_SCREEN_SYSTEM);
        check(_hash(&g_gfx) != midi_hash,
              "the MIDI page shows clock send", __LINE__);

        g_status.clock_send = false;
        g_screen.system_page = 0u;
    }

    /* The data the engine uses reaches the drawing. */
    _draw(EOS_SCREEN_HOME);
    check(eos_gfx_get(&g_gfx, 127, 0), "the home header is drawn", __LINE__);
    check(eos_gfx_get(&g_gfx, 127, 63), "the home footer is drawn", __LINE__);
}

/*----- Static function implementations ------------------------------*/

static uint32_t _hash(const t_eos_gfx *gfx) {

    uint32_t hash = 2166136261u;
    uint16_t i;

    for (i = 0; i < sizeof(gfx->bits); i++) {
        hash ^= ((const uint8_t *)gfx->bits)[i];
        hash *= 16777619u;
    }

    return hash;
}

static void _setup(void) {

    eos_patch_defaults(&g_pattern);
    eos_ui_init(&g_ui);
    eos_screen_init(&g_screen);

    g_ui.part = 0;
    g_ui.page = 0;
    g_ui.scene = 0;
    g_ui.part_page = EOS_PAGE_SOUND;
    g_ui.browse_page = 0;
    g_ui.browse_slot = 0;

    strcpy(g_pattern.part[0].name, "KICK");
    strcpy(g_pattern.name, "KICK LOOP");
    g_pattern.bpm = 120;
    g_pattern.swing = 0;
    g_pattern.pattern[0].length = 16;
    g_pattern.pattern[0].steps[0].flags = EOS_STEP_ACTIVE;
    g_pattern.pattern[0].steps[0].note = 60;
    g_pattern.pattern[0].steps[0].vel = 100;
    g_pattern.pattern[0].steps[0].gate = 50;
    g_pattern.pattern[0].steps[0].prob = EOS_PROB_ALWAYS;
    g_pattern.pattern[0].steps[0].ratchet = 1;
    eos_song_init(&g_song);
    g_song.length = 2;
    g_song.entry[0].pattern = 0;
    g_song.entry[0].bars = 4;
    g_song.entry[1].pattern = 4;
    g_song.entry[1].bars = 2;

    eos_project_init(&g_project);
    strcpy(g_project.name, "LIVE SET");
    g_project.bpm = 128;
    g_project.root = 2;
    g_project.scale = 1;
    g_project.pattern_count = 3;
    g_project.song_count = 2;
    g_project.sample_count = 4;

    g_status.bpm = 120;
    g_status.scene = 0;
    g_status.part = 0;
    g_status.bar = 0;
    g_status.step = 0;
    g_status.playing = true;
    g_status.recording = false;
    g_status.dirty = false;
    g_status.swing = 0;
    g_status.card_ready = true;
    g_status.version = 3;
    g_status.project = NULL;
    g_status.project_loaded = false;
    g_status.project_slot = 0u;
    g_status.bank_map[0] = 0x25u; /* slots 0, 2 and 5 */
    g_status.bank_map_valid = true;
    g_status.song = &g_song;
}

static void _draw(uint8_t kind) {

    g_screen.kind = kind;
    eos_screen_draw(&g_screen, &g_pattern, &g_ui, &g_status, &g_gfx);
}

/*----- End of file --------------------------------------------------*/
