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
 * @file    eos_fx_engine.c
 *
 * @brief   Sixteen effect algorithms, one set of state per slot.
 *
 * Nothing here is bit exact to any hardware: the goal is that each of the
 * sixteen named effects is recognisably itself, stays bounded, and costs
 * little enough that four inserts and a master bus fit the DSP budget.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <string.h>

#include "eos_fx_engine.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_TWO_PI 6.28318530718f
#define EOS_FX_DRY 1.0f

/*----- Static function prototypes -----------------------------------*/

static float _saturate(float value);
static float _clamp01(float value);
static float _read_delay(const float *line, uint32_t pos, uint32_t samples);
static void _write_delay(float *line, uint32_t pos, float value);
static float _comb(t_eos_master_fx *fx, float *line, uint32_t *pos, uint32_t len,
                   float feedback, float input);
static float _allpass(t_eos_master_fx *fx, float *line, uint32_t *pos,
                     float input);
static void _reverb(t_eos_master_fx *fx, float *left, float *right);
static int _is_insert_type(uint8_t type);
static float _insert_shaper(t_eos_insert_fx *fx, float input);
static float _sync_beats(uint16_t value);
static float _tempo_bpm(uint32_t tempo_milli);
static float _lfo_rate_hz(uint8_t type, float a, uint32_t tempo_milli,
                          uint8_t sync);

/*----- Extern function implementations ------------------------------*/

void eos_fx_master_init(t_eos_master_fx *fx, uint32_t sample_rate) {

    if (fx == 0) {
        return;
    }

    memset(fx, 0, sizeof(*fx));

    fx->sample_rate = (sample_rate == 0) ? 48000u : sample_rate;
    fx->tempo_milli = EOS_TEMPO_DEFAULT_MILLI;
    fx->type = EOS_FX_NONE;
    fx->mix = 0.0f;
    fx->a = 0.5f;
    fx->b = 0.4f;
    fx->c = 0.5f;
    fx->lfo_inc = EOS_TWO_PI * 0.5f / (float)fx->sample_rate;
}

void eos_fx_master_set(t_eos_master_fx *fx, uint8_t type, float mix, float a,
                       float b, float c) {

    if (fx == 0) {
        return;
    }

    if (type >= EOS_FX_COUNT) {
        type = EOS_FX_NONE;
    }

    fx->type = type;
    fx->mix = _clamp01(mix);
    fx->a = _clamp01(a);
    fx->b = _clamp01(b);
    fx->c = _clamp01(c);

    fx->lfo_inc = EOS_TWO_PI *
                  _lfo_rate_hz(type, fx->a, fx->tempo_milli, fx->tempo_sync) /
                  (float)fx->sample_rate;
}

void eos_fx_master_set_tempo(t_eos_master_fx *fx, uint32_t tempo_milli,
                             uint8_t sync) {

    if (fx == 0) {
        return;
    }

    if (tempo_milli < EOS_TEMPO_MIN_MILLI) {
        tempo_milli = EOS_TEMPO_MIN_MILLI;
    }

    if (tempo_milli > EOS_TEMPO_MAX_MILLI) {
        tempo_milli = EOS_TEMPO_MAX_MILLI;
    }

    fx->tempo_milli = tempo_milli;
    fx->tempo_sync = (sync != 0u) ? 1u : 0u;

    eos_fx_master_set(fx, fx->type, fx->mix, fx->a, fx->b, fx->c);
}

