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
 * @file    eos_param.c
 *
 * @brief   Parameter metadata table and scaling helpers.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "eos_fx.h"
#include "eos_param.h"

/*----- Macros -------------------------------------------------------*/

#define CONT(name, def) {name, 0, EOS_PARAM_MAX, def, EOS_PFLAG_MOD | EOS_PFLAG_LOCK}
#define BIP(name, def)                                                         \
    {name, 0, EOS_PARAM_MAX, def,                                              \
     EOS_PFLAG_MOD | EOS_PFLAG_LOCK | EOS_PFLAG_BIPOLAR}
#define ENUM(name, last, def)                                                  \
    {name, 0, (last), def, EOS_PFLAG_ENUM | EOS_PFLAG_LOCK | EOS_PFLAG_DISCRETE}
#define MID (EOS_PARAM_MAX / 2)

/*----- Static variable definitions ----------------------------------*/

static const char *g_osc_names[] = {"Off",   "Analog", "Wave", "FM",
                                    "PhaseD", "Noise", "Sample", "Karplus"};

static const char *g_filter_names[] = {"LP",  "HP",   "BP", "Notch",
                                       "Ladd", "Acid", "Comb"};

static const char *g_lfo_names[] = {"Sine", "Tri", "Saw", "Square",
                                    "Rand", "S&H"};

static const char *g_voice_mode_names[] = {"Poly", "Mono", "Legato"};

static const char *g_loop_names[] = {"Off", "Fwd", "Ping", "Rev"};

static const t_eos_param_info g_params[EOS_PART_PARAM_COUNT] = {

    /* Mixer and voice allocation. */
    CONT("AMP LEVEL", 800),
    BIP("PAN", MID),
    ENUM("VOICE MODE", EOS_VOICE_LEGATO, EOS_VOICE_POLY),
    {  "VOICE CAP", 1, EOS_VOICE_COUNT, 4,
      EOS_PFLAG_LOCK | EOS_PFLAG_DISCRETE},
    CONT("GLIDE", 0),

    /* Oscillator 1. */
    ENUM("OSC1 TYPE", EOS_OSC_COUNT - 1, EOS_OSC_ANALOG),
    CONT("OSC1 LEVEL", 800),
    BIP("OSC1 PITCH", MID),
    BIP("OSC1 DETUNE", MID),
    CONT("OSC1 SHAPE", 256),
    CONT("OSC1 FM RATIO", MID),
    CONT("OSC1 FM DEPTH", 0),
    CONT("OSC1 PHASE", 0),

    /* Oscillator 2. */
    ENUM("OSC2 TYPE", EOS_OSC_COUNT - 1, EOS_OSC_ANALOG),
    CONT("OSC2 LEVEL", 500),
    BIP("OSC2 PITCH", MID),
    BIP("OSC2 DETUNE", MID),
    CONT("OSC2 SHAPE", 768),
    CONT("OSC2 FM RATIO", MID),
    CONT("OSC2 FM DEPTH", 0),

    /* Oscillator 3, optional voice expander. */
    ENUM("OSC3 TYPE", EOS_OSC_COUNT - 1, EOS_OSC_OFF),
    CONT("OSC3 LEVEL", 400),
    BIP("OSC3 PITCH", MID),
    BIP("OSC3 DETUNE", MID),
    ENUM("OSC3 MODE", 2, 0),

    /* Filter. */
    ENUM("FILTER TYPE", EOS_FILTER_COUNT - 1, EOS_FILTER_LP),
    CONT("CUTOFF", 800),
    CONT("RESONANCE", 128),
    CONT("DRIVE", 0),
    BIP("KEYTRACK", MID),
    BIP("FILTER EG AMT", 600),

    /* Amp envelope. */
    CONT("AMP ATTACK", 0),
    CONT("AMP DECAY", 400),
    CONT("AMP SUSTAIN", EOS_PARAM_MAX),
    CONT("AMP RELEASE", 200),

    /* Filter envelope. */
    CONT("FILT ATTACK", 0),
    CONT("FILT DECAY", 500),
    CONT("FILT SUSTAIN", 300),
    CONT("FILT RELEASE", 300),

    /* Pitch envelope. */
    CONT("PITCH ATTACK", 0),
    CONT("PITCH DECAY", 300),
    BIP("PITCH DEPTH", MID),

    /* LFOs. */
    ENUM("LFO1 TYPE", EOS_LFO_COUNT - 1, EOS_LFO_SINE),
    CONT("LFO1 RATE", 400),
    CONT("LFO1 DEPTH", 0),
    ENUM("LFO2 TYPE", EOS_LFO_COUNT - 1, EOS_LFO_TRIANGLE),
    CONT("LFO2 RATE", 300),
    CONT("LFO2 DEPTH", 0),

    /* Insert effect. */
    ENUM("IFX TYPE", EOS_FX_COUNT - 1, EOS_FX_NONE),
    CONT("IFX MIX", EOS_PARAM_MAX),
    CONT("IFX PARAM A", 512),
    CONT("IFX PARAM B", 512),
    CONT("IFX PARAM C", 512),

    /* Sampler. */
    {  "SAMPLE SLOT", 0, 63, 0, EOS_PFLAG_ENUM | EOS_PFLAG_DISCRETE},
    CONT("SAMPLE START", 0),
    CONT("SAMPLE END", EOS_PARAM_MAX),
    ENUM("SAMPLE LOOP", 3, 0),
    BIP("SAMPLE TUNE", MID),

    /* Performance. */
    CONT("AMP VELOCITY", 600),
    CONT("MFX SEND", 0),
};

