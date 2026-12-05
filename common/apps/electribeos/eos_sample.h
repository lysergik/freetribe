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
 * @file    eos_sample.h
 *
 * @brief   Sample format and the upload path to the DSP.
 *
 * User samples are 16 bit PCM, mono or stereo, with a small header so a
 * card can be examined without the firmware. Uploading copies the PCM into
 * the DSP's memory over the high bandwidth link in fixed size chunks; the
 * sender is injected, so the whole path can be exercised on the host and
 * resumed after a refused chunk.
 */

#ifndef EOS_SAMPLE_H
#define EOS_SAMPLE_H

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

#define EOS_SAMPLE_MAGIC 0x53534f45u ///< "EOSS" little endian.
#define EOS_SAMPLE_VERSION 1
#define EOS_SAMPLE_NAME_LEN 16
#define EOS_SAMPLE_CHUNK_WORDS 1024 ///< 4 KiB per transfer.
#define EOS_SAMPLE_MAX_FRAMES (1024u * 1024u)

/*----- Typedefs -----------------------------------------------------*/

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint8_t channels; ///< 1 or 2.
    uint8_t root_note;
    uint32_t rate;
    uint32_t frames;
    uint32_t loop_start;
    uint32_t loop_end;
    uint32_t crc; ///< CRC32 over the interleaved 16 bit samples.
    char name[EOS_SAMPLE_NAME_LEN];
} t_eos_sample_header;

/** Header plus the values it describes. */
typedef struct {
    t_eos_sample_header header;
    const int16_t *pcm;
    uint32_t samples; ///< Total interleaved sample count.
} t_eos_sample;

/** Hands one chunk to the link. Returns false when the link is busy. */
typedef bool (*t_eos_sample_send)(void *ctx, uint32_t dsp_address,
                                  const uint32_t *words, uint16_t count);

/*----- Extern function prototypes -----------------------------------*/

uint32_t eos_sample_crc(const int16_t *pcm, uint32_t samples);

/* Streaming CRC, for sources that arrive in chunks. */
uint32_t eos_sample_crc_begin(void);
uint32_t eos_sample_crc_update(uint32_t state, const int16_t *pcm,
                               uint32_t samples);
uint32_t eos_sample_crc_final(uint32_t state);

int eos_sample_header_write(uint8_t *out, uint32_t size,
                            const t_eos_sample_header *header);

int eos_sample_header_read(const uint8_t *in, uint32_t size,
                           t_eos_sample_header *header);

bool eos_sample_verify(const t_eos_sample *sample);

uint32_t eos_sample_upload(t_eos_sample_send send, void *ctx,
                           uint32_t dsp_address, const int16_t *pcm,
                           uint32_t samples);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SAMPLE_H */
