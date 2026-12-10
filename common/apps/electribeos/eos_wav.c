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
 * @file    eos_wav.c
 *
 * @brief   RIFF walking and streaming import.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_wav.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_WAV_PCM 1
#define EOS_WAV_CHUNK_PAD 1
#define EOS_WAV_BUFFER 512

/*----- Static function prototypes -----------------------------------*/

static uint32_t _le32(const uint8_t *in);
static int _skip(t_eos_wav_read read, void *ctx, uint32_t length);
static bool _id_is(const uint8_t *id, const char *name);

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Walk the chunks up to the PCM data.
 *
 * Chunks before `data` are skipped, so a LIST or fact chunk does not stop
 * the import. Everything that is not 16 bit PCM is refused: converting on
 * the fly would double the work on a link that is already the bottleneck.
 */
int eos_wav_parse(t_eos_wav_read read, void *ctx, t_eos_wav_info *info) {

    uint8_t header[12];
    uint8_t chunk[8];
    bool have_fmt = false;

    if ((read == 0) || (info == 0)) {
        return -1;
    }

    if (read(ctx, header, sizeof(header)) != 0) {
        return -2;
    }

    if (!_id_is(&header[0], "RIFF") || !_id_is(&header[8], "WAVE")) {
        return -3;
    }

    for (;;) {

        uint32_t size;

        if (read(ctx, chunk, sizeof(chunk)) != 0) {
            return -3;
        }

        size = _le32(&chunk[4]);

        if (_id_is(chunk, "fmt ")) {

            uint8_t format[16];

            if (size < sizeof(format)) {
                return -4;
            }

            if (read(ctx, format, sizeof(format)) != 0) {
                return -4;
            }

            if ((format[0] | (format[1] << 8)) != EOS_WAV_PCM) {
                return -4;
            }

            info->channels = format[2];

            if ((info->channels != 1) && (info->channels != 2)) {
                return -5;
            }

            if ((format[14] | (format[15] << 8)) != 16) {
                return -5;
            }

            info->rate = _le32(&format[4]);

            if (info->rate == 0) {
                return -5;
            }

            have_fmt = true;

            if ((size - sizeof(format)) > 0) {
                if (_skip(read, ctx, size - sizeof(format)) != 0) {
                    return -6;
                }
            }

        } else if (_id_is(chunk, "data")) {

            if (!have_fmt) {
                return -6;
            }

            /* The data must hold whole 16 bit frames, or the import would
             * send a partial frame past the arena allocation. */
            if ((size == 0) ||
                ((size % (uint32_t)(info->channels * 2u)) != 0)) {
                return -6;
            }

            info->data_bytes = size;
            info->frames = size / (uint32_t)(info->channels * 2);

            if (info->frames == 0) {
                return -6;
            }

            return 0;

        } else {

            if (_skip(read, ctx, size) != 0) {
                return -6;
            }
        }

        /* Chunks are word aligned by the RIFF rules. */
        if ((size & 1u) != 0) {
            if (_skip(read, ctx, 1) != 0) {
                return -6;
            }
        }
    }
}

int eos_wav_import(t_eos_wav_read read, void *ctx, t_eos_sample_send send,
                   void *send_ctx, uint32_t dsp_address, uint32_t max_bytes,
                   const char *name, t_eos_sample_header *header) {

    uint8_t buffer[EOS_WAV_BUFFER];
    uint32_t crc_state;
    uint32_t uploaded = 0;
    uint32_t limit;
    t_eos_wav_info info;

    if ((read == 0) || (send == 0) || (header == 0)) {
        return -1;
    }

    memset(&info, 0, sizeof(info));

    if (eos_wav_parse(read, ctx, &info) != 0) {
        return -2;
    }

    limit = info.data_bytes;

    if ((max_bytes != 0) && (limit > max_bytes)) {
        limit = max_bytes - (max_bytes % 4u);
    }

    crc_state = eos_sample_crc_begin();

    while (uploaded < limit) {

        uint32_t wanted = limit - uploaded;
        uint32_t words[EOS_WAV_BUFFER / 4];
        uint32_t word_count;

        if (wanted > EOS_WAV_BUFFER) {
            wanted = EOS_WAV_BUFFER;
        }

        if (read(ctx, buffer, wanted) != 0) {
            return -3;
        }

        crc_state = eos_sample_crc_update(crc_state, (const int16_t *)buffer,
                                          wanted / 2u);

        word_count = 0;

        {
            uint32_t i = 0;

            for (; i + 3u < wanted; i += 4u) {
                words[word_count] =
                    (uint32_t)buffer[i] | ((uint32_t)buffer[i + 1] << 8) |
                    ((uint32_t)buffer[i + 2] << 16) |
                    ((uint32_t)buffer[i + 3] << 24);
                word_count++;
            }

            /* Mono with an odd frame count ends in a half word. Pad the last
             * word with zeros, as eos_sample_upload does, or the final sample
             * never reaches DSP memory. */
            if (i < wanted) {

                uint32_t word = 0;

                for (uint32_t b = 0; (b < 4u) && ((i + b) < wanted); b++) {
                    word |= (uint32_t)buffer[i + b] << (b * 8u);
                }

                words[word_count] = word;
                word_count++;
            }
        }

        if (!send(send_ctx, dsp_address + uploaded, words,
                  (uint16_t)word_count)) {
            return -4;
        }

        uploaded += wanted;
    }

    memset(header, 0, sizeof(*header));

    header->magic = EOS_SAMPLE_MAGIC;
    header->version = EOS_SAMPLE_VERSION;
    header->channels = info.channels;
    header->root_note = 60;
    header->rate = info.rate;
    header->frames = uploaded / (uint32_t)(info.channels * 2);
    header->loop_start = 0;
    header->loop_end = header->frames;
    header->crc = eos_sample_crc_final(crc_state);

    if (name != 0) {
        for (uint32_t i = 0; (i < EOS_SAMPLE_NAME_LEN - 1u) && (name[i] != '\0');
             i++) {
            header->name[i] = name[i];
        }
    }

    return (int)uploaded;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _le32(const uint8_t *in) {

    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static int _skip(t_eos_wav_read read, void *ctx, uint32_t length) {

    uint8_t scratch[32];

    while (length > 0) {

        uint32_t step = (length > sizeof(scratch)) ? sizeof(scratch) : length;

        if (read(ctx, scratch, step) != 0) {
            return -1;
        }

        length -= step;
    }

    return 0;
}

static bool _id_is(const uint8_t *id, const char *name) {

    return (id[0] == (uint8_t)name[0]) && (id[1] == (uint8_t)name[1]) &&
           (id[2] == (uint8_t)name[2]) && (id[3] == (uint8_t)name[3]);
}

/*----- End of file --------------------------------------------------*/
