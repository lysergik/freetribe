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
 * @file    eos_playhead.c
 *
 * @brief   Sample accurate pattern playback, no hardware dependencies.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_playhead.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STEPS_PER_BEAT 4u
#define EOS_US_PER_MINUTE 60000000u

/*----- Static function prototypes -----------------------------------*/

static uint32_t _frames_for_tempo(uint32_t sample_rate, uint32_t tempo_milli);
static uint8_t _part_step(uint32_t global_step, const t_eos_dsp_part *part,
                          uint8_t part_index);
static uint32_t _rand(t_eos_playhead *playhead);
static void _begin_step(t_eos_playhead *playhead);
static void _fire_due(t_eos_playhead *playhead, t_eos_playhead_cb callback,
                      void *ctx);
static void _write_state(t_eos_playhead *playhead);

/*----- Extern function implementations ------------------------------*/

void eos_playhead_init(t_eos_playhead *playhead, uint32_t sample_rate) {

    if (playhead == NULL) {
        return;
    }

    memset(playhead, 0, sizeof(*playhead));

    playhead->sample_rate = (sample_rate == 0) ? EOS_SAMPLERATE : sample_rate;
    playhead->tempo_milli = EOS_TEMPO_DEFAULT_MILLI;
    playhead->pending_tempo_milli = EOS_TEMPO_DEFAULT_MILLI;
    playhead->frames_per_step =
        _frames_for_tempo(playhead->sample_rate, playhead->tempo_milli);
    playhead->gate_mask = 0xffff;
    playhead->rng = 0x1234567u;
}

void eos_playhead_set_tempo(t_eos_playhead *playhead, uint32_t tempo_milli) {

    if (playhead == NULL) {
        return;
    }

    if (tempo_milli < EOS_TEMPO_MIN_MILLI) {
        tempo_milli = EOS_TEMPO_MIN_MILLI;
    }

    if (tempo_milli > EOS_TEMPO_MAX_MILLI) {
        tempo_milli = EOS_TEMPO_MAX_MILLI;
    }

    /* Applies at the next step so the current step keeps its length. */
    playhead->pending_tempo_milli = tempo_milli;
}

void eos_playhead_play(t_eos_playhead *playhead) {

    if (playhead == NULL) {
        return;
    }

    playhead->playing = true;
    playhead->step = 0;
    playhead->frame_pos = 0;
    playhead->begun = false;
}

void eos_playhead_stop(t_eos_playhead *playhead) {

    if (playhead == NULL) {
        return;
    }

    playhead->playing = false;
    playhead->frame_pos = 0;
    playhead->step = 0;
    playhead->begun = false;

    _write_state(playhead);
}

void eos_playhead_set_gate_mask(t_eos_playhead *playhead, uint16_t mask) {

    if (playhead != NULL) {
        playhead->gate_mask = mask;
    }
}

void eos_playhead_set_fill(t_eos_playhead *playhead, bool fill) {

    if (playhead != NULL) {
        playhead->fill = fill ? 1 : 0;
    }
}

void eos_playhead_set_state(t_eos_playhead *playhead,
                            volatile t_eos_playhead_state *state) {

    if (playhead != NULL) {
        playhead->state = state;
    }
}

void eos_playhead_offer(t_eos_playhead *playhead,
                        const t_eos_dsp_pattern *pattern) {

    if ((playhead == NULL) || (pattern == NULL)) {
        return;
    }

    if (pattern->seq <= playhead->pattern_seq) {
        return;
    }

    if (playhead->pattern == NULL) {
        playhead->pattern = pattern;
        playhead->pattern_seq = pattern->seq;
        playhead->pending_pattern = NULL;
        return;
    }

    playhead->pending_pattern = pattern;
}

uint32_t eos_playhead_advance(t_eos_playhead *playhead, uint32_t frames,
                              t_eos_playhead_cb callback, void *ctx) {

    uint32_t crossed = 0;

    if (playhead == NULL) {
        return 0;
    }

    while (frames > 0) {

        uint32_t remaining;
        uint32_t take;

        if (!playhead->playing || (playhead->pattern == NULL)) {
            playhead->frame_pos = 0;
            break;
        }

        if (!playhead->begun) {
            _begin_step(playhead);
            playhead->begun = true;
            _fire_due(playhead, callback, ctx);
        }

        remaining = playhead->frames_per_step - playhead->frame_pos;

        if (remaining == 0) {
            remaining = 1;
        }

        take = (frames < remaining) ? frames : remaining;

        playhead->frame_pos += take;
        frames -= take;

        _fire_due(playhead, callback, ctx);

        if (playhead->frame_pos >= playhead->frames_per_step) {

            playhead->step++;
            playhead->frame_pos = 0;
            playhead->begun = false;
            crossed++;

            _write_state(playhead);
        }
    }

    _write_state(playhead);

    return crossed;
}

