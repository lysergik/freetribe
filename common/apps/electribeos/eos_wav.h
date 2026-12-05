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
 * @file    eos_wav.h
 *
 * @brief   Import 16 bit PCM WAV files, straight to the DSP.
 *
 * Importing is streaming: the file is read in small chunks, checked into
 * a running CRC, packed into 32 bit words and pushed over the link. A four
 * minute stereo file therefore costs a 512 byte buffer, not eight megabytes
 * of RAM.
 */

#ifndef EOS_WAV_H
#define EOS_WAV_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_sample.h"

/*----- Typedefs -----------------------------------------------------*/

/** Reads exactly `length` bytes or returns non zero. */
typedef int (*t_eos_wav_read)(void *ctx, uint8_t *data, uint32_t length);

typedef struct {
    uint32_t rate;
    uint32_t frames;
    uint32_t data_bytes;
    uint8_t channels;
} t_eos_wav_info;

/*----- Extern function prototypes -----------------------------------*/

int eos_wav_parse(t_eos_wav_read read, void *ctx, t_eos_wav_info *info);

int eos_wav_import(t_eos_wav_read read, void *ctx, t_eos_sample_send send,
                   void *send_ctx, uint32_t dsp_address, uint32_t max_bytes,
                   const char *name, t_eos_sample_header *header);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_WAV_H */
