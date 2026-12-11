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
 * @file    eos_ui.h
 *
 * @brief   Layer state machine: what the pads, bars and buttons mean.
 *
 * Kept free of hardware and drawing so the whole interaction model can be
 * tested: a pad press is a function of the layer, the shift state, the
 * page and the pattern, and nothing else.
 *
 * The workflow this implements is ELECTRIBEOS-CONTROLS.md.
 */

#ifndef EOS_UI_H
#define EOS_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_param.h"
#include "eos_patch.h"
#include "eos_proto.h"
#include "eos_song.h"

/*----- Macros -------------------------------------------------------*/

/* Panel indices, mirrored from the kernel's panel service (svc_panel.h). */
#define EOS_BTN_RECORD 0x00
#define EOS_BTN_STOP 0x01
#define EOS_BTN_PLAY 0x02
#define EOS_BTN_TAP 0x03
#define EOS_BTN_GATE_ARP 0x04
#define EOS_BTN_TOUCH_SCALE 0x05
#define EOS_BTN_MASTER_FX 0x06
#define EOS_BTN_MFX_HOLD 0x07
#define EOS_BTN_LEFT 0x08
#define EOS_BTN_ENTER 0x09
#define EOS_BTN_SHIFT 0x0a
#define EOS_BTN_PART_PREV 0x0b
#define EOS_BTN_RIGHT 0x0c
#define EOS_BTN_EXIT 0x0d
#define EOS_BTN_WRITE 0x0e
#define EOS_BTN_PART_NEXT 0x0f
#define EOS_BTN_PART_MUTE 0x10
#define EOS_BTN_PART_ERASE 0x11
#define EOS_BTN_LPF 0x12
#define EOS_BTN_TRIGGER 0x13
#define EOS_BTN_HPF 0x14
#define EOS_BTN_SEQUENCER 0x15
#define EOS_BTN_BPF 0x16
#define EOS_BTN_KEYBOARD 0x17
#define EOS_BTN_CHORD 0x18
#define EOS_BTN_STEP_JUMP 0x19
#define EOS_BTN_MFX_SEND 0x1a
#define EOS_BTN_PATTERN_SET 0x1b
#define EOS_BTN_BAR_0 0x1c
#define EOS_BTN_BAR_1 0x1d
#define EOS_BTN_BAR_2 0x1e
#define EOS_BTN_BAR_3 0x1f
#define EOS_BTN_AMP_EG 0x20
#define EOS_BTN_IFX_ON 0x21

#define EOS_BAR_COUNT 4
#define EOS_PAGE_COUNT 8
#define EOS_UI_NO_LED 0xff
#define EOS_PART_PAGES EOS_PARAM_PAGE_COUNT
#define EOS_KNOB_COUNT EOS_PARAM_KNOB_COUNT

/* Character pages the pads type a scene name from. */
#define EOS_NAME_PAGES 3

/* Knob page order. The last knob is always the part level. The numbers live
 * in the registry, so the page map and the screen shell share one source. */
#define EOS_PAGE_SOUND EOS_PARAM_PAGE_SOUND
#define EOS_PAGE_OSC1 EOS_PARAM_PAGE_OSC1
#define EOS_PAGE_OSC2 EOS_PARAM_PAGE_OSC2
#define EOS_PAGE_ENVELOPES EOS_PARAM_PAGE_ENVELOPES
#define EOS_PAGE_MOD EOS_PARAM_PAGE_MOD
#define EOS_PAGE_SAMPLER EOS_PARAM_PAGE_SAMPLER

/* 256 storage slots, one bit each. */
#define EOS_UI_BANK_MAP_BYTES 32

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
    EOS_LAYER_PERFORM = 0,
    EOS_LAYER_SEQUENCER,
    EOS_LAYER_PART,
    EOS_LAYER_PATTERN,
    EOS_LAYER_COUNT
} eos_layer;

