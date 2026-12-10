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
 * @file    eos_pattern.h
 *
 * @brief   The pattern the DSP walks: 128 steps per part, shared memory.
 *
 * This is the compact, hardware facing half of the project data model. The
 * editor's richer pattern (parameter locks, scene names, chains) lives on
 * the CPU; the DSP only needs to know what to trigger, when, and how long.
 *
 * The struct is packed and word aligned because it crosses the EMIFA /
 * HostDMA boundary: both CPUs must agree byte for byte.
 */

#ifndef EOS_PATTERN_H
#define EOS_PATTERN_H

#include <stdint.h>

#include "eos_mod.h"
#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_DSP_NO_NOTE 255

/* Step flags deliberately share their bit values with the editor's
 * EOS_STEP_* constants in eos_seq.h. */
#define EOS_DSP_STEP_ACTIVE 0x01
#define EOS_DSP_STEP_TIE 0x02
#define EOS_DSP_STEP_SLIDE 0x04
#define EOS_DSP_STEP_FILL 0x08
#define EOS_DSP_STEP_MUTED 0x10

#define EOS_ACK_MAGIC 0x454f5331u ///< "EOS1"

#define EOS_TEMPO_MIN_MILLI 20000u
#define EOS_TEMPO_MAX_MILLI 300000u
#define EOS_TEMPO_DEFAULT_MILLI 120000u

/** How a part walks its steps. Shared by the editor and the playhead. */
enum eos_play_mode {
    EOS_PLAY_FORWARD = 0,
    EOS_PLAY_REVERSE,
    EOS_PLAY_PINGPONG,
    EOS_PLAY_RANDOM,
    EOS_PLAY_MODE_COUNT
};

/*----- Typedefs -----------------------------------------------------*/

typedef struct __attribute__((packed)) {
    uint8_t gate;    ///< 0..255, fraction of the step to hold.
    uint8_t note;    ///< 0..127, EOS_DSP_NO_NOTE for a rest.
    uint8_t vel;     ///< 1..127.
    uint8_t flags;   ///< EOS_DSP_STEP_*.
    uint8_t ratchet; ///< 1..4 triggers per step.
    int8_t micro;    ///< -24..24 ticks of 1/24 step.
    uint8_t prob;    ///< 0..127, chance the step plays.
    uint8_t pad;     ///< Keeps the record 8 bytes.
} t_eos_dsp_step;

typedef struct __attribute__((packed)) {
    uint8_t length;    ///< 1..EOS_MAX_STEPS, per part.
    uint8_t play_mode; ///< EOS_PLAY_*, shared with the editor.
    uint8_t shuffle;   ///< 0..127 per part swing.
    uint8_t flags;
    t_eos_dsp_step steps[EOS_MAX_STEPS];
} t_eos_dsp_part;

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t seq;         ///< Publish sequence, written last.
    uint32_t tempo_milli; ///< BPM * 1000.
    uint16_t gate_mask;   ///< Bit clear = part muted by the active scene.
    uint8_t swing;        ///< 0..100 global swing.
    uint8_t fill;         ///< Fill armed, for EOS_DSP_STEP_FILL.
    uint8_t reserved[4];
    t_eos_dsp_part parts[EOS_PART_COUNT];
} t_eos_dsp_pattern;

/** Written by the CPU; a scene change fades through gain[]. */
typedef struct __attribute__((packed, aligned(4))) {
    uint32_t seq;      ///< Bumped on every gain update.
    uint8_t gain[EOS_PART_COUNT]; ///< 0..255 per part level.
} t_eos_gain_publish;

typedef struct __attribute__((packed)) {
    uint32_t idx;
    uint32_t seq;
} t_eos_pattern_ack;

typedef struct __attribute__((packed, aligned(4))) {
    t_eos_dsp_pattern pattern[2]; ///< Double buffered handoff.
    t_eos_pattern_ack ack;
} t_eos_pattern_ipc;

#define EOS_LOCK_RING 64
#define EOS_LIVE_RING 32