/*----- Extern function implementations ------------------------------*/

const t_eos_param_info *eos_param_info(uint16_t index) {

    if (index >= EOS_PART_PARAM_COUNT) {
        return NULL;
    }

    return &g_params[index];
}

uint16_t eos_param_count(void) { return EOS_PART_PARAM_COUNT; }

uint16_t eos_param_clamp(uint16_t index, int32_t value) {

    const t_eos_param_info *info = eos_param_info(index);

    if (info == NULL) {
        return 0;
    }

    if (value < (int32_t)info->min) {
        return info->min;
    }

    if (value > (int32_t)info->max) {
        return info->max;
    }

    return (uint16_t)value;
}

uint16_t eos_param_default(uint16_t index) {

    const t_eos_param_info *info = eos_param_info(index);

    return (info == NULL) ? 0 : info->def;
}

bool eos_param_is_mod(uint16_t index) {

    const t_eos_param_info *info = eos_param_info(index);

    return (info != NULL) && ((info->flags & EOS_PFLAG_MOD) != 0);
}

bool eos_param_is_bipolar(uint16_t index) {

    const t_eos_param_info *info = eos_param_info(index);

    return (info != NULL) && ((info->flags & EOS_PFLAG_BIPOLAR) != 0);
}

const char *eos_param_name(uint16_t index) {

    const t_eos_param_info *info = eos_param_info(index);

    return (info == NULL) ? "?" : info->name;
}

/**
 * @brief   Human readable name for an enumerated parameter value.
 *
 * Continuous parameters return NULL (render the number instead).
 */
const char *eos_param_value_name(uint16_t index, uint16_t value) {

    switch (index) {

    case EOS_P_OSC1_TYPE:
    case EOS_P_OSC2_TYPE:
    case EOS_P_OSC3_TYPE:
        if (value < (uint16_t)(sizeof(g_osc_names) / sizeof(g_osc_names[0]))) {
            return g_osc_names[value];
        }
        break;

    case EOS_P_FILTER_TYPE:
        if (value <
            (uint16_t)(sizeof(g_filter_names) / sizeof(g_filter_names[0]))) {
            return g_filter_names[value];
        }
        break;

    case EOS_P_LFO1_TYPE:
    case EOS_P_LFO2_TYPE:
        if (value <
            (uint16_t)(sizeof(g_lfo_names) / sizeof(g_lfo_names[0]))) {
            return g_lfo_names[value];
        }
        break;

    case EOS_P_VOICE_MODE:
        if (value < (uint16_t)(sizeof(g_voice_mode_names) /
                               sizeof(g_voice_mode_names[0]))) {
            return g_voice_mode_names[value];
        }
        break;

    case EOS_P_SAMPLE_LOOP:
        if (value <
            (uint16_t)(sizeof(g_loop_names) / sizeof(g_loop_names[0]))) {
            return g_loop_names[value];
        }
        break;

    case EOS_P_IFX_TYPE:
        return eos_fx_name((uint8_t)value);

    case EOS_P_OSC3_MODE:
        switch (value) {
        case 0:
            return "Track";
        case 1:
            return "Sub";
        case 2:
            return "Fifth";
        default:
            return "?";
        }

    default:
        break;
    }

    return NULL;
}

uint16_t eos_param_knob_to_value(uint16_t index, uint8_t knob) {

    const t_eos_param_info *info = eos_param_info(index);

    if (info == NULL) {
        return 0;
    }

    uint32_t span = (uint32_t)(info->max - info->min);

    return (uint16_t)(info->min + (span * knob) / EOS_KNOB_MAX);
}

uint8_t eos_param_value_to_knob(uint16_t index, uint16_t value) {

    const t_eos_param_info *info = eos_param_info(index);

    if (info == NULL) {
        return 0;
    }

    uint32_t span = (uint32_t)(info->max - info->min);

    if (span == 0) {
        return 0;
    }

    uint32_t offset = (value > info->min) ? (value - info->min) : 0;

    return (uint8_t)((offset * EOS_KNOB_MAX) / span);
}

/**
 * @brief   Increment or decrement a parameter by one detent.
 *
 * Continuous parameters move by an amount that takes about 128 detents to
 * cross the range, discrete ones by a single step.
 */
uint16_t eos_param_step(uint16_t index, uint16_t value, int8_t delta) {

    const t_eos_param_info *info = eos_param_info(index);

    if (info == NULL) {
        return 0;
    }

    if ((info->flags & EOS_PFLAG_DISCRETE) != 0) {
        int32_t next = (int32_t)value + delta;
        return eos_param_clamp(index, next);
    }

    int32_t step = (int32_t)((info->max - info->min) / 128);

    if (step < 1) {
        step = 1;
    }

    return eos_param_clamp(index, (int32_t)value + (delta * step));
}

/*----- End of file --------------------------------------------------*/
