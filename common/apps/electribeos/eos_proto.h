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

  This file is copied to the DSP build by the top level Makefile, so it
  must stay free of anything but <stdint.h>. It is the single source of
  truth for anything the CPU and the Blackfin have to agree on.

----------------------------------------------------------------------*/

/**
 * @file    eos_proto.h
 *
 * @brief   Shared CPU/DSP protocol: message ids, module addressing,
 *          parameter ids and enumerations.
 *
 * Parameter values travel as uint16 in the range 0..EOS_PARAM_MAX
 * (10 bit). Everything musical is derived from that scale on the DSP.
 */

#ifndef EOS_PROTO_H
#define EOS_PROTO_H

/*----- Macros -------------------------------------------------------*/

#define EOS_PART_COUNT 16
#define EOS_PAD_COUNT 16
#define EOS_VOICE_COUNT 32
#define EOS_MAX_STEPS 128
#define EOS_MOD_SLOT_COUNT 8
#define EOS_STEP_LOCK_COUNT 8
#define EOS_SCENE_COUNT 8
#define EOS_GAIN_UNITY 255
#define EOS_OSC_SLOTS 3
#define EOS_RATCHET_MAX 4
#define EOS_TICKS_PER_STEP 24

#define EOS_PARAM_MAX 1023
#define EOS_KNOB_MAX 255

#define EOS_SAMPLERATE 48000
#define EOS_AUDIO_FRAMES 1

#define EOS_SONG_MAX 32
#define EOS_SONG_ENTRIES 64
#define EOS_PATTERN_NAME_LEN 16
#define EOS_PART_NAME_LEN 12
#define EOS_SCENE_NAME_LEN 12

/* Module addressing for the Freetribe module protocol. The kernel passes
 * module_id through untouched, so the engine decodes it itself. */
#define EOS_MODULE_PART(part) (0x0100 + ((part) & 0x0f))

/* Global parameter indices on the DSP module. A part parameter is addressed
 * with the part number in the high byte (0x0000..0x0FFF), so the global
 * controls sit at 0xE000 and above where no part can reach them. */
#define EOS_DSP_GLOBAL_MASK 0xf000u
#define EOS_DSP_GLOBAL_BASE 0xe000u
#define EOS_DSP_TRANSPORT_PARAM 0xE000u
#define EOS_DSP_VOLUME_PARAM 0xE001u
#define EOS_DSP_MFX_TYPE_PARAM 0xE002u
#define EOS_DSP_MFX_MIX_PARAM 0xE003u
#define EOS_DSP_MFX_A_PARAM 0xE004u
#define EOS_DSP_MFX_B_PARAM 0xE005u
#define EOS_DSP_MFX_C_PARAM 0xE006u
#define EOS_DSP_MFX_SYNC_PARAM 0xE007u
#define EOS_DSP_TRANSPORT_STOP 0
#define EOS_DSP_TRANSPORT_PLAY 1
#define EOS_MODULE_MASTER 0x0200
#define EOS_MODULE_IS_PART(id) (((id) & 0xff00) == 0x0100)
#define EOS_MODULE_PART_INDEX(id) ((id) & 0x0f)

/* Extended message ids. Appended to the kernel's e_module_msg_id so the
 * existing MODULE_GET/SET_PARAM_VALUE ids keep their values. */
enum eos_module_msg_id {
    EOS_MODULE_SET_PARAM_BLOCK = 5,
    EOS_MODULE_NOTE_EVENT = 6
};

/*----- Enumerations -------------------------------------------------*/

/** Oscillator models. All of them share the same per-voice slot. */
enum eos_osc_type {
    EOS_OSC_OFF = 0,
    EOS_OSC_ANALOG,     ///< Saw / square / triangle, continuously variable.
    EOS_OSC_WAVETABLE,  ///< Shape morphs a sine into its third harmonic.
    EOS_OSC_FM,         ///< 2 operator phase modulation.
    EOS_OSC_PHASE_DIST, ///< Casio style phase distortion.
    EOS_OSC_NOISE,      ///< Filtered noise / percussion source.
    EOS_OSC_SAMPLE,     ///< Sampler playback from the sample pool.
        EOS_OSC_KARPLUS,   ///< Plucked string, 512 tap delay line.
    EOS_OSC_COUNT
};

enum eos_filter_type {
    EOS_FILTER_LP = 0,
    EOS_FILTER_HP,
    EOS_FILTER_BP,
    EOS_FILTER_NOTCH,
    EOS_FILTER_LADDER, ///< 4 pole ladder, drive compensated.
    EOS_FILTER_ACID,   ///< 3 pole with resonance compensation.
    EOS_FILTER_COMB,   ///< Short tuned delay, Karplus friendly.
    EOS_FILTER_COUNT
};

