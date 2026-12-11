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

#define NO_CC EOS_PARAM_NO_CC

#define FIXED(name, lo, hi, def, fl, page, knob, cc)                           \
    {name, (lo), (hi), (def), (fl), (page), (knob), (cc)}
#define CONT(name, def, page, knob, cc)                                        \
    FIXED(name, 0, EOS_PARAM_MAX, def, EOS_PFLAG_MOD | EOS_PFLAG_LOCK, page,  \
          knob, cc)
#define BIP(name, def, page, knob, cc)                                         \
    FIXED(name, 0, EOS_PARAM_MAX, def,                                         \
          EOS_PFLAG_MOD | EOS_PFLAG_LOCK | EOS_PFLAG_BIPOLAR, page, knob, cc)
#define ENUM(name, last, def, page, knob, cc)                                  \
    FIXED(name, 0, (last), def,                                                \
          EOS_PFLAG_ENUM | EOS_PFLAG_LOCK | EOS_PFLAG_DISCRETE, page, knob,   \
          cc)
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

    /* Mixer and voice allocation. The level record carries the fixed last
     * knob, so every page ends on it without a second table. */
    FIXED("AMP LEVEL", 0, EOS_PARAM_MAX, 800,
          EOS_PFLAG_MOD | EOS_PFLAG_LOCK | EOS_PFLAG_LEVEL,
          EOS_PARAM_PAGE_SOUND, 10, 7),
    BIP("PAN", MID, EOS_PARAM_PAGE_SOUND, 0, 10),
    ENUM("VOICE MODE", EOS_VOICE_LEGATO, EOS_VOICE_POLY,
         EOS_PARAM_PAGE_SOUND, 2, NO_CC),
    FIXED("VOICE CAP", 1, EOS_VOICE_COUNT, 4,
          EOS_PFLAG_LOCK | EOS_PFLAG_DISCRETE, EOS_PARAM_PAGE_SOUND, 3,
          NO_CC),
    CONT("GLIDE", 0, EOS_PARAM_PAGE_SOUND, 1, NO_CC),

    /* Oscillator 1. */
    ENUM("OSC1 TYPE", EOS_OSC_COUNT - 1, EOS_OSC_ANALOG, EOS_PARAM_PAGE_OSC1,
         0, NO_CC),
    CONT("OSC1 LEVEL", 800, EOS_PARAM_PAGE_OSC1, 1, NO_CC),
    BIP("OSC1 PITCH", MID, EOS_PARAM_PAGE_OSC1, 2, NO_CC),
    BIP("OSC1 DETUNE", MID, EOS_PARAM_PAGE_OSC1, 3, NO_CC),
    CONT("OSC1 SHAPE", 256, EOS_PARAM_PAGE_OSC1, 4, NO_CC),
    CONT("OSC1 FM RATIO", MID, EOS_PARAM_PAGE_OSC1, 5, NO_CC),
    CONT("OSC1 FM DEPTH", 0, EOS_PARAM_PAGE_OSC1, 6, NO_CC),
    CONT("OSC1 PHASE", 0, EOS_PARAM_PAGE_OSC1, 7, NO_CC),

    /* Oscillator 2. */
    ENUM("OSC2 TYPE", EOS_OSC_COUNT - 1, EOS_OSC_ANALOG, EOS_PARAM_PAGE_OSC1,
         8, NO_CC),
    CONT("OSC2 LEVEL", 500, EOS_PARAM_PAGE_OSC1, 9, NO_CC),
    BIP("OSC2 PITCH", MID, EOS_PARAM_PAGE_OSC2, 0, NO_CC),
    BIP("OSC2 DETUNE", MID, EOS_PARAM_PAGE_OSC2, 1, NO_CC),
    CONT("OSC2 SHAPE", 768, EOS_PARAM_PAGE_OSC2, 2, NO_CC),
    CONT("OSC2 FM RATIO", MID, EOS_PARAM_PAGE_OSC2, 3, NO_CC),
    CONT("OSC2 FM DEPTH", 0, EOS_PARAM_PAGE_OSC2, 4, NO_CC),

    /* Oscillator 3, optional voice expander. */
    ENUM("OSC3 TYPE", EOS_OSC_COUNT - 1, EOS_OSC_OFF, EOS_PARAM_PAGE_OSC2, 5,
         NO_CC),
    CONT("OSC3 LEVEL", 400, EOS_PARAM_PAGE_OSC2, 6, NO_CC),
    BIP("OSC3 PITCH", MID, EOS_PARAM_PAGE_OSC2, 7, NO_CC),
    BIP("OSC3 DETUNE", MID, EOS_PARAM_PAGE_OSC2, 8, NO_CC),
    ENUM("OSC3 MODE", 2, 0, EOS_PARAM_PAGE_OSC2, 9, NO_CC),

    /* Filter. */
    ENUM("FILTER TYPE", EOS_FILTER_COUNT - 1, EOS_FILTER_LP,
         EOS_PARAM_PAGE_SOUND, 4, NO_CC),
    CONT("CUTOFF", 800, EOS_PARAM_PAGE_SOUND, 5, 74),
    CONT("RESONANCE", 128, EOS_PARAM_PAGE_SOUND, 6, 71),
    CONT("DRIVE", 0, EOS_PARAM_PAGE_SOUND, 7, NO_CC),
    BIP("KEYTRACK", MID, EOS_PARAM_PAGE_SOUND, 8, NO_CC),
    BIP("FILTER EG AMT", 600, EOS_PARAM_PAGE_SOUND, 9, 78),

    /* Amp envelope. */
    CONT("AMP ATTACK", 0, EOS_PARAM_PAGE_ENVELOPES, 0, 73),
    CONT("AMP DECAY", 400, EOS_PARAM_PAGE_ENVELOPES, 1, 75),
    CONT("AMP SUSTAIN", EOS_PARAM_MAX, EOS_PARAM_PAGE_ENVELOPES, 2, NO_CC),
    CONT("AMP RELEASE", 200, EOS_PARAM_PAGE_ENVELOPES, 3, 72),

    /* Filter envelope. */
    CONT("FILT ATTACK", 0, EOS_PARAM_PAGE_ENVELOPES, 4, NO_CC),
    CONT("FILT DECAY", 500, EOS_PARAM_PAGE_ENVELOPES, 5, NO_CC),
    CONT("FILT SUSTAIN", 300, EOS_PARAM_PAGE_ENVELOPES, 6, NO_CC),
    CONT("FILT RELEASE", 300, EOS_PARAM_PAGE_ENVELOPES, 7, NO_CC),

    /* Pitch envelope. */
    CONT("PITCH ATTACK", 0, EOS_PARAM_PAGE_ENVELOPES, 8, NO_CC),
    CONT("PITCH DECAY", 300, EOS_PARAM_PAGE_ENVELOPES, 9, NO_CC),
    BIP("PITCH DEPTH", MID, EOS_PARAM_PAGE_MOD, 0, NO_CC),

    /* LFOs. */
    ENUM("LFO1 TYPE", EOS_LFO_COUNT - 1, EOS_LFO_SINE, EOS_PARAM_PAGE_MOD, 2,
         NO_CC),
    CONT("LFO1 RATE", 400, EOS_PARAM_PAGE_MOD, 3, 76),
    CONT("LFO1 DEPTH", 0, EOS_PARAM_PAGE_MOD, 4, 77),
    ENUM("LFO2 TYPE", EOS_LFO_COUNT - 1, EOS_LFO_TRIANGLE,
         EOS_PARAM_PAGE_MOD, 5, NO_CC),
    CONT("LFO2 RATE", 300, EOS_PARAM_PAGE_MOD, 6, NO_CC),
    CONT("LFO2 DEPTH", 0, EOS_PARAM_PAGE_MOD, 7, NO_CC),

    /* Insert effect. */
    ENUM("IFX TYPE", EOS_FX_COUNT - 1, EOS_FX_NONE, EOS_PARAM_PAGE_MOD, 8,
         NO_CC),
    CONT("IFX MIX", EOS_PARAM_MAX, EOS_PARAM_PAGE_MOD, 9, NO_CC),
    CONT("IFX PARAM A", 512, EOS_PARAM_PAGE_SAMPLER, 5, NO_CC),
    CONT("IFX PARAM B", 512, EOS_PARAM_PAGE_SAMPLER, 6, NO_CC),
    CONT("IFX PARAM C", 512, EOS_PARAM_PAGE_SAMPLER, 7, NO_CC),

    /* Sampler. */
    FIXED("SAMPLE SLOT", 0, 63, 0, EOS_PFLAG_ENUM | EOS_PFLAG_DISCRETE,
          EOS_PARAM_PAGE_SAMPLER, 0, NO_CC),
    CONT("SAMPLE START", 0, EOS_PARAM_PAGE_SAMPLER, 1, NO_CC),
    CONT("SAMPLE END", EOS_PARAM_MAX, EOS_PARAM_PAGE_SAMPLER, 2, NO_CC),
    ENUM("SAMPLE LOOP", 3, 0, EOS_PARAM_PAGE_SAMPLER, 3, NO_CC),
    BIP("SAMPLE TUNE", MID, EOS_PARAM_PAGE_SAMPLER, 4, NO_CC),

    /* Performance. */
    CONT("AMP VELOCITY", 600, EOS_PARAM_PAGE_MOD, 1, NO_CC),
    CONT("MFX SEND", EOS_PARAM_MAX, EOS_PARAM_PAGE_SAMPLER, 8, NO_CC),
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

    if (index == EOS_P_IFX_TYPE) {
        if ((value < 0) || (value >= (int32_t)EOS_FX_COUNT)) {
            return EOS_FX_NONE;
        }

        return eos_fx_is_insert((uint8_t)value) ? (uint16_t)value : EOS_FX_NONE;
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

uint8_t eos_param_cc(uint16_t index) {

    const t_eos_param_info *info = eos_param_info(index);

    return (info == NULL) ? EOS_PARAM_NO_CC : info->cc;
}

uint16_t eos_param_by_cc(uint8_t cc) {

    uint16_t i;

    if (cc == EOS_PARAM_NO_CC) {
        return EOS_PARAM_NONE;
    }

    for (i = 0; i < eos_param_count(); i++) {

        const t_eos_param_info *info = eos_param_info(i);

        if ((info != NULL) && (info->cc == cc)) {
            return i;
        }
    }

    return EOS_PARAM_NONE;
}

uint8_t eos_param_nrpn_msb(uint16_t index) {

    if (index >= eos_param_count()) {
        return 0xffu;
    }

    return (uint8_t)(index / EOS_PARAM_NRPN_PER_PAGE);
}

uint8_t eos_param_nrpn_lsb(uint16_t index) {

    if (index >= eos_param_count()) {
        return 0xffu;
    }

    return (uint8_t)(index % EOS_PARAM_NRPN_PER_PAGE);
}

uint16_t eos_param_by_nrpn(uint8_t msb, uint8_t lsb) {

    uint16_t index;

    if ((msb >= EOS_PARAM_NRPN_PAGES) || (lsb >= EOS_PARAM_NRPN_PER_PAGE)) {
        return EOS_PARAM_NONE;
    }

    index = (uint16_t)(((uint16_t)msb * EOS_PARAM_NRPN_PER_PAGE) + lsb);

    return (index < eos_param_count()) ? index : EOS_PARAM_NONE;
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

    if (index == EOS_P_IFX_TYPE) {
        uint32_t slot = ((uint32_t)knob * (EOS_FX_INSERT_COUNT - 1u)) /
                        EOS_KNOB_MAX;

        return eos_fx_insert_type((uint8_t)slot);
    }

    uint32_t span = (uint32_t)(info->max - info->min);

    return (uint16_t)(info->min + (span * knob) / EOS_KNOB_MAX);
}

uint8_t eos_param_value_to_knob(uint16_t index, uint16_t value) {

    const t_eos_param_info *info = eos_param_info(index);

    if (info == NULL) {
        return 0;
    }

    if (index == EOS_P_IFX_TYPE) {
        uint8_t slot = eos_fx_insert_slot((uint8_t)value);

        if (slot == EOS_FX_INSERT_INVALID) {
            slot = 0;
        }

        return (uint8_t)(((uint32_t)slot * EOS_KNOB_MAX) /
                         (EOS_FX_INSERT_COUNT - 1u));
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

    if (index == EOS_P_IFX_TYPE) {
        uint8_t slot = eos_fx_insert_slot((uint8_t)value);

        if (slot == EOS_FX_INSERT_INVALID) {
            slot = 0;
        }

        if (delta > 0) {
            slot = (uint8_t)((slot + 1u) % EOS_FX_INSERT_COUNT);
        } else if (delta < 0) {
            slot = (uint8_t)((slot + EOS_FX_INSERT_COUNT - 1u) %
                             EOS_FX_INSERT_COUNT);
        }

        return eos_fx_insert_type(slot);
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
