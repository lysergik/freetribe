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
 * @file    eos_dsp.h
 *
 * @brief   Types, constants and state the DSP module's files share.
 *
 * `electribeos.c` keeps the per frame render loop and the playhead, and
 * compiles the filter and envelope stages into that unit, because a cross
 * file call per voice per frame is measurable. The oscillator, voice,
 * parameter, effect and shared block code live in their own files and use
 * this header for the state they touch.
 *
 * This header is private to `dsp/src/modules/electribeos`.
 */

#ifndef EOS_DSP_H
#define EOS_DSP_H

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>

#include "eos_fx_engine.h"
#include "eos_pattern.h"
#include "eos_playhead.h"
#include "eos_sample_bank.h"
#include "eos_shared.h"

/*----- Macros -------------------------------------------------------*/

/** How often the filter envelope gain is recomputed, in frames. */
#define EOS_FILTER_EG_CHUNK 64u

/** How often the pitch envelope scale is recomputed, in frames. */
#define EOS_PITCH_EG_CHUNK 8u

#define EOS_KARPLUS_TAPS 512
#define EOS_SYNC_FRAMES 64
#define EOS_TWO_PI 6.28318530718f
#define EOS_NO_VOICE 0xff

/* One cycle of a sine with linear interpolation between the entries. 1024
 * entries is 4.7e-6 of full scale at worst, about -106 dB, for a multiply
 * and an add instead of a library call: the oscillator needs this for every
 * partial of every voice, every sample. */
#define EOS_SINE_BITS 10u
#define EOS_SINE_SIZE (1u << EOS_SINE_BITS)
#define EOS_SINE_GUARD (EOS_SINE_SIZE + 1u)

enum { ENV_IDLE = 0, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t active;
    uint8_t part;
    uint8_t note;
    uint8_t stage;
    uint32_t age;
    uint32_t gate_frames;
    float phase1;
    float phase2;
    float phase3;
    float inc1;
    float inc2;
    float inc3;
    float env;
    float attack_step;
    float decay_step;
    float sustain;
    float release_step;
    float low;
    float band;
    t_eos_sample_head sample; ///< Play head: pointer, bounds and step.
    uint32_t sample_epoch;    ///< Bank generation the head was prepared from.
    float karplus[EOS_KARPLUS_TAPS];
    uint16_t karplus_pos;
    uint32_t noise[3];   ///< State of each slot's noise source, never zero.
    uint16_t karplus_len;   ///< Delay taps at note start.
    float karplus_base;     ///< Period taps at note start, before glide.
    float karplus_fb;       ///< Loop feedback, scaled to the string's length.
    float noise_lp[3];      ///< One pole colour state for each noise slot.
    uint8_t noise_hold[3];  ///< Frames since each noise slot last stepped.
    float gain;
    float pan;
    float glide;      ///< Frequency scale, 1.0 when not gliding.
    float glide_step;
    float fenv;       ///< Filter envelope, 0..1.
    float fatk;
    float fdec;
    float fsus;
    float frel;
    float famount;    ///< -1..1 from FILTER_EG_AMOUNT.
    float fgain;      ///< Filter coefficient after the envelope.
    uint8_t fstage;
    float penv;       ///< Pitch envelope, 0..1.
    float patk;
    float pdec;
    float pscale;     ///< Pitch envelope scale, refreshed in chunks.
    int32_t pdepth;   ///< Signed offset in parameter units.
    uint8_t pstage;
} t_voice;

typedef struct {
    uint16_t param[EOS_PART_PARAM_COUNT];
    float cutoff_g;
    float cutoff_damp;
    float amp;
    uint8_t last_note; ///< Note the part played last, for SLIDE.
    uint8_t have_last;

    /* The parameters a voice reads every sample, in the form it wants them:
     * see eos_dsp_cache_part. */
    uint8_t c_osc1;    ///< Oscillator 1 type.
    uint8_t c_osc2;    ///< Oscillator 2 type.
    uint8_t c_osc3;    ///< Oscillator 3 type.
    uint8_t c_osc3_mode; ///< 0 track, 1 sub, 2 fifth.
    uint8_t c_filter;  ///< Filter model.
    uint8_t c_loop;    ///< Sampler loops rather than a one shot.
    uint8_t c_special; ///< Bit per slot: FM, noise or Karplus on that slot.
    float c_shape1;    ///< 0..1 shapes, depths, levels and pan.
    float c_fm1;
    float c_fm_ratio1; ///< FM ratio, 0.5..8.
    float c_pitch1;    ///< 0..1 pitch control, for the noise rate.
    float c_phase1;    ///< 0..1 start phase.
    float c_level1;
    float c_shape2;
    float c_fm2;
    float c_fm_ratio2;
    float c_pitch2;
    float c_level2;
    float c_pitch3;
    float c_level3;
    float c_pan;
    float c_mfx_send; ///< 0..1 master-effect send.
} t_part;

