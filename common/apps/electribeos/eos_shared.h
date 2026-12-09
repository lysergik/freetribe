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
 * @file    eos_shared.h
 *
 * @brief   Where the CPU and the Blackfin find each other's data.
 *
 * The AM1802 maps external RAM at 0xC0000000, and the Blackfin's SDRAM is
 * the same memory window from 0x00000000. The block is placed 2 MiB in so
 * it can never overlap the DSP boot image, the HostDMA headers at 0x0 or
 * any other reserved area.
 */

#ifndef EOS_SHARED_H
#define EOS_SHARED_H

#include <stdint.h>

#include "eos_pattern.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SHARED_OFFSET 0x00200000u
#define EOS_SHARED_CPU_BASE (0xC0000000u + EOS_SHARED_OFFSET)
#define EOS_SHARED_DSP_BASE (EOS_SHARED_OFFSET)
/*
 * Bumped whenever the block below changes. The CPU and the DSP are built
 * separately, so a mismatch only shows up at runtime; the host suite pins
 * every size and offset against this number, so changing the layout without
 * bumping it fails the build rather than the hardware. Version 3 added the
 * shared parameter block and the transport request.
 */
#define EOS_SHARED_VERSION 3u

/* Sample PCM lives below the shared control block, in DSP SDRAM. */
#define EOS_SAMPLE_ARENA_OFFSET 0x01000000u
#define EOS_SAMPLE_ARENA_CPU_BASE (0xC0000000u + EOS_SAMPLE_ARENA_OFFSET)
#define EOS_SAMPLE_ARENA_DSP_BASE (EOS_SAMPLE_ARENA_OFFSET)
#define EOS_SAMPLE_ARENA_BYTES 0x00f00000u ///< 15 MiB of PCM.

/*----- Extern function prototypes -----------------------------------*/

static inline volatile t_eos_shared *eos_shared_cpu(void) {

    return (volatile t_eos_shared *)EOS_SHARED_CPU_BASE;
}

static inline volatile t_eos_shared *eos_shared_dsp(void) {

    return (volatile t_eos_shared *)EOS_SHARED_DSP_BASE;
}

/**
 * @brief   Pick the newest published pattern buffer.
 *
 * Mirrors the double buffer rule used by the kernel's caches: the
 * highest sequence number wins, ties keep the current buffer.
 */
static inline volatile t_eos_dsp_pattern *
eos_pattern_latest(volatile t_eos_pattern_ipc *ipc, uint32_t played_seq) {

    uint32_t seq0 = ipc->pattern[0].seq;
    uint32_t seq1 = ipc->pattern[1].seq;

    if ((seq0 > played_seq) && (seq0 >= seq1)) {
        return &ipc->pattern[0];
    }

    if (seq1 > played_seq) {
        return &ipc->pattern[1];
    }

    return 0;
}

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SHARED_H */