enum eos_lfo_type {
    EOS_LFO_SINE = 0,
    EOS_LFO_TRIANGLE,
    EOS_LFO_SAW,
    EOS_LFO_SQUARE,
    EOS_LFO_RANDOM,
    EOS_LFO_SAMPLE_HOLD,
    EOS_LFO_COUNT
};

enum eos_voice_mode {
    EOS_VOICE_POLY = 0,
    EOS_VOICE_MONO,
    EOS_VOICE_LEGATO
};

/** Insert / master effect models. 16 types, plus bypass. */
enum eos_fx_type {
    EOS_FX_NONE = 0,
    EOS_FX_OVERDRIVE,
    EOS_FX_FOLD,
    EOS_FX_BITCRUSH,
    EOS_FX_DECIMATOR,
    EOS_FX_RING_MOD,
    EOS_FX_CHORUS,
    EOS_FX_FLANGER,
    EOS_FX_PHASER,
    EOS_FX_TREMOLO,
    EOS_FX_DELAY,
    EOS_FX_PINGPONG,
    EOS_FX_TAPE_ECHO,
    EOS_FX_PLATE,
    EOS_FX_HALL,
    EOS_FX_SPRING,
    EOS_FX_COMPRESSOR,
    EOS_FX_COUNT
};

/** Per part parameters. Index order is the wire order; do not reorder. */
enum eos_part_param {
    EOS_P_AMP_LEVEL = 0,
    EOS_P_PAN,
    EOS_P_VOICE_MODE,
    EOS_P_VOICE_CAP,
    EOS_P_GLIDE,

    EOS_P_OSC1_TYPE,
    EOS_P_OSC1_LEVEL,
    EOS_P_OSC1_PITCH,
    EOS_P_OSC1_DETUNE,
    EOS_P_OSC1_SHAPE,
    EOS_P_OSC1_FM_RATIO,
    EOS_P_OSC1_FM_DEPTH,
    EOS_P_OSC1_PHASE,

    EOS_P_OSC2_TYPE,
    EOS_P_OSC2_LEVEL,
    EOS_P_OSC2_PITCH,
    EOS_P_OSC2_DETUNE,
    EOS_P_OSC2_SHAPE,
    EOS_P_OSC2_FM_RATIO,
    EOS_P_OSC2_FM_DEPTH,

    EOS_P_OSC3_TYPE,
    EOS_P_OSC3_LEVEL,
    EOS_P_OSC3_PITCH,
    EOS_P_OSC3_DETUNE,
    EOS_P_OSC3_MODE,

    EOS_P_FILTER_TYPE,
    EOS_P_CUTOFF,
    EOS_P_RESONANCE,
    EOS_P_DRIVE,
    EOS_P_KEYTRACK,
    EOS_P_FILTER_EG_AMOUNT,

    EOS_P_AMP_ATTACK,
    EOS_P_AMP_DECAY,
    EOS_P_AMP_SUSTAIN,
    EOS_P_AMP_RELEASE,

    EOS_P_FILTER_ATTACK,
    EOS_P_FILTER_DECAY,
    EOS_P_FILTER_SUSTAIN,
    EOS_P_FILTER_RELEASE,

    EOS_P_PITCH_ATTACK,
    EOS_P_PITCH_DECAY,
    EOS_P_PITCH_DEPTH,

    EOS_P_LFO1_TYPE,
    EOS_P_LFO1_RATE,
    EOS_P_LFO1_DEPTH,
    EOS_P_LFO2_TYPE,
    EOS_P_LFO2_RATE,
    EOS_P_LFO2_DEPTH,

    EOS_P_IFX_TYPE,
    EOS_P_IFX_MIX,
    EOS_P_IFX_A,
    EOS_P_IFX_B,
    EOS_P_IFX_C,

    EOS_P_SAMPLE_SLOT,
    EOS_P_SAMPLE_START,
    EOS_P_SAMPLE_END,
    EOS_P_SAMPLE_LOOP,
    EOS_P_SAMPLE_TUNE,

    EOS_P_AMP_VELOCITY,
    EOS_P_MFX_SEND,

    EOS_PART_PARAM_COUNT
};

/** Master (global) effect parameters. */
enum eos_master_param {
    EOS_M_FX_TYPE = 0,
    EOS_M_FX_MIX,
    EOS_M_FX_A,
    EOS_M_FX_B,
    EOS_M_FX_C,
    EOS_M_TEMPO_SYNC,
    EOS_MASTER_PARAM_COUNT
};

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PROTO_H */
