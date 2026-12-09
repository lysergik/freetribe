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
 * @file    eos_publish.c
 *
 * @brief   Compact the editor pattern into the DSP's step format.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "eos_param.h"
#include "eos_publish.h"

/*----- Macros -------------------------------------------------------*/

#if defined(__GNUC__)
#define EOS_BARRIER() __asm__ volatile("" ::: "memory")
#else
#define EOS_BARRIER()
#endif

/*----- Static function prototypes -----------------------------------*/

static void _convert_part(const t_eos_part_pattern *source,
                          t_eos_dsp_part *dest);
static void _convert_step(const t_eos_step *source, t_eos_dsp_step *dest);

/*----- Extern function implementations ------------------------------*/

void eos_publish_init(t_eos_publish *publish,
                      volatile t_eos_shared *shared) {

    if (publish == NULL) {
        return;
    }

    publish->shared = shared;
    publish->next_seq = 1;
    publish->control_seq = 1;

    if (shared == NULL) {
        return;
    }

    shared->magic = EOS_ACK_MAGIC;
    shared->version = EOS_SHARED_VERSION;
    shared->ipc.pattern[0].seq = 0;
    shared->ipc.pattern[1].seq = 0;
    shared->ipc.ack.idx = 0;
    shared->ipc.ack.seq = 0;
    shared->control.gate_mask = 0xffff;
    shared->control.fill = 0;
    shared->control.modwheel = 0;
    shared->control.aftertouch = 0;
    shared->control.tempo_milli = EOS_TEMPO_DEFAULT_MILLI;
    shared->control.control_seq = 0;
    shared->control.playing = 0;
    shared->params.seq = 0;
}

uint32_t eos_publish_pattern(t_eos_publish *publish,
                             const t_eos_pattern *pattern, uint16_t gate_mask) {

    uint32_t seq;
    uint8_t part;
    t_eos_dsp_pattern *dest;

    if ((publish == NULL) || (publish->shared == NULL) || (pattern == NULL)) {
        return 0;
    }

    seq = publish->next_seq;
    dest = (t_eos_dsp_pattern *)(void *)&publish->shared->ipc.pattern[seq & 1u];

    dest->tempo_milli = (uint32_t)pattern->bpm * 1000u;
    dest->gate_mask = gate_mask;
    dest->swing = pattern->swing;
    dest->fill = 0;
    dest->reserved[0] = 0;
    dest->reserved[1] = 0;
    dest->reserved[2] = 0;
    dest->reserved[3] = 0;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        _convert_part(&pattern->pattern[part], &dest->parts[part]);
    }

    /* Sequence number last: it is what makes the write visible. */
    EOS_BARRIER();
    dest->seq = seq;
    EOS_BARRIER();

    publish->next_seq = seq + 1u;

    return seq;
}

void eos_publish_control(t_eos_publish *publish, uint16_t gate_mask, bool fill,
                         uint16_t bpm, uint8_t modwheel, uint8_t aftertouch) {

    volatile t_eos_control *control;

    if ((publish == NULL) || (publish->shared == NULL)) {
        return;
    }

    if (bpm < 20) {
        bpm = 20;
    }

    if (bpm > 300) {
        bpm = 300;
    }

    if (modwheel > 127u) {
        modwheel = 127u;
    }

    if (aftertouch > 127u) {
        aftertouch = 127u;
    }

    control = &publish->shared->control;

    control->gate_mask = gate_mask;
    control->fill = fill ? 1 : 0;
    control->modwheel = modwheel;
    control->aftertouch = aftertouch;
    control->tempo_milli = (uint32_t)bpm * 1000u;

    EOS_BARRIER();
    control->control_seq = publish->control_seq++;
}

void eos_publish_mod(t_eos_publish *publish, const t_eos_pattern *pattern) {

    volatile t_eos_mod_publish *mods;
    uint8_t part;

    if ((publish == NULL) || (publish->shared == NULL) || (pattern == NULL)) {
        return;
    }

    mods = &publish->shared->mods;

    for (part = 0; part < EOS_PART_COUNT; part++) {

        uint8_t slot;

        for (slot = 0; slot < EOS_MOD_SLOT_COUNT; slot++) {

            mods->part[part].slot[slot].source =
                pattern->part[part].mod.slot[slot].source;
            mods->part[part].slot[slot].dest =
                pattern->part[part].mod.slot[slot].dest;
            mods->part[part].slot[slot].depth =
                pattern->part[part].mod.slot[slot].depth;
        }
    }

    EOS_BARRIER();
    mods->seq = mods->seq + 1u;
}

