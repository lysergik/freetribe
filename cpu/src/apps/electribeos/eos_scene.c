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
 * @file    eos_scene.c
 *
 * @brief   Scene mute, solo and crossfade.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_scene.h"

/*----- Extern function implementations ------------------------------*/

void eos_scene_init(t_eos_scene_ctx *ctx, t_eos_scene *scenes) {

    if ((ctx == NULL) || (scenes == NULL)) {
        return;
    }

    memset(ctx, 0, sizeof(*ctx));

    ctx->scene = scenes;
    ctx->active = 0;
    ctx->target = 0;
    ctx->fade_ms = 0;
    ctx->elapsed_ms = 0;
    ctx->edit = 0;
}

void eos_scene_defaults(t_eos_scene *scene, uint8_t index) {

    uint8_t part;

    if (scene == NULL) {
        return;
    }

    memset(scene, 0, sizeof(*scene));

    for (part = 0; part < EOS_PART_COUNT; part++) {
        scene->trim[part] = EOS_GAIN_UNITY;
    }

    scene->name[0] = 'S';
    scene->name[1] = 'C';
    scene->name[2] = 'E';
    scene->name[3] = 'N';
    scene->name[4] = 'E';
    scene->name[5] = (char)('1' + (index % 8));
    scene->name[6] = '\0';
}

/**
 * @brief   Switch to a scene, crossfading over `fade_ms`.
 *
 * A zero fade switches immediately.
 */
void eos_scene_select(t_eos_scene_ctx *ctx, uint8_t index, uint16_t fade_ms) {

    if ((ctx == NULL) || (ctx->scene == NULL)) {
        return;
    }

    if (index >= EOS_SCENE_COUNT) {
        return;
    }

    if (index == ctx->target) {
        return;
    }

    ctx->target = index;

    if (fade_ms == 0) {
        ctx->active = index;
        ctx->fade_ms = 0;
        ctx->elapsed_ms = 0;
    } else {
        ctx->fade_ms = fade_ms;
        ctx->elapsed_ms = 0;
    }
}

void eos_scene_tick(t_eos_scene_ctx *ctx, uint16_t ms) {

    if (ctx == NULL) {
        return;
    }

    if (ctx->fade_ms == 0) {
        return;
    }

    ctx->elapsed_ms = (uint16_t)(ctx->elapsed_ms + ms);

    if (ctx->elapsed_ms >= ctx->fade_ms) {
        ctx->active = ctx->target;
        ctx->fade_ms = 0;
        ctx->elapsed_ms = 0;
    }
}

bool eos_scene_fading(const t_eos_scene_ctx *ctx) {

    return (ctx != NULL) && (ctx->fade_ms != 0);
}

bool eos_scene_part_audible(const t_eos_scene *scene, uint8_t part) {

    if ((scene == NULL) || (part >= EOS_PART_COUNT)) {
        return false;
    }

    if (scene->solo != 0) {
        return (scene->solo & (1u << part)) != 0;
    }

    return (scene->mute & (1u << part)) == 0;
}

/**
 * @brief   Current gain for a part, 0..255.
 *
 * Blends the active scene's gain into the target scene's gain over the fade,
 * then applies the target trim.
 */
uint8_t eos_scene_gain(const t_eos_scene_ctx *ctx, uint8_t part) {

    uint32_t from;
    uint32_t to;
    uint32_t gain;
    uint8_t trim = EOS_GAIN_UNITY;

    if ((ctx == NULL) || (ctx->scene == NULL) || (part >= EOS_PART_COUNT)) {
        return 0;
    }

    from = eos_scene_part_audible(&ctx->scene[ctx->active], part) ? 255u : 0u;
    to = eos_scene_part_audible(&ctx->scene[ctx->target], part) ? 255u : 0u;

    if (ctx->fade_ms == 0) {
        gain = to;
    } else {
        gain = (from * (uint32_t)(ctx->fade_ms - ctx->elapsed_ms) +
                to * (uint32_t)ctx->elapsed_ms) /
               ctx->fade_ms;
    }

    trim = ctx->scene[ctx->target].trim[part];

    return (uint8_t)((gain * trim) / EOS_GAIN_UNITY);
}

uint8_t eos_scene_mix_gain(uint8_t from, uint8_t to, uint8_t t) {

    if (t >= EOS_GAIN_UNITY) {
        return to;
    }

    return (uint8_t)((((uint16_t)from * (EOS_GAIN_UNITY - t)) +
                      ((uint16_t)to * t)) /
                     EOS_GAIN_UNITY);
}

uint16_t eos_scene_gate_mask(const t_eos_scene_ctx *ctx) {

    uint8_t part;
    uint16_t mask = 0;

    if ((ctx == NULL) || (ctx->scene == NULL)) {
        return 0xffff;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {
        if (eos_scene_part_audible(&ctx->scene[ctx->target], part)) {
            mask |= (uint16_t)(1u << part);
        }
    }

    return mask;
}

void eos_scene_toggle_mute(t_eos_scene *scene, uint8_t part) {

    if ((scene == NULL) || (part >= EOS_PART_COUNT)) {
        return;
    }

    scene->mute ^= (uint16_t)(1u << part);
}

void eos_scene_toggle_solo(t_eos_scene *scene, uint8_t part) {

    if ((scene == NULL) || (part >= EOS_PART_COUNT)) {
        return;
    }

    scene->solo ^= (uint16_t)(1u << part);
}

void eos_scene_clear(t_eos_scene *scene) {

    uint8_t part;

    if (scene == NULL) {
        return;
    }

    scene->mute = 0;
    scene->solo = 0;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        scene->trim[part] = EOS_GAIN_UNITY;
    }
}

/*----- End of file --------------------------------------------------*/
