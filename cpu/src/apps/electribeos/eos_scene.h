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
 * @file    eos_scene.h
 *
 * @brief   Mute and solo scenes with real time crossfade.
 *
 * A scene is a snapshot of the part mute/solo state plus per part trim. The
 * pads select scenes; switching one ramps the part gains instead of cutting
 * them, so mutes can be performed rather than programmed.
 */

#ifndef EOS_SCENE_H
#define EOS_SCENE_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_proto.h"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint16_t mute; ///< Bit set = part muted.
    uint16_t solo; ///< Bit set = part soloed.
    uint8_t trim[EOS_PART_COUNT];
    char name[EOS_SCENE_NAME_LEN];
} t_eos_scene;

typedef struct {
    t_eos_scene *scene;
    uint8_t active;
    uint8_t target;
    uint16_t fade_ms;
    uint16_t elapsed_ms;
    uint8_t edit;
} t_eos_scene_ctx;

/*----- Extern function prototypes -----------------------------------*/

void eos_scene_init(t_eos_scene_ctx *ctx, t_eos_scene *scenes);
void eos_scene_defaults(t_eos_scene *scene, uint8_t index);

void eos_scene_select(t_eos_scene_ctx *ctx, uint8_t index, uint16_t fade_ms);
void eos_scene_tick(t_eos_scene_ctx *ctx, uint16_t ms);

bool eos_scene_fading(const t_eos_scene_ctx *ctx);
bool eos_scene_part_audible(const t_eos_scene *scene, uint8_t part);
uint8_t eos_scene_gain(const t_eos_scene_ctx *ctx, uint8_t part);
uint16_t eos_scene_gate_mask(const t_eos_scene_ctx *ctx);

/** Linear level between two scene gains, t = 0..255. */
uint8_t eos_scene_mix_gain(uint8_t from, uint8_t to, uint8_t t);

void eos_scene_toggle_mute(t_eos_scene *scene, uint8_t part);
void eos_scene_toggle_solo(t_eos_scene *scene, uint8_t part);
void eos_scene_clear(t_eos_scene *scene);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SCENE_H */
