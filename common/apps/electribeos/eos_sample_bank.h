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
 * @file    eos_sample_bank.h
 *
 * @brief   Sample slots and interpolated playback.
 *
 * The bank only describes where a sample lives; the PCM pointer is set by
 * whoever owns the memory, which on the DSP is a plain address in SDRAM and
 * in the tests is a buffer. That keeps the read path hardware free.
 */

#ifndef EOS_SAMPLE_BANK_H
#define EOS_SAMPLE_BANK_H

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

#define EOS_SAMPLE_BANK_SLOTS 64

/** Fraction bits under the frame index of a play head. */
#define EOS_SAMPLE_FRAC_BITS 16u
#define EOS_SAMPLE_FRAC_ONE (1u << EOS_SAMPLE_FRAC_BITS)

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    const int16_t *pcm; ///< Interleaved 16 bit frames.
    uint32_t frames;
    uint32_t rate;
    uint32_t loop_start;
    uint32_t loop_end;
    uint8_t channels; ///< 1 or 2.
    uint8_t root;
    bool used;
} t_eos_sample_slot;

typedef struct {
    t_eos_sample_slot slot[EOS_SAMPLE_BANK_SLOTS];
    uint32_t epoch;    ///< Bumped whenever a slot changes.
    uint32_t rejected; ///< Registry entries refused since the last init.
} t_eos_sample_bank;

/**
 * @brief   A play head with the read's invariants already worked out.
 *
 * Everything that does not change while a note sounds is decided once, in
 * eos_sample_bank_prepare: which frames are in the play range, whether it
 * wraps, where the PCM is and how far one output frame moves the head. What
 * is left per frame is a load, an interpolate and an add.
 */
typedef struct {
    const int16_t *pcm; ///< First frame of the channel.
    uint64_t pos;       ///< Play head, 16.16 frames.
    uint64_t inc;       ///< Frames per output frame, 16.16.
    uint64_t start;     ///< Play range start, 16.16 frames.
    uint64_t end;       ///< Play range end, 16.16 frames.
    uint64_t span;      ///< end - start: the wrap distance, never zero.
    uint32_t frames;
    uint32_t stride;  ///< Frames to the next sample: the channel count.
    uint8_t looped;   ///< Wrap at the end instead of stopping there.
    uint8_t ready;    ///< A sample was there when the head was prepared.
} t_eos_sample_head;

/*----- Extern function prototypes -----------------------------------*/

void eos_sample_bank_init(t_eos_sample_bank *bank);

bool eos_sample_bank_set(t_eos_sample_bank *bank, uint8_t slot,
                         const int16_t *pcm, uint32_t frames, uint32_t rate,
                         uint32_t loop_start, uint32_t loop_end,
                         uint8_t channels, uint8_t root);

void eos_sample_bank_clear(t_eos_sample_bank *bank, uint8_t slot);

bool eos_sample_bank_used(const t_eos_sample_bank *bank, uint8_t slot);

/** Linear interpolation, looping inside the loop points when asked. */
float eos_sample_bank_read(const t_eos_sample_bank *bank, uint8_t slot,
                           uint8_t channel, float position, bool looped);

/**
 * @brief   Read with a play range chosen by the voice, not by the slot.
 *
 * Start and end trim the sample; when `looped` is set, position wraps in
 * that range instead of the slot's own loop points.
 */
float eos_sample_bank_read_range(const t_eos_sample_bank *bank, uint8_t slot,
                                 uint8_t channel, float position,
                                 uint32_t start, uint32_t end, bool looped);

/**
 * @brief   Read at a play head in 16.16 frames.
 *
 * The head is a frame index with EOS_SAMPLE_FRAC_BITS fraction bits under
 * it, and the interpolation is integer: a voice that plays a sample does one
 * of these per frame, and on a core with no FPU a float position costs a
 * library call for every conversion, multiply and add. The index sits above
 * the fraction in a 64 bit word rather than a 32 bit one, because 16.16 in 32
 * bits would cap a sample at 65535 frames, a second and a third at 48 kHz.
 */
float eos_sample_bank_read_fixed(const t_eos_sample_bank *bank, uint8_t slot,
                                 uint8_t channel, uint64_t position,
                                 uint32_t start, uint32_t end, bool looped);

/**
 * @brief   Work out a play head's invariants, once per note.
 *
 * The range is clamped to the sample, the channel to the ones it has, and
 * the wrap distance is computed here rather than every frame.
 *
 * A zero `end` means the end of the sample, which is what the float entry
 * points have always done, and a range with no frames in it - start at or
 * past the end - is refused the same way: every entry point is silent for it
 * rather than one reading below the start and the other returning nothing.
 * At the last frame of a looped range, the interpolation partner is the
 * range's first frame, even when the sample continues past the range end. A
 * one-shot range uses the sample's next frame when one exists, or the current
 * frame at the end of the sample.
 *
 * A head made from a bank that is rebuilt by a later registry update stops
 * rather than reading the frames the CPU has taken back. That test is the bank's epoch, and it is bank wide: editing
 * one slot stops every voice that is playing a sample, not only the ones
 * playing that slot.
 *
 * @return  true if a sample was there to prepare from.
 */
bool eos_sample_bank_prepare(const t_eos_sample_bank *bank, uint8_t slot,
                             uint8_t channel, uint32_t start, uint32_t end,
                             uint64_t position, uint64_t step, bool looped,
                             t_eos_sample_head *head);

/**
 * @brief   The per frame path: interpolate at the head, then advance it.
 *
 * @return  The frame, scaled to 1.0, or 0 once a one shot has run out.
 */
float eos_sample_head_next(t_eos_sample_head *head);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SAMPLE_BANK_H */