typedef struct {
    uint8_t layer;
    uint8_t part;
    uint8_t page;         ///< 0..7, each page is 16 steps.
    uint8_t scene;        ///< 0..EOS_SCENE_COUNT-1.
    uint8_t browse_page;  ///< 0..15, each page is 16 storage slots.
    uint8_t browse_slot;  ///< 0..15 inside the page.
    bool browse_songs;    ///< The browser lists songs, not patterns.
    t_eos_song *chain;    ///< Song the browser chain edits, or NULL.
    uint8_t bank_map[EOS_UI_BANK_MAP_BYTES]; ///< Occupancy, one bit per slot.
    bool bank_map_valid; ///< `bank_map` was read from the medium.
    uint8_t sample_page;  ///< 0..3, each page is 16 sample slots.
    uint8_t sample_slot;  ///< 0..15 inside the sample page.
    uint8_t part_page;    ///< 0..EOS_PART_PAGES-1, knob target row.
    bool master_edit;     ///< The knobs edit the master effect.
    bool shift;
    bool recording;
    bool mute_armed;
    bool chord_latch; ///< Pads keep sounding after release.
    bool gate_arp;    ///< Held pads retrigger on each beat.
    bool fill_edit;   ///< Pads toggle the fill flag instead of the step.
    bool slide_edit;  ///< Pads toggle the slide flag instead of the step.
    bool lock_focus;  ///< A step is focused for parameter locks.
    uint8_t lock_step; ///< That step, 0..127.
    t_eos_lock lock_clip[EOS_STEP_LOCK_COUNT]; ///< Copied locks.
    uint8_t lock_clip_count;
    t_eos_part_patch part_clip; ///< Copied part.
    bool part_clip_valid;
    t_eos_scene scene_clip; ///< Copied scene.
    bool scene_clip_valid;
    uint16_t held;    ///< Bit per pad that is sounding.
    uint32_t tap_ms;      ///< Time of the last tap, milliseconds.
    uint16_t tap_sum_ms;  ///< Sum of the measured intervals.
    uint8_t tap_count;    ///< Taps in the current run, 0 = no run yet.
    bool name_edit;           ///< The pads type the scene name.
    uint8_t name_page;        ///< Character page, 0..EOS_NAME_PAGES-1.
    uint8_t name_pos;         ///< Characters typed so far.
    t_eos_scene name_backup;  ///< Scene as it was before renaming.
    bool pattern_name_edit;   ///< The pads type the live pattern name.
    char pattern_name_backup[EOS_PATTERN_NAME_LEN]; ///< Name before renaming.
    bool perform_mod;         ///< The first two knobs drive the performance controls.
    uint8_t modwheel;         ///< Performance mod wheel, 0..127.
    uint8_t aftertouch;       ///< Performance aftertouch, 0..127.
} t_eos_ui;

typedef struct {
    bool pad_red[EOS_PAD_COUNT];
    bool pad_blue[EOS_PAD_COUNT];
    bool bar_red[EOS_BAR_COUNT];
    bool bar_blue[EOS_BAR_COUNT];
    uint8_t layer_led; ///< Button whose LED shows the layer, or EOS_UI_NO_LED.
    bool touch_led; ///< TOUCH_SCALE is lit while the knobs are mod controls.
} t_eos_ui_leds;

/*----- Extern function prototypes -----------------------------------*/

void eos_ui_init(t_eos_ui *ui);

uint8_t eos_ui_step_of(const t_eos_ui *ui, uint8_t pad);
uint8_t eos_ui_slot_of(const t_eos_ui *ui);
uint8_t eos_ui_song_slot_of(const t_eos_ui *ui);
uint8_t eos_ui_sample_slot_of(const t_eos_ui *ui);
uint8_t eos_ui_note_of(uint8_t pad);
uint16_t eos_ui_knob_param(uint8_t knob);

/** Knob target for one of the part pages. */
uint16_t eos_ui_knob_param_for(uint8_t page, uint8_t knob);

bool eos_ui_button(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t index,
                   bool state);
bool eos_ui_pad(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t pad, bool state);

/**
 * @brief   Turn a pad press into a note event, honouring chord latch.
 *
 * @return  true when `note` and `on` describe an event to send.
 */
/**
 * @brief   Write a lock on the focused sequencer step instead of the part.
 *
 * @param[in,out] ui        Panel state.
 * @param[in,out] pattern   Pattern that holds the step.
 * @param[in]     knob      Physical knob, mapped to an EOS_P_* parameter.
 * @param[in]     value     Parameter value, 0..EOS_PARAM_MAX.
 * @return  true when the knob edited a lock, so the part stays untouched.
 */
bool eos_ui_lock_knob(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t knob,
                      uint16_t value);

/**
 * @brief   Edit the master effect with a knob.
 *
 * Only does anything while the master edit key is lit; knob 1..4 select
 * mix, A, B and C.
 */
bool eos_ui_master_knob(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t knob,
                        uint16_t value);

/**
 * @brief   A knob as a performance control while `perform_mod` is on.
 *
 * Knob 1 is the mod wheel and knob 2 is aftertouch. Panel knobs deliver
 * 0..255, which halves to the 0..127 the DSP expects.
 *
 * @return  true when the knob was a performance control, not a parameter.
 */
bool eos_ui_perform_knob(t_eos_ui *ui, uint8_t knob, uint8_t value);

/** Copy the selected part's parameters into the clipboard. */
bool eos_ui_copy_part(t_eos_ui *ui, const t_eos_pattern *pattern);

/** Paste the copied part parameters onto the selected part. */
bool eos_ui_paste_part(t_eos_ui *ui, t_eos_pattern *pattern);

/** Copy the selected scene's mutes, solos, trims and name. */
bool eos_ui_copy_scene(t_eos_ui *ui, const t_eos_pattern *pattern);

/** Paste the copied scene onto the selected scene. */
bool eos_ui_paste_scene(t_eos_ui *ui, t_eos_pattern *pattern);



/** Character the pad types on a name page, or 0 when there is none. */
char eos_ui_name_char(uint8_t page, uint8_t pad);