/** One key press or release from the pads, played immediately. */
typedef struct __attribute__((packed)) {
    uint8_t part;
    uint8_t note;
    uint8_t vel;
    uint8_t on; ///< 1 = note on, 0 = note off.
} t_eos_live_entry;

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t producer;
    uint32_t consumer;
    t_eos_live_entry entry[EOS_LIVE_RING];
} t_eos_live_ring;

/**
 * @brief   One parameter lock queued for an absolute step.
 *
 * The CPU writes entries one step ahead; the DSP applies them the sample
 * the step begins, so a lock never lands on the wrong step.
 */
typedef struct __attribute__((packed)) {
    uint32_t step;  ///< Absolute 16th step the value belongs to.
    uint8_t part;   ///< 0..15.
    uint8_t param;  ///< EOS_P_*.
    uint16_t value; ///< 0..EOS_PARAM_MAX.
} t_eos_lock_entry;

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t producer; ///< Written last by the CPU.
    uint32_t consumer; ///< Written last by the DSP.
    t_eos_lock_entry entry[EOS_LOCK_RING];
} t_eos_lock_ring;

/** Written by the DSP every buffer, read by the CPU for display and locks. */
typedef struct __attribute__((packed, aligned(4))) {
    uint32_t seq;      ///< Pattern sequence being played.
    uint32_t step;     ///< Absolute 16th step counter.
    uint32_t frames_per_step;
    uint32_t frames_to_next;
    uint32_t sample_rate;
    uint32_t playing;
    uint8_t part_step[EOS_PART_COUNT]; ///< Step index inside each part.
} t_eos_playhead_state;

/**
 * @brief   Live transport controls.
 *
 * Kept outside the pattern so muting a scene does not republish 16 KiB.
 */
typedef struct __attribute__((packed, aligned(4))) {
    uint16_t gate_mask;
    uint8_t fill;
    uint8_t modwheel;   ///< Performance mod wheel, 0..127.
    uint32_t tempo_milli;
    uint32_t control_seq;
    uint32_t seek_step;
    uint32_t seek_seq;   ///< Bumped to request a jump at the next boundary.
    uint8_t aftertouch;  ///< Performance aftertouch, 0..127.
    uint8_t playing;     ///< Transport requested by the CPU.
    uint8_t reserved[2];
} t_eos_control;

#define EOS_SAMPLE_REGISTRY_SLOTS 64

/**
 * @brief   One uploaded sample, as the DSP finds it.
 *
 * The CPU allocates inside the sample arena in DSP SDRAM, uploads the PCM
 * to `base`, then publishes the entry; the DSP rebuilds its bank whenever
 * the sequence changes.
 */
typedef struct __attribute__((packed)) {
    uint32_t offset; ///< Bytes into the sample arena.
    uint32_t frames;
    uint32_t rate;
    uint32_t loop_start;
    uint32_t loop_end;
    uint8_t channels;
    uint8_t root;
    uint8_t used;
    uint8_t reserved;
} t_eos_sample_entry;

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t seq;
    t_eos_sample_entry entry[EOS_SAMPLE_REGISTRY_SLOTS];
} t_eos_sample_registry;

/** The eight modulation slots of every part, as the DSP runs them. */
typedef struct __attribute__((packed, aligned(4))) {
    uint32_t seq;
    t_eos_mod_matrix part[EOS_PART_COUNT];
} t_eos_mod_publish;

/**
 * @brief   Static part and master parameters, published as one block.
 *
 * The SPI message path is optional; the engine's own knobs use this block so
 * a parameter edit cannot be lost when the link is busy. `seq` is written
 * last, and the DSP copies the block only when it changes.
 */
typedef struct __attribute__((packed, aligned(4))) {
    uint32_t seq;
    uint16_t part[EOS_PART_COUNT][EOS_PART_PARAM_COUNT];
    uint16_t master[EOS_MASTER_PARAM_COUNT];
} t_eos_param_publish;

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t magic;
    uint32_t version;
    t_eos_control control;
    uint32_t reserved;
    t_eos_pattern_ipc ipc;
    t_eos_lock_ring locks;
    t_eos_live_ring live;
    t_eos_sample_registry samples;
    t_eos_mod_publish mods;
    t_eos_gain_publish gain;
    t_eos_playhead_state playhead;
    t_eos_param_publish params;
} t_eos_shared;

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PATTERN_H */