void eos_fx_master_process(t_eos_master_fx *fx, float *left, float *right) {

    float dry_l;
    float dry_r;
    float wet_l = 0.0f;
    float wet_r = 0.0f;
    float depth;
    uint32_t samples;

    if ((fx == 0) || (left == 0) || (right == 0)) {
        return;
    }

    dry_l = *left;
    dry_r = *right;

    if (fx->type == EOS_FX_NONE) {
        return;
    }

    fx->phase += fx->lfo_inc;

    if (fx->phase > EOS_TWO_PI) {
        fx->phase -= EOS_TWO_PI;
    }

    switch (fx->type) {

    case EOS_FX_CHORUS:
    case EOS_FX_FLANGER: {

        float base = (fx->type == EOS_FX_CHORUS) ? 0.015f : 0.001f;
        float span = (fx->type == EOS_FX_CHORUS) ? 0.008f : 0.004f;
        float mod = sinf(fx->phase);
        float tap_l;
        float tap_r;
        float feedback = fx->c *
                         ((fx->type == EOS_FX_FLANGER) ? 0.7f : 0.3f);

        span *= fx->b;
        tap_l = (base + (span * (0.5f + (0.5f * mod)))) *
                (float)fx->sample_rate;
        tap_r = (base +
                 (span * (0.5f + (0.5f * sinf(fx->phase + 1.0f))))) *
                (float)fx->sample_rate;

        wet_l = _read_delay(fx->delay_l, fx->delay_pos, (uint32_t)tap_l);
        wet_r = _read_delay(fx->delay_r, fx->delay_pos, (uint32_t)tap_r);

        _write_delay(fx->delay_l, fx->delay_pos,
                     dry_l + (feedback * wet_l));
        _write_delay(fx->delay_r, fx->delay_pos,
                     dry_r + (feedback * wet_r));
        fx->delay_pos = (fx->delay_pos + 1u) % EOS_FX_DELAY_MAX;
        break;
    }

    case EOS_FX_PHASER: {

        float mod = 0.5f + (0.5f * sinf(fx->phase));
        float coeff = 0.1f + (0.7f * fx->b * mod);
        float feedback = fx->c * 0.8f;
        float in_l = dry_l + (feedback * fx->phaser_fb_l);
        float in_r = dry_r + (feedback * fx->phaser_fb_r);
        uint8_t i;

        for (i = 0; i < EOS_FX_PHASER_STAGES; i++) {

            float out = (-coeff * in_l) + fx->phaser[i];
            float out_r = (-coeff * in_r) + fx->phaser_r[i];

            fx->phaser[i] = in_l + (coeff * out);
            fx->phaser_r[i] = in_r + (coeff * out_r);
            in_l = out;
            in_r = out_r;
        }

        wet_l = in_l;
        wet_r = in_r;
        fx->phaser_fb_l = _saturate(in_l);
        fx->phaser_fb_r = _saturate(in_r);
        break;
    }

    case EOS_FX_TREMOLO: {

        float sine = 0.5f + (0.5f * sinf(fx->phase));
        float square = (sine >= 0.5f) ? 1.0f : 0.0f;
        float shape = sine + (fx->c * (square - sine));

        depth = fx->b;
        wet_l = dry_l * (1.0f - (depth * shape));
        wet_r = dry_r * (1.0f - (depth * shape));
        break;
    }

    case EOS_FX_DELAY:
    case EOS_FX_PINGPONG:
    case EOS_FX_TAPE_ECHO: {

        float seconds = 0.03f + (fx->a * 0.45f);
        float feedback = 0.05f + (fx->b * 0.85f);
        float tone = 0.1f + (fx->c * 0.85f);

        if (fx->tempo_sync != 0u) {
            float beats = _sync_beats((uint16_t)(fx->a * EOS_PARAM_MAX));

            seconds = beats * 60.0f / _tempo_bpm(fx->tempo_milli);
        }

        if (fx->type == EOS_FX_PINGPONG) {
            tone = 1.0f;
        } else if (fx->type == EOS_FX_TAPE_ECHO) {
            tone = 0.7f;
        }

        samples = (uint32_t)(seconds * (float)fx->sample_rate);

        if (fx->type == EOS_FX_TAPE_ECHO) {

            int32_t shift = (int32_t)(sinf(fx->phase) * fx->c * 0.002f *
                                      (float)fx->sample_rate);

            if (shift < 0) {
                uint32_t back = (uint32_t)(-shift);
                samples = (samples > back) ? (samples - back) : 1u;
            } else {
                samples += (uint32_t)shift;
            }
        }

        if (samples >= EOS_FX_DELAY_MAX) {
            samples = EOS_FX_DELAY_MAX - 1u;
        }

        wet_l = _read_delay(fx->delay_l, fx->delay_pos, samples);
        wet_r = _read_delay(fx->delay_r, fx->delay_pos, samples);

        if (fx->type == EOS_FX_TAPE_ECHO) {
            wet_l = _saturate(wet_l * 1.4f);
            wet_r = _saturate(wet_r * 1.4f);
        }

        fx->damp_l += tone * (wet_l - fx->damp_l);
        fx->damp_r += tone * (wet_r - fx->damp_r);

        if (fx->type == EOS_FX_PINGPONG) {

            float width = fx->c;
            float cross_l = ((1.0f - width) * fx->damp_l) +
                            (width * fx->damp_r);
            float cross_r = ((1.0f - width) * fx->damp_r) +
                            (width * fx->damp_l);

            _write_delay(fx->delay_l, fx->delay_pos,
                         dry_l + (feedback * cross_l));
            _write_delay(fx->delay_r, fx->delay_pos,
                         dry_r + (feedback * cross_r));
            wet_l = cross_l;
            wet_r = cross_r;
        } else {
            _write_delay(fx->delay_l, fx->delay_pos,
                         dry_l + (feedback * fx->damp_l));
            _write_delay(fx->delay_r, fx->delay_pos,
                         dry_r + (feedback * fx->damp_r));
        }

        fx->delay_pos = (fx->delay_pos + 1u) % EOS_FX_DELAY_MAX;
        break;
    }

    case EOS_FX_PLATE:
    case EOS_FX_HALL:
    case EOS_FX_SPRING: {

        uint32_t predelay = (uint32_t)(fx->c * 0.05f *
                                       (float)fx->sample_rate);
        float damp = 0.95f - (fx->b * 0.9f);

        wet_l = dry_l;
        wet_r = dry_r;

        if (predelay > 0u) {
            wet_l = _read_delay(fx->delay_l, fx->delay_pos, predelay);
            wet_r = _read_delay(fx->delay_r, fx->delay_pos, predelay);
        }

        _write_delay(fx->delay_l, fx->delay_pos, dry_l);
        _write_delay(fx->delay_r, fx->delay_pos, dry_r);
        fx->delay_pos = (fx->delay_pos + 1u) % EOS_FX_DELAY_MAX;

        fx->rev_damp_l += damp * (wet_l - fx->rev_damp_l);
        fx->rev_damp_r += damp * (wet_r - fx->rev_damp_r);

        wet_l = fx->rev_damp_l;
        wet_r = fx->rev_damp_r;

        _reverb(fx, &wet_l, &wet_r);
        wet_l += dry_l * 0.2f;
        wet_r += dry_r * 0.2f;
        break;
    }

    case EOS_FX_COMPRESSOR: {

        float peak = fmaxf(fabsf(dry_l), fabsf(dry_r));
        float attack = 1.0f / (0.005f * (float)fx->sample_rate);
        float release = 1.0f / (0.15f * (float)fx->sample_rate);
        float threshold = 0.05f + (fx->a * 0.9f);
        float ratio = 1.0f + (fx->b * 19.0f);
        float makeup = 0.5f + fx->c;
        float gain = 1.0f;

        if (peak > fx->env) {
            fx->env += attack * (peak - fx->env);
        } else {
            fx->env += release * (peak - fx->env);
        }

        if (fx->env > threshold) {
            gain = (threshold + ((fx->env - threshold) / ratio)) / fx->env;
        }

        wet_l = dry_l * gain * makeup;
        wet_r = dry_r * gain * makeup;
        break;
    }

    default:
        break;
    }

    *left = (dry_l * (EOS_FX_DRY - fx->mix)) + (wet_l * fx->mix);
    *right = (dry_r * (EOS_FX_DRY - fx->mix)) + (wet_r * fx->mix);
}

