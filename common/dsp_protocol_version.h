#ifndef DSP_PROTOCOL_VERSION_H
#define DSP_PROTOCOL_VERSION_H

/**
 * @file    dsp_protocol_version.h
 *
 * @brief   Version of the CPU to DSP message protocol.
 *
 * The CPU and the DSP are two images from two compilers, so a message layout
 * change is a change on both sides. The number lives here, in one place, and
 * both sides read it. The DSP puts it in SYSTEM_READY and the CPU refuses a
 * DSP that answers with another number, instead of running a protocol the
 * two halves do not share.
 *
 * Bump this when a message layout or an enum order changes.
 */

#define DSP_PROTOCOL_VERSION 1u

#endif