/**
 * @brief   Start renaming the selected scene.
 *
 * The scene is copied first, so cancelling puts the old name back. The live
 * name is emptied: the pads type the new one from the first character.
 */
bool eos_ui_name_begin(t_eos_ui *ui, t_eos_pattern *pattern);

/**
 * @brief   Leave the name editor.
 *
 * @param[in] keep  true keeps what was typed, false restores the old scene.
 */
bool eos_ui_name_finish(t_eos_ui *ui, t_eos_pattern *pattern, bool keep);

/** Type the pad's character at the end of the name. */
bool eos_ui_name_pad(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t pad);

/** Delete the last character of the name. */
bool eos_ui_name_backspace(t_eos_ui *ui, t_eos_pattern *pattern);

/** Step the character page while renaming. */
void eos_ui_name_cycle_page(t_eos_ui *ui, int8_t delta);

/** True while the scene or the pattern name editor is open. */
bool eos_ui_naming(const t_eos_ui *ui);

/** Start renaming the live pattern; the old name is kept for a cancel. */
bool eos_ui_pattern_name_begin(t_eos_ui *ui, t_eos_pattern *pattern);

/**
 * @brief   Leave the pattern name editor.
 *
 * @param[in] keep  true keeps what was typed, false restores the old name.
 * @return  true when the typed name was kept.
 */
bool eos_ui_pattern_name_finish(t_eos_ui *ui, t_eos_pattern *pattern,
                                bool keep);

/** Type the pad's character at the end of the pattern name. */
bool eos_ui_pattern_name_pad(t_eos_ui *ui, t_eos_pattern *pattern,
                             uint8_t pad);

/** Delete the last character of the pattern name. */
bool eos_ui_pattern_name_backspace(t_eos_ui *ui, t_eos_pattern *pattern);

/**
 * @brief   Tap tempo: feed one TAP press.
 *
 * Taps less than two seconds apart belong to the same run. The tempo is the
 * average of up to four intervals, so one sloppy tap does not throw it, and a
 * tap that arrives impossibly fast is ignored.
 *
 * @param[in,out] ui       Panel state, which remembers the taps.
 * @param[in]     now_ms   Milliseconds, from any monotonic source.
 * @return  The new BPM, or 0 when the press only started a run.
 */
uint16_t eos_ui_tap_tempo(t_eos_ui *ui, uint32_t now_ms);

/** Clear every lock on the focused sequencer step. */
bool eos_ui_clear_lock(t_eos_ui *ui, t_eos_pattern *pattern);

/** Copy the focused step's locks into the clipboard. */
bool eos_ui_lock_copy(t_eos_ui *ui, const t_eos_pattern *pattern);

/** Replace the focused step's locks with the clipboard. */
bool eos_ui_lock_paste(t_eos_ui *ui, t_eos_pattern *pattern);

bool eos_ui_key(t_eos_ui *ui, uint8_t pad, bool state, uint8_t *note,
                bool *on);

/**
 * @brief   Step a pad note lands on: the nearest step to the playhead.
 *
 * The playhead publishes the frames left in the current step. A press in
 * the first half writes the current step; a press in the second half writes
 * the next step. The result follows the part length and play mode.
 */
uint8_t eos_ui_record_step_index(const t_eos_ui *ui,
                                 const t_eos_pattern *pattern,
                                 uint32_t global_step,
                                 uint32_t frames_to_next,
                                 uint32_t frames_per_step);

/**
 * @brief   Write a pad note and velocity on one step.
 *
 * The step is unmuted, gets safe defaults for gate, probability and
 * ratchet, and keeps its locks.
 */
bool eos_ui_write_step(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t step,
                       uint8_t note, uint8_t vel);

/**
 * @brief   Edit one of the eight step detail fields.
 *
 * @param field  0 note, 1 velocity, 2 gate, 3 probability, 4 ratchet,
 *               5 micro timing, 6 tie, 7 fill.
 * @param value  Raw knob value, 0..255.
 *
 * The step keeps its locks and becomes the focused step. Note value 0 is
 * OFF; the rest of the note range is C0..G10.
 */
bool eos_ui_step_edit(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t step,
                      uint8_t field, uint8_t value);

/**
 * @brief   Record one pad press and return the step it wrote.
 *
 * KEYBOARD records only while the transport runs, at the nearest step.
 * SEQUENCER records the focused step while stopped, or the nearest step
 * while playing. The note is the pad's chromatic note and the velocity is
 * the pad velocity. Returns 0xff when nothing was written, or when RECORD
 * is off or the layer does not record.
 */
uint8_t eos_ui_record(t_eos_ui *ui, t_eos_pattern *pattern, uint8_t layer,
                      uint8_t pad, uint8_t vel, bool playing,
                      uint32_t global_step, uint32_t frames_to_next,
                      uint32_t frames_per_step);

void eos_ui_refresh_leds(const t_eos_ui *ui, const t_eos_pattern *pattern,
                         t_eos_ui_leds *leds);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_UI_H */