void eos_fx_master_process_send(t_eos_master_fx *fx, float *left,
                                float *right) {

    float mix;

    if ((fx == 0) || (left == 0) || (right == 0)) {
        return;
    }

    if (fx->type == EOS_FX_NONE) {
        *left = 0.0f;
        *right = 0.0f;
        return;
    }

    /* The render path is single threaded. Asking the normal processor for a
     * fully wet result keeps one algorithm implementation and leaves the
     * part dry mix outside it. The saved mix is the return level. */
    mix = fx->mix;
    fx->mix = 1.0f;
    eos_fx_master_process(fx, left, right);
    fx->mix = mix;
    *left *= mix;
    *right *= mix;
}

void eos_fx_insert_init(t_eos_insert_fx *fx, uint32_t sample_rate) {

    if (fx == 0) {
        return;
    }

    memset(fx, 0, sizeof(*fx));
    fx->sample_rate = (sample_rate == 0) ? 48000u : sample_rate;
    fx->type = EOS_FX_NONE;
    fx->mix = 1.0f;
    fx->a = 0.5f;
    fx->b = 0.5f;
    fx->c = 0.5f;
}

void eos_fx_insert_set(t_eos_insert_fx *fx, uint8_t type, float mix, float a,
                       float b, float c) {

    if (fx == 0) {
        return;
    }

    if (!_is_insert_type(type)) {
        type = EOS_FX_NONE;
    }

    if (type != fx->type) {
        fx->hold = 0.0f;
        fx->hold_counter = 0;
        fx->phase = 0.0f;
        fx->env = 0.0f;
        fx->tone = 0.0f;
    }

    fx->type = type;
    fx->mix = _clamp01(mix);
    fx->a = _clamp01(a);
    fx->b = _clamp01(b);
    fx->c = _clamp01(c);
}

