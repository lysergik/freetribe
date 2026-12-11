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
 * @file    eos_project.h
 *
 * @brief   The project container: the slots and settings one set uses.
 *
 * A project is the list of patterns, songs and samples that belong to one
 * set, plus the tempo and key it starts in. Scenes live inside each pattern,
 * so a project that names the pattern names its scenes too. The referenced
 * files stay on the card; the project is the manifest that says which ones
 * are in the set and how to start.
 *
 * The file is a fixed layout with a CRC. It is not a shared-memory ABI, so
 * its version moves on its own: EOS_PROJECT_FORMAT_VERSION.
 */

#ifndef EOS_PROJECT_H
#define EOS_PROJECT_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"
#include "eos_sample_bank.h"

/*----- Macros -------------------------------------------------------*/

/** Project files the card can hold, PRJ_000.eosproj to PRJ_015.eosproj. */
#define EOS_PROJECT_SLOTS 16u

/** Slots one project can name. */
#define EOS_PROJECT_PATTERN_MAX EOS_PATTERN_SLOTS
#define EOS_PROJECT_SONG_MAX EOS_SONG_MAX
#define EOS_PROJECT_SAMPLE_MAX EOS_SAMPLE_BANK_SLOTS

/** Version of the file layout below. A layout change moves this number. */
#define EOS_PROJECT_FORMAT_VERSION 1u

/** Fixed payload size: name, tempo, root, scale, and the three lists. */
#define EOS_PROJECT_PAYLOAD_LEN 370u

/** Same range as EOS_SCALE_COUNT in the sequencer, kept here because the
 *  project is portable and must not include a CPU app header. */
#define EOS_PROJECT_SCALE_MAX 16u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    char name[EOS_PATTERN_NAME_LEN];
    uint16_t bpm;
    uint8_t root;   ///< Key root, 0..11.
    uint8_t scale;  ///< 0..EOS_PROJECT_SCALE_MAX-1.
    uint16_t pattern_count;
    uint8_t patterns[EOS_PROJECT_PATTERN_MAX];
    uint8_t song_count;
    uint8_t songs[EOS_PROJECT_SONG_MAX];
    uint8_t sample_count;
    uint8_t samples[EOS_PROJECT_SAMPLE_MAX];
} t_eos_project;

/*----- Extern function prototypes -----------------------------------*/

/** An empty project called PROJECT, 120 BPM, C and the first scale. */
void eos_project_init(t_eos_project *project);

/** Add a slot to a list. A duplicate is already in the set. False only for
 *  an out-of-range slot or a full list. */
bool eos_project_add_pattern(t_eos_project *project, uint8_t slot);
bool eos_project_add_song(t_eos_project *project, uint8_t slot);
bool eos_project_add_sample(t_eos_project *project, uint8_t slot);

/** True when the counts, slots, tempo, root, scale and name are usable. */
bool eos_project_valid(const t_eos_project *project);

/**
 * @brief   Write one project file.
 *
 * The callback receives the header, the payload and the CRC. Returns 0, -1
 * for bad arguments, or EOS_PATCH_E_INVALID for an invalid project.
 */
int eos_project_write(const t_eos_project *project, t_eos_write_fn write,
                      void *ctx);

/**
 * @brief   Read and validate one project file.
 *
 * `project` is reset on every error, so a bad file never half loads.
 * Returns 0, a negative format error, or EOS_PATCH_E_INVALID when the bytes
 * and CRC are good but a field is outside its range.
 */
int eos_project_read(t_eos_project *project, t_eos_read_fn read, void *ctx);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PROJECT_H */