void eos_publish_gain(t_eos_publish *publish, const uint8_t *gain) {

    volatile t_eos_gain_publish *out;
    uint8_t part;

    if ((publish == NULL) || (publish->shared == NULL) || (gain == NULL)) {
        return;
    }

    out = &publish->shared->gain;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        out->gain[part] = gain[part];
    }

    EOS_BARRIER();
    out->seq = out->seq + 1u;
}

void eos_publish_params(t_eos_publish *publish, const t_eos_pattern *pattern) {

    volatile t_eos_param_publish *out;
    uint8_t part;
    uint16_t param;

    if ((publish == NULL) || (publish->shared == NULL) || (pattern == NULL)) {
        return;
    }

    out = &publish->shared->params;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        for (param = 0; param < EOS_PART_PARAM_COUNT; param++) {

            uint16_t value = pattern->part[part].p[param];

            out->part[part][param] =
                (value > EOS_PARAM_MAX) ? EOS_PARAM_MAX : value;
        }
    }

    for (param = 0; param < EOS_MASTER_PARAM_COUNT; param++) {

        uint16_t value = pattern->master[param];

        out->master[param] = (value > EOS_PARAM_MAX) ? EOS_PARAM_MAX : value;
    }

    EOS_BARRIER();
    out->seq = out->seq + 1u;
}

void eos_publish_playing(t_eos_publish *publish, bool playing) {

    volatile t_eos_control *control;

    if ((publish == NULL) || (publish->shared == NULL)) {
        return;
    }

    control = &publish->shared->control;
    control->playing = playing ? 1u : 0u;

    EOS_BARRIER();
    control->control_seq = publish->control_seq++;
}

void eos_publish_seek(t_eos_publish *publish, uint32_t step) {

    volatile t_eos_control *control;

    if ((publish == NULL) || (publish->shared == NULL)) {
        return;
    }

    control = &publish->shared->control;

    control->seek_step = step;

    EOS_BARRIER();
    control->seek_seq = control->seek_seq + 1u;
}

const volatile t_eos_playhead_state *eos_publish_playhead(
    const t_eos_publish *publish) {

    if ((publish == NULL) || (publish->shared == NULL)) {
        return NULL;
    }

    return &publish->shared->playhead;
}

/*----- Static function implementations ------------------------------*/

static void _convert_part(const t_eos_part_pattern *source,
                          t_eos_dsp_part *dest) {

    uint8_t i;

    uint8_t length = source->length;
    uint8_t mode = source->play_mode;

    if (length < 1) {
        length = 1;
    }

    if (length > EOS_MAX_STEPS) {
        length = EOS_MAX_STEPS;
    }

    if (mode >= EOS_PLAY_MODE_COUNT) {
        mode = EOS_PLAY_FORWARD;
    }

    dest->length = length;
    dest->play_mode = mode;
    dest->shuffle = (source->shuffle > 127) ? 127 : source->shuffle;
    dest->flags = 0;

    for (i = 0; i < EOS_MAX_STEPS; i++) {
        _convert_step(&source->steps[i], &dest->steps[i]);
    }
}

static void _convert_step(const t_eos_step *source, t_eos_dsp_step *dest) {

    uint8_t ratchet = source->ratchet;
    uint8_t prob = source->prob;
    int8_t micro = source->micro;

    if (ratchet < 1) {
        ratchet = 1;
    }

    if (ratchet > EOS_RATCHET_MAX) {
        ratchet = EOS_RATCHET_MAX;
    }

    if (prob > 127) {
        prob = 127;
    }

    if (micro > 24) {
        micro = 24;
    }

    if (micro < -24) {
        micro = -24;
    }

    dest->gate = source->gate;
    dest->note = source->note;
    dest->vel = source->vel;
    dest->flags = source->flags;
    dest->ratchet = ratchet;
    dest->micro = micro;
    dest->prob = prob;
    dest->pad = 0;
}

/*----- End of file --------------------------------------------------*/