float eos_fx_insert_process(t_eos_insert_fx *fx, float input) {

    float wet;

    if ((fx == 0) || (fx->type == EOS_FX_NONE)) {
        return input;
    }

    /* Time based effects belong on the master bus, not per voice. */
    if ((fx->type >= EOS_FX_CHORUS) && (fx->type <= EOS_FX_COMPRESSOR) &&
        (fx->type != EOS_FX_COMPRESSOR)) {
        return input;
    }

    wet = _insert_shaper(fx, input);

    return (input * (EOS_FX_DRY - fx->mix)) + (wet * fx->mix);
}

/*----- Static function implementations ------------------------------*/

static float _sync_beats(uint16_t value) {

    static const float divisions[] = {
        4.0f, (8.0f / 3.0f), 2.0f, (4.0f / 3.0f), 1.0f, (2.0f / 3.0f),
        0.5f, (1.0f / 3.0f), 0.25f, (1.0f / 6.0f), 0.125f,
        (1.0f / 12.0f), 0.0625f, (1.0f / 24.0f),
    };

    uint32_t count = (uint32_t)(sizeof(divisions) / sizeof(divisions[0]));
    uint32_t index = ((uint32_t)value * count) / (EOS_PARAM_MAX + 1u);

    if (index >= count) {
        index = count - 1u;
    }

    return divisions[index];
}

static float _tempo_bpm(uint32_t tempo_milli) {

    float bpm = (float)tempo_milli / 1000.0f;

    return (bpm > 0.0f) ? bpm : 120.0f;
}

