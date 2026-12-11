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
 * @file    eos_screen.h
 *
 * @brief   The screen stack and the drawings in the user manual.
 *
 * One focus stack owns the visible screen. EXIT always backs out, and a
 * dialog is an overlay that takes ENTER or EXIT. The drawings read the live
 * pattern and UI state, so a screen cannot show a second copy of the data.
 */

#ifndef EOS_SCREEN_H
#define EOS_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_gfx.h"
#include "eos_patch.h"
#include "eos_project.h"
#include "eos_song.h"
#include "eos_ui.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SCREEN_STACK_MAX 4
#define EOS_SCREEN_DIALOG_MAX 4
#define EOS_SCREEN_TITLE_LEN 24
#define EOS_SCREEN_BODY_LEN 32
#define EOS_SCREEN_TOAST_LEN 24
#define EOS_SCREEN_OVERLAY_LEN 16
#define EOS_SCREEN_PATTERN_MAP_BYTES 32u
#define EOS_SCREEN_SAMPLE_MAP_BYTES 8u
#define EOS_SONG_MAP_BYTES ((EOS_SONG_MAX + 7u) / 8u)

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
    EOS_SCREEN_HOME = 0,
    EOS_SCREEN_PARAM,
    EOS_SCREEN_STEPS,
    EOS_SCREEN_PATTERN,
    EOS_SCREEN_SONG,
    EOS_SCREEN_SAMPLE,
    EOS_SCREEN_SYSTEM,
    EOS_SCREEN_BOOT,
    EOS_SCREEN_STEP,
    EOS_SCREEN_SAMPLES,
    EOS_SCREEN_COUNT
} eos_screen_kind;

typedef struct {
    uint16_t bpm;
    uint8_t scene;
    uint8_t part;
    uint8_t bar;
    uint8_t step; ///< Playhead step within the page.
    bool playing;
    bool recording;
    bool dirty; ///< The live pattern has unsaved edits.
    uint8_t swing; ///< Live pattern swing.
    bool card_ready; ///< The card is mounted.
    uint16_t version; ///< Shared block version.
    const t_eos_project *project; ///< Loaded project, or NULL.
    bool project_loaded; ///< `project` is the live project.
    uint8_t project_slot; ///< Slot the loaded project came from.
    uint8_t bank_map[EOS_UI_BANK_MAP_BYTES]; ///< Storage occupancy.
    bool bank_map_valid; ///< `bank_map` was read from the medium.
    uint8_t song_map[EOS_SONG_MAP_BYTES]; ///< Song slot occupancy.
    bool song_map_valid; ///< `song_map` was read from the medium.
    const t_eos_song *song; ///< Chain source, or NULL.
    bool clock_external; ///< Live tempo follows MIDI clock.
    bool clock_send; ///< The internal clock is on the MIDI output.
} t_eos_screen_status;

typedef struct {
    uint8_t kind;
    uint8_t stack[EOS_SCREEN_STACK_MAX];
    uint8_t depth;
    uint8_t step;
    uint8_t slot;
    uint8_t sample_map[EOS_SCREEN_SAMPLE_MAP_BYTES];
    bool sample_map_valid;
    uint8_t song_map[EOS_SONG_MAP_BYTES];
    bool song_map_valid;
    bool sample_valid;
    uint32_t sample_frames;
    uint32_t sample_rate;
    uint32_t sample_loop_start;
    uint32_t sample_loop_end;
    uint8_t sample_channels;
    uint8_t sample_root;
    const int16_t *sample_pcm;
    bool sample_editable;
    uint16_t sample_start;
    uint16_t sample_end;
    uint16_t sample_loop;
    uint16_t sample_tune;
    uint8_t song;
    uint8_t entry;
    uint8_t project;
    uint8_t system_page;
    uint8_t focus;
    bool dialog_open;
    uint8_t dialog_depth;
    char dialog_title[EOS_SCREEN_DIALOG_MAX][EOS_SCREEN_TITLE_LEN];
    char dialog_body[EOS_SCREEN_DIALOG_MAX][EOS_SCREEN_BODY_LEN];
    bool toast;
    uint16_t toast_ms;
    char toast_text[EOS_SCREEN_TOAST_LEN];
    bool overlay;
    uint16_t overlay_ms;
    char overlay_title[EOS_SCREEN_OVERLAY_LEN];
    uint16_t overlay_value;
    uint16_t overlay_max;
    uint8_t held_button;
} t_eos_screen;

/*----- Extern function prototypes -----------------------------------*/

void eos_screen_init(t_eos_screen *screen);
void eos_screen_set_root(t_eos_screen *screen, uint8_t kind);
void eos_screen_open(t_eos_screen *screen, uint8_t kind);
bool eos_screen_back(t_eos_screen *screen);

void eos_screen_dialog(t_eos_screen *screen, const char *title,
                       const char *body);
bool eos_screen_dialog_answer(t_eos_screen *screen, bool yes);
void eos_screen_toast(t_eos_screen *screen, const char *text);

/** Show a parameter name, value and range for 1.5 seconds. */
void eos_screen_overlay(t_eos_screen *screen, const char *title,
                        uint16_t value, uint16_t max);

void eos_screen_tick(t_eos_screen *screen, uint16_t ms);

/** Write the fixed status row: S1 P01 120 PLAY B1. */
void eos_screen_status_line(const t_eos_screen_status *status, char *out,
                            uint8_t cap);

/** Write C0..G10 for note 0..127, or OFF above that. */
void eos_screen_note_name(uint8_t note, char *out);

/** Handle one button edge; a held button acts once. */
bool eos_screen_button(t_eos_screen *screen, uint8_t button, bool pressed);

void eos_screen_draw(const t_eos_screen *screen, const t_eos_pattern *pattern,
                     const t_eos_ui *ui, const t_eos_screen_status *status,
                     t_eos_gfx *gfx);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SCREEN_H */