void eos_playhead_seek(t_eos_playhead *playhead, uint32_t step) {

    if (playhead == NULL) {
        return;
    }

    playhead->seek_step = step;
    playhead->seek_pending = true;
}

uint32_t eos_playhead_frames_per_step(const t_eos_playhead *playhead) {

    return (playhead == NULL) ? 0 : playhead->frames_per_step;
}

uint32_t eos_playhead_step(const t_eos_playhead *playhead) {

    return (playhead == NULL) ? 0 : playhead->step;
}

uint32_t eos_playhead_frames_to_next(const t_eos_playhead *playhead) {

    if (playhead == NULL) {
        return 0;
    }

    if (playhead->frame_pos >= playhead->frames_per_step) {
        return 0;
    }

    return playhead->frames_per_step - playhead->frame_pos;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _frames_for_tempo(uint32_t sample_rate, uint32_t tempo_milli) {

    uint64_t frames;

    if (tempo_milli == 0) {
        tempo_milli = EOS_TEMPO_DEFAULT_MILLI;
    }

    frames = ((uint64_t)sample_rate * 60000u) /
             ((uint64_t)tempo_milli * EOS_STEPS_PER_BEAT);

    if (frames < 1) {
        frames = 1;
    }

    return (uint32_t)frames;
}

uint8_t eos_playhead_step_index(uint32_t global_step, uint8_t length,
                                uint8_t mode, uint8_t part_index) {

    uint32_t span = length;
    uint32_t position;
    uint32_t period;

    if (span < 1) {
        span = 1;
    }

    if (span > EOS_MAX_STEPS) {
        span = EOS_MAX_STEPS;
    }

    switch (mode) {

    case EOS_PLAY_REVERSE:
        return (uint8_t)(span - 1u - (global_step % span));

    case EOS_PLAY_PINGPONG:
        period = (span > 1) ? ((span * 2u) - 2u) : 1u;
        position = global_step % period;
        return (uint8_t)((position < span) ? position : (period - position));

    case EOS_PLAY_RANDOM: {
        uint32_t x = (global_step + 1) * 2654435761u + part_index;
        x ^= x >> 15;
        return (uint8_t)(x % span);
    }

    default:
        return (uint8_t)(global_step % span);
    }
}

static uint8_t _part_step(uint32_t global_step, const t_eos_dsp_part *part,
                          uint8_t part_index) {

    return eos_playhead_step_index(global_step, part->length, part->play_mode,
                                   part_index);
}

static uint32_t _rand(t_eos_playhead *playhead) {

    uint32_t x = playhead->rng;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;

    playhead->rng = (x == 0) ? 1 : x;

    return playhead->rng;
}

static void _begin_step(t_eos_playhead *playhead) {

    const t_eos_dsp_pattern *pattern;
    uint8_t part;
    uint32_t step_frames;

    if (playhead->seek_pending) {
        playhead->step = playhead->seek_step;
        playhead->frame_pos = 0;
        playhead->seek_pending = false;
    }

    if ((playhead->pending_pattern != NULL) &&
        (playhead->pending_pattern->seq > playhead->pattern_seq)) {

        playhead->pattern = playhead->pending_pattern;
        playhead->pattern_seq = playhead->pending_pattern->seq;
        playhead->pending_pattern = NULL;
    }

    /* Tempo changes take effect on a step boundary, never mid step. */
    if (playhead->pending_tempo_milli != playhead->tempo_milli) {

        playhead->tempo_milli = playhead->pending_tempo_milli;
        playhead->frames_per_step =
            _frames_for_tempo(playhead->sample_rate, playhead->tempo_milli);
    }

    pattern = playhead->pattern;
    step_frames = playhead->frames_per_step;

    memset(playhead->instances, 0, sizeof(playhead->instances));
    memset(playhead->fired, 0, sizeof(playhead->fired));

    if (pattern == NULL) {
        return;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        const t_eos_dsp_part *part_pattern = &pattern->parts[part];
        uint8_t step_index;
        const t_eos_dsp_step *step;
        uint32_t offset;
        uint32_t shuffle;
        uint8_t instances;
        uint8_t instance;

        if ((playhead->gate_mask & (1u << part)) == 0) {
            continue;
        }

        step_index = _part_step(playhead->step, part_pattern, part);
        step = &part_pattern->steps[step_index];

        playhead->step_index[part] = step_index;

        if ((step->flags & EOS_DSP_STEP_ACTIVE) == 0) {
            continue;
        }

        if (((step->flags & EOS_DSP_STEP_FILL) != 0) && (!playhead->fill)) {
            continue;
        }

        if ((step->flags & EOS_DSP_STEP_MUTED) != 0) {
            continue;
        }

        if (step->note == EOS_DSP_NO_NOTE) {
            continue;
        }

        if (step->prob < 127) {
            uint32_t roll = (_rand(playhead) >> 16) & 0xffu;
            if (roll >= ((uint32_t)step->prob * 2u)) {
                continue;
            }
        }

        offset = 0;

        if ((playhead->step & 1u) != 0) {
            offset += (step_frames * (uint32_t)pattern->swing) / 200u;

            shuffle = (step_frames * (uint32_t)part_pattern->shuffle) / 400u;
            offset += shuffle;
        }

        {
            int32_t micro = (int32_t)step->micro;
            int32_t shift = (micro * (int32_t)step_frames) /
                            (int32_t)EOS_TICKS_PER_STEP;

            if (shift < 0) {
                shift = 0;
            }

            if ((uint32_t)shift >= step_frames) {
                shift = (int32_t)step_frames - 1;
            }

            offset += (uint32_t)shift;
        }

        if (offset >= step_frames) {
            offset = step_frames - 1;
        }

        instances = step->ratchet;

        if (instances < 1) {
            instances = 1;
        }

        if (instances > EOS_RATCHET_MAX) {
            instances = EOS_RATCHET_MAX;
        }

        playhead->instances[part] = instances;
        playhead->note[part] = step->note;
        playhead->vel[part] = step->vel;
        playhead->flags[part] = step->flags;

        playhead->gate[part] = ((uint32_t)step->gate * step_frames) / 255u;

        if (playhead->gate[part] < 1) {
            playhead->gate[part] = 1;
        }

        playhead->gate[part] /= instances;

        if (playhead->gate[part] < 1) {
            playhead->gate[part] = 1;
        }

        for (instance = 0; instance < instances; instance++) {

            uint32_t due =
                offset + ((uint32_t)instance * step_frames) / instances;

            if (due >= step_frames) {
                due = step_frames - 1;
            }

            playhead->due[part][instance] = due;
        }
    }
}

static void _fire_due(t_eos_playhead *playhead, t_eos_playhead_cb callback,
                      void *ctx) {

    uint8_t part;

    if (callback == NULL) {
        return;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        uint8_t instances = playhead->instances[part];
        uint8_t instance;

        for (instance = 0; instance < instances; instance++) {

            if ((playhead->fired[part] & (1u << instance)) != 0) {
                continue;
            }

            if (playhead->frame_pos < playhead->due[part][instance]) {
                continue;
            }

            playhead->fired[part] |= (uint8_t)(1u << instance);

            callback(ctx, part, playhead->step_index[part],
                     playhead->note[part], playhead->vel[part],
                     playhead->gate[part], playhead->flags[part], instance,
                     instances);
        }
    }
}

static void _write_state(t_eos_playhead *playhead) {

    volatile t_eos_playhead_state *state = playhead->state;
    uint8_t part;

    if (state == 0) {
        return;
    }

    state->seq = playhead->pattern_seq;
    state->step = playhead->step;
    state->frames_per_step = playhead->frames_per_step;
    state->frames_to_next = eos_playhead_frames_to_next(playhead);
    state->sample_rate = playhead->sample_rate;
    state->playing = playhead->playing ? 1u : 0u;

    for (part = 0; part < EOS_PART_COUNT; part++) {
        state->part_step[part] = playhead->step_index[part];
    }
}

/*----- End of file --------------------------------------------------*/
