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
 * @file    eos_playhead.h
 *
 * @brief   The sample clock. Runs on the DSP, identical on a PC for tests.
 *
 * The playhead owns musical time: it walks 128 step patterns, applies per
 * part lengths, swing, micro timing, ratchets and probability, and calls
 * back with note triggers measured in frames. Nothing in here is hardware
 * specific, so the DSP module and the host tests run the same code.
 */

#ifndef EOS_PLAYHEAD_H
#define EOS_PLAYHEAD_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_pattern.h"

/*----- Macros -------------------------------------------------------*/

/*----- Typedefs -----------------------------------------------------*/

/**
 * @brief   Note trigger, in frames.
 *
 * @param   instance    0 for the first hit, higher for ratchet retriggers.
 * @param   instances   Total hits for this step.
 */
typedef void (*t_eos_playhead_cb)(void *ctx, uint8_t part, uint8_t step,
                                  uint8_t note, uint8_t vel, uint32_t gate_frames,
                                  uint8_t flags, uint8_t instance,
                                  uint8_t instances);

typedef struct {
    uint32_t sample_rate;

    uint32_t tempo_milli;
    uint32_t pending_tempo_milli;
    uint32_t frames_per_step;

    uint32_t frame_pos;
    uint32_t step;

    uint32_t seek_step;
    bool seek_pending;
    bool playing;
    bool begun;

    uint32_t rng;

    uint16_t gate_mask;
    uint8_t fill;

    uint32_t pattern_seq;
    const t_eos_dsp_pattern *pattern;
    const t_eos_dsp_pattern *pending_pattern;

    volatile t_eos_playhead_state *state;

    /* Per step scheduling state. */
    uint8_t instances[EOS_PART_COUNT];
    uint8_t fired[EOS_PART_COUNT];
    uint32_t due[EOS_PART_COUNT][EOS_RATCHET_MAX];
    uint32_t gate[EOS_PART_COUNT];
    uint8_t note[EOS_PART_COUNT];
    uint8_t vel[EOS_PART_COUNT];
    uint8_t flags[EOS_PART_COUNT];
    uint8_t step_index[EOS_PART_COUNT];
} t_eos_playhead;

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Step index a part plays at an absolute step.
 *
 * Shared with the CPU so locks land on the step a part really plays, for
 * every play mode including reverse, ping pong and random.
 */
uint8_t eos_playhead_step_index(uint32_t global_step, uint8_t length,
                                uint8_t mode, uint8_t part_index);

void eos_playhead_init(t_eos_playhead *playhead, uint32_t sample_rate);
void eos_playhead_set_tempo(t_eos_playhead *playhead, uint32_t tempo_milli);
void eos_playhead_play(t_eos_playhead *playhead);
void eos_playhead_stop(t_eos_playhead *playhead);

/**
 * @brief   Jump to a step at the next boundary.
 *
 * Never mid step: the remainder of the current step plays out, so audio
 * never restarts in the middle of a gate.
 */
void eos_playhead_seek(t_eos_playhead *playhead, uint32_t step);
void eos_playhead_set_gate_mask(t_eos_playhead *playhead, uint16_t mask);
void eos_playhead_set_fill(t_eos_playhead *playhead, bool fill);

/** Publish position into shared memory for the CPU's display and lock timing. */
void eos_playhead_set_state(t_eos_playhead *playhead,
                            volatile t_eos_playhead_state *state);

/**
 * @brief   Offer a freshly published pattern.
 *
 * Adopted at the next step boundary so a pattern never changes mid step.
 */
void eos_playhead_offer(t_eos_playhead *playhead,
                        const t_eos_dsp_pattern *pattern);

/**
 * @brief   Advance by a number of frames, firing triggers on the way.
 *
 * @return  Number of step boundaries crossed.
 */
uint32_t eos_playhead_advance(t_eos_playhead *playhead, uint32_t frames,
                              t_eos_playhead_cb callback, void *ctx);

uint32_t eos_playhead_frames_per_step(const t_eos_playhead *playhead);
uint32_t eos_playhead_step(const t_eos_playhead *playhead);
uint32_t eos_playhead_frames_to_next(const t_eos_playhead *playhead);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PLAYHEAD_H */