static float _lfo_rate_hz(uint8_t type, float a, uint32_t tempo_milli,
                          uint8_t sync) {

    if ((sync != 0u) && (type != EOS_FX_TAPE_ECHO)) {
        float beats = _sync_beats((uint16_t)(a * EOS_PARAM_MAX));

        return (_tempo_bpm(tempo_milli) / 60.0f) / beats;
    }

    switch (type) {

    case EOS_FX_CHORUS:
        return 0.1f + (a * 3.0f);

    case EOS_FX_FLANGER:
        return 0.05f + (a * 1.5f);

    case EOS_FX_PHASER:
        return 0.05f + (a * 2.0f);

    case EOS_FX_TREMOLO:
        return 0.5f + (a * 12.0f);

    case EOS_FX_TAPE_ECHO:
    default:
        return 0.5f;
    }
}

static float _saturate(float value) {

    return tanhf(value);
}

static float _clamp01(float value) {

    if (value < 0.0f) {
        return 0.0f;
    }

    if (value > 1.0f) {
        return 1.0f;
    }

    return value;
}

static float _read_delay(const float *line, uint32_t pos, uint32_t samples) {

    uint32_t index = (pos + EOS_FX_DELAY_MAX - samples) % EOS_FX_DELAY_MAX;

    return line[index];
}

static void _write_delay(float *line, uint32_t pos, float value) {

    line[pos] = value;
}

static float _comb(t_eos_master_fx *fx, float *line, uint32_t *pos, uint32_t len,
                   float feedback, float input) {

    float out = line[*pos];

    line[*pos] = _saturate(input + (feedback * out));
    *pos = (*pos + 1u) % len;

    (void)fx;

    return out;
}

static float _allpass(t_eos_master_fx *fx, float *line, uint32_t *pos,
                     float input) {

    float out;

    (void)fx;

    out = line[*pos];
    float value = input + (0.5f * out);

    line[*pos] = value;
    *pos = (*pos + 1u) % EOS_FX_ALLPASS_LEN;

    return out - (0.5f * value);
}

static void _reverb(t_eos_master_fx *fx, float *left, float *right) {

    static const uint32_t base[EOS_FX_COMB_COUNT] = {1116u, 1188u, 1277u, 1356u};
    uint32_t len;
    float size;
    float feedback;
    float wet_l = 0.0f;
    float wet_r = 0.0f;
    uint8_t i;

    switch (fx->type) {

    case EOS_FX_PLATE:
        size = 0.3f + (fx->a * 0.4f);
        feedback = 0.5f + (fx->a * 0.3f);
        break;

    case EOS_FX_SPRING:
        size = 0.2f + (fx->a * 0.2f);
        feedback = 0.4f + (fx->a * 0.4f);
        break;

    case EOS_FX_HALL:
    default:
        size = 0.5f + (fx->a * 0.5f);
        feedback = 0.6f + (fx->a * 0.3f);
        break;
    }

    len = (uint32_t)((float)EOS_FX_COMB_LEN * size);

    if (len < 16u) {
        len = 16u;
    }

    if (len > EOS_FX_COMB_LEN) {
        len = EOS_FX_COMB_LEN;
    }

    for (i = 0; i < EOS_FX_COMB_COUNT; i++) {

        uint32_t offset = (base[i] % len);

        if (fx->comb_pos[i] >= len) {
            fx->comb_pos[i] = offset;
        }

        if (fx->comb_pos_r[i] >= len) {
            fx->comb_pos_r[i] = offset;
        }

        wet_l += _comb(fx, fx->comb_l[i], &fx->comb_pos[i], len, feedback,
                       *left);
        wet_r += _comb(fx, fx->comb_r[i], &fx->comb_pos_r[i], len, feedback,
                       *right);
    }

    wet_l = _allpass(fx, fx->allpass_l, &fx->allpass_pos, wet_l) * 0.25f;
    wet_r = _allpass(fx, fx->allpass_r, &fx->allpass_pos_r, wet_r) * 0.25f;

    *left = wet_l;
    *right = wet_r;
}

