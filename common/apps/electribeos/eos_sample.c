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
 * @file    eos_sample.c
 *
 * @brief   Header packing, CRC and chunked upload.
 *
 * The link takes 32 bit words, so two 16 bit samples travel in one word.
 * A chunk that the link refuses stops the upload where it is; the caller
 * retries from the returned byte offset instead of restarting the sample.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_sample.h"

/*----- Static function prototypes -----------------------------------*/

static void _put_u16(uint8_t *out, uint16_t value);
static void _put_u32(uint8_t *out, uint32_t value);
static uint16_t _get_u16(const uint8_t *in);
static uint32_t _get_u32(const uint8_t *in);

/*----- Extern function implementations ------------------------------*/

uint32_t eos_sample_crc_begin(void) {

    return 0xffffffffu;
}

uint32_t eos_sample_crc_update(uint32_t state, const int16_t *pcm,
                               uint32_t samples) {

    uint32_t crc = state;
    uint32_t i;

    if (pcm == 0) {
        return crc;
    }

    for (i = 0; i < samples; i++) {

        uint16_t value = (uint16_t)pcm[i];
        uint8_t byte;

        for (byte = 0; byte < 2; byte++) {

            uint8_t data = (uint8_t)((value >> (byte * 8)) & 0xff);
            uint8_t bit;

            crc ^= data;

            for (bit = 0; bit < 8; bit++) {
                crc = (crc & 1u) ? ((crc >> 1) ^ 0xedb88320u) : (crc >> 1);
            }
        }
    }

    return crc;
}

uint32_t eos_sample_crc_final(uint32_t state) {

    return ~state;
}

uint32_t eos_sample_crc(const int16_t *pcm, uint32_t samples) {

    return eos_sample_crc_final(
        eos_sample_crc_update(eos_sample_crc_begin(), pcm, samples));
}

int eos_sample_header_write(uint8_t *out, uint32_t size,
                            const t_eos_sample_header *header) {

    if ((out == 0) || (header == 0) || (size < sizeof(t_eos_sample_header))) {
        return -1;
    }

    _put_u32(&out[0], header->magic);
    _put_u16(&out[4], header->version);
    out[6] = header->channels;
    out[7] = header->root_note;
    _put_u32(&out[8], header->rate);
    _put_u32(&out[12], header->frames);
    _put_u32(&out[16], header->loop_start);
    _put_u32(&out[20], header->loop_end);
    _put_u32(&out[24], header->crc);
    memcpy(&out[28], header->name, EOS_SAMPLE_NAME_LEN);

    return (int)sizeof(t_eos_sample_header);
}

int eos_sample_header_read(const uint8_t *in, uint32_t size,
                           t_eos_sample_header *header) {

    if ((in == 0) || (header == 0) || (size < sizeof(t_eos_sample_header))) {
        return -1;
    }

    header->magic = _get_u32(&in[0]);
    header->version = _get_u16(&in[4]);
    header->channels = in[6];
    header->root_note = in[7];
    header->rate = _get_u32(&in[8]);
    header->frames = _get_u32(&in[12]);
    header->loop_start = _get_u32(&in[16]);
    header->loop_end = _get_u32(&in[20]);
    header->crc = _get_u32(&in[24]);
    memcpy(header->name, &in[28], EOS_SAMPLE_NAME_LEN);

    if (header->magic != EOS_SAMPLE_MAGIC) {
        return -2;
    }

    if (header->version != EOS_SAMPLE_VERSION) {
        return -3;
    }

    if ((header->channels != 1) && (header->channels != 2)) {
        return -4;
    }

    if ((header->frames == 0) || (header->frames > EOS_SAMPLE_MAX_FRAMES)) {
        return -5;
    }

    if ((header->loop_end > header->frames) ||
        (header->loop_start > header->loop_end)) {
        return -6;
    }

    return 0;
}

bool eos_sample_verify(const t_eos_sample *sample) {

    if ((sample == 0) || (sample->pcm == 0)) {
        return false;
    }

    if (sample->samples <
        ((uint32_t)sample->header.frames * sample->header.channels)) {
        return false;
    }

    return eos_sample_crc(sample->pcm, sample->samples) == sample->header.crc;
}

/**
 * @brief   Copy PCM to the DSP, one 4 KiB chunk at a time.
 *
 * @return  Bytes accepted, which is a multiple of four. Less than the whole
 *          sample means the link refused a chunk and the caller should
 *          retry from there.
 */
uint32_t eos_sample_upload(t_eos_sample_send send, void *ctx,
                           uint32_t dsp_address, const int16_t *pcm,
                           uint32_t samples) {

    uint32_t offset = 0;

    if ((send == 0) || (pcm == 0) || (samples == 0)) {
        return 0;
    }

    while (offset < samples) {

        uint32_t words[EOS_SAMPLE_CHUNK_WORDS];
        uint32_t word_count = 0;
        uint32_t i;

        for (i = 0; (i < EOS_SAMPLE_CHUNK_WORDS * 2u) && ((offset + i) < samples);
             i += 2u) {

            uint16_t low = (uint16_t)pcm[offset + i];
            uint16_t high = ((offset + i + 1u) < samples)
                                ? (uint16_t)pcm[offset + i + 1u]
                                : 0u;

            words[word_count] = ((uint32_t)high << 16) | low;
            word_count++;
        }

        if (!send(ctx, dsp_address + offset * 2u, words,
                  (uint16_t)word_count)) {
            return offset * 2u;
        }

        offset += i;
    }

    return offset * 2u;
}

/*----- Static function implementations ------------------------------*/

static void _put_u16(uint8_t *out, uint16_t value) {

    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
}

static void _put_u32(uint8_t *out, uint32_t value) {

    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
    out[2] = (uint8_t)((value >> 16) & 0xff);
    out[3] = (uint8_t)((value >> 24) & 0xff);
}

static uint16_t _get_u16(const uint8_t *in) {

    return (uint16_t)(in[0] | ((uint16_t)in[1] << 8));
}

static uint32_t _get_u32(const uint8_t *in) {

    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

/*----- End of file --------------------------------------------------*/