/*----- Extern variable definitions ----------------------------------*/

extern t_voice g_voice[EOS_VOICE_COUNT];
extern t_part g_part[EOS_PART_COUNT];
extern float g_sine[EOS_SINE_GUARD];

extern t_eos_playhead g_playhead;
extern volatile t_eos_shared *g_shared;

extern uint32_t g_frame_count;
extern uint32_t g_voice_age;
extern uint32_t g_sample_rate;
extern float g_volume;
extern uint8_t g_transport;
extern uint32_t g_last_step;
extern uint32_t g_sample_seq;
extern uint32_t g_seek_seq;
extern float g_lfo[EOS_PART_COUNT][2];
extern t_eos_mod_publish g_mods;
extern float g_mod_pitch[EOS_PART_COUNT];
extern float g_mod_amp[EOS_PART_COUNT];
extern float g_scene_gain[EOS_PART_COUNT];

extern t_eos_sample_bank g_samples;
extern t_eos_master_fx g_master_fx;
extern t_eos_insert_fx g_insert[EOS_PART_COUNT];
extern float g_mfx[6];

/* The module's public entry points are module_*; these are internal to the
 * module and hidden from its exported symbol table. */
#define EOS_DSP_INTERNAL __attribute__((visibility("hidden")))

/*----- Extern function prototypes -----------------------------------*/

/** The shared block, initialized on first use. */
EOS_DSP_INTERNAL volatile t_eos_shared *eos_dsp_shared_block(void);

/** Fill the sine table. */
EOS_DSP_INTERNAL void eos_dsp_osc_init(void);

/** Read the shared block once per control period and apply it. */
EOS_DSP_INTERNAL void eos_dsp_sync_shared(void);

/** Apply the parameter locks the CPU queued for this step. */
EOS_DSP_INTERNAL void eos_dsp_apply_locks(uint32_t step);

/** Start, extend or release the notes of a step. */
EOS_DSP_INTERNAL void eos_dsp_trigger(void *ctx, uint8_t part, uint8_t step,
                                      uint8_t note, uint8_t vel,
                                      uint32_t gate_frames, uint8_t flags,
                                      uint8_t instance, uint8_t instances);

/** Pick the voice slot a new note uses. */
EOS_DSP_INTERNAL int16_t eos_dsp_alloc_voice(uint8_t part, uint8_t note);

/** Initialise a voice for a note. */
EOS_DSP_INTERNAL void eos_dsp_voice_start(t_voice *voice, uint8_t part,
                                          uint8_t note, uint8_t vel,
                                          uint32_t gate_frames, uint32_t step,
                                          uint8_t instance);

/** Move a voice to the release stage. */
EOS_DSP_INTERNAL void eos_dsp_voice_release(t_voice *voice);
EOS_DSP_INTERNAL void eos_dsp_voice_release_all(void);

/** Where the part is inside its pattern, as the matrix sees it. */
EOS_DSP_INTERNAL int16_t eos_dsp_part_step_value(uint8_t part);

/** A parameter as 0..1, with range checks. */
EOS_DSP_INTERNAL float eos_dsp_param_norm(uint8_t part, uint16_t index);

/** Copy the parameters the per frame path reads into plain floats. */
EOS_DSP_INTERNAL void eos_dsp_cache_part(uint8_t part);

/** Filter coefficients from a cutoff value, modulated or not. */
EOS_DSP_INTERNAL void eos_dsp_apply_cutoff(uint8_t part, int32_t cutoff);

/** Refresh everything a parameter write changes. */
EOS_DSP_INTERNAL void eos_dsp_update_coefficients(uint8_t part);

/** Frequency of a note, pitch offset and detune. */
EOS_DSP_INTERNAL float eos_dsp_note_hz(uint8_t note, int16_t pitch,
                                       int16_t detune);

/** Initialise the master and insert effects. */
EOS_DSP_INTERNAL void eos_dsp_fx_init(void);

/** Apply a global effect parameter and reload the master effect. */
EOS_DSP_INTERNAL void eos_dsp_fx_set_global(uint16_t param_index,
                                            int32_t value);

/** Tell the master effect the current tempo. */
EOS_DSP_INTERNAL void eos_dsp_fx_set_tempo(uint32_t tempo_milli);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_DSP_H */