static int _is_insert_type(uint8_t type) {

    return (type == EOS_FX_NONE) ||
           ((type >= EOS_FX_OVERDRIVE) && (type <= EOS_FX_RING_MOD)) ||
           (type == EOS_FX_COMPRESSOR);
}

static float _insert_shaper(t_eos_insert_fx *fx, float input) {

    float drive;
    float bits;
    float out;
    float level = fx->c * 2.0f;

    switch (fx->type) {

    case EOS_FX_OVERDRIVE: {

        float cutoff;

        drive = 1.0f + (fx->a * 20.0f);
        out = _saturate(input * drive) / (1.0f + (fx->a * 2.0f));

        cutoff = 0.02f + (fx->b * 0.88f);
        fx->tone += cutoff * (out - fx->tone);
        return fx->tone * level;
    }

    case EOS_FX_FOLD: {

        float amount = 1.0f + (fx->a * 8.0f);
        float bias = (fx->b - 0.5f) * 0.5f;
        float scaled = (input * amount) + bias;

        out = scaled;

        while (out > 1.0f) {
            out = 2.0f - out;
        }

        while (out < -1.0f) {
            out = -2.0f - out;
        }

        out -= bias;

        if (out > 1.0f) {
            out = 1.0f;
        }

        if (out < -1.0f) {
            out = -1.0f;
        }

        return out * level;
    }

    case EOS_FX_BITCRUSH: {

        uint32_t period = 1u + (uint32_t)(fx->b * 31.0f);
        float scale;

        if ((fx->hold_counter == 0u) || (fx->hold_counter >= period)) {
            fx->hold_counter = 0;
            fx->hold = input;
        }

        fx->hold_counter++;

        bits = 1.0f + ((1.0f - fx->a) * 15.0f);
        scale = powf(2.0f, bits);
        out = roundf(fx->hold * scale) / scale;

        return out * level;
    }

    case EOS_FX_DECIMATOR: {

        float jitter;
        uint32_t period;

        fx->phase += 0.01f;

        if (fx->phase > 1.0f) {
            fx->phase -= 1.0f;
        }

        jitter = (fx->phase < 0.5f) ? (fx->phase * 2.0f)
                                    : ((1.0f - fx->phase) * 2.0f);
        period = 1u + (uint32_t)(fx->a * 63.0f *
                                 (1.0f + (fx->b * (jitter - 0.5f))));

        if (period < 1u) {
            period = 1u;
        }

        if ((fx->hold_counter == 0u) || (fx->hold_counter >= period)) {
            fx->hold_counter = 0;
            fx->hold = input;
        }

        fx->hold_counter++;

        return fx->hold * level;
    }

    case EOS_FX_RING_MOD: {

        float carrier;

        fx->phase += EOS_TWO_PI * (20.0f + (fx->a * 3000.0f)) /
                     (float)fx->sample_rate;

        if (fx->phase > EOS_TWO_PI) {
            fx->phase -= EOS_TWO_PI;
        }

        carrier = sinf(fx->phase);
        out = input * ((1.0f - fx->b) + (fx->b * carrier));

        return out * level;
    }

    case EOS_FX_COMPRESSOR: {

        float peak = fabsf(input);
        float threshold = 0.05f + (fx->a * 0.9f);
        float ratio = 1.0f + (fx->b * 19.0f);
        float gain = 1.0f;

        if (peak > fx->env) {
            fx->env += 0.01f * (peak - fx->env);
        } else {
            fx->env += 0.0005f * (peak - fx->env);
        }

        if (fx->env > threshold) {
            gain = (threshold + ((fx->env - threshold) / ratio)) / fx->env;
        }

        out = input * gain * (0.5f + fx->c);

        return (out > 1.0f) ? 1.0f : ((out < -1.0f) ? -1.0f : out);
    }

    default:
        break;
    }

    return input;
}

/*----- End of file --------------------------------------------------*/
