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
 * @file    test_sample.c
 *
 * @brief   Sample bank, arena, WAV import and sample read checks.
 *
 * Moved out of test_eos.c unchanged when the suite was split by concern.
 */

#include "test_host.h"


/*----- Sample bank, arena, WAV import and sample reads ---------------*/


static uint32_t g_up_chunks;
static uint32_t g_up_bytes;
static uint32_t g_up_address;
static uint32_t g_up_allow = 0xffffffffu;

static bool _upload_sink(void *ctx, uint32_t address, const uint32_t *words,
                         uint16_t count) {

    (void)ctx;
    (void)words;

    if (g_up_chunks >= g_up_allow) {
        return false;
    }

    g_up_chunks++;
    g_up_bytes += (uint32_t)count * 4u;
    g_up_address = address;

    return true;
}

static void test_sample(void) {

    static int16_t pcm[3000];
    uint8_t bytes[sizeof(t_eos_sample_header)];
    t_eos_sample_header header;
    t_eos_sample_header parsed;
    t_eos_sample sample;
    uint32_t i;

    for (i = 0; i < 3000; i++) {
        pcm[i] = (int16_t)(i * 7);
    }

    memset(&header, 0, sizeof(header));
    header.magic = EOS_SAMPLE_MAGIC;
    header.version = EOS_SAMPLE_VERSION;
    header.channels = 1;
    header.root_note = 60;
    header.rate = 48000;
    header.frames = 3000;
    header.loop_start = 100;
    header.loop_end = 2900;
    header.crc = eos_sample_crc(pcm, 3000);
    memcpy(header.name, "KICK", 4);

    check(sizeof(t_eos_sample_header) == 44, "header is 44 bytes", __LINE__);
    check(eos_sample_header_write(bytes, sizeof(bytes), &header) == 44,
          "header writes", __LINE__);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == 0,
          "header reads", __LINE__);
    check(parsed.magic == header.magic, "magic survives", __LINE__);
    check(parsed.frames == 3000, "frames survive", __LINE__);
    check(parsed.rate == 48000, "rate survives", __LINE__);
    check(memcmp(parsed.name, "KICK", 4) == 0, "name survives", __LINE__);

    sample.header = parsed;
    sample.pcm = pcm;
    sample.samples = 3000;
    check(eos_sample_verify(&sample), "crc verifies", __LINE__);

    parsed.crc ^= 1u;
    sample.header = parsed;
    check(!eos_sample_verify(&sample), "bad crc rejected", __LINE__);
    parsed.crc ^= 1u;

    /* Header validation rejects what the engine cannot play. */
    bytes[0] = 0;
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -2,
          "bad magic", __LINE__);

    eos_sample_header_write(bytes, sizeof(bytes), &header);
    header.channels = 3;
    eos_sample_header_write(bytes, sizeof(bytes), &header);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -4,
          "bad channels", __LINE__);

    header.channels = 1;
    header.frames = 0;
    eos_sample_header_write(bytes, sizeof(bytes), &header);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -5,
          "no frames", __LINE__);

    header.frames = 3000;
    header.loop_end = 4000;
    eos_sample_header_write(bytes, sizeof(bytes), &header);
    check(eos_sample_header_read(bytes, sizeof(bytes), &parsed) == -6,
          "loop past end", __LINE__);

    /* Upload: 3000 samples is 6000 bytes, in 4096 and 1904 byte chunks. */
    g_up_chunks = 0;
    g_up_bytes = 0;
    g_up_allow = 0xffffffffu;
    check(eos_sample_upload(_upload_sink, 0, 0x100000, pcm, 3000) == 6000,
          "upload covers the sample", __LINE__);
    check(g_up_chunks == 2, "two chunks", __LINE__);
    check(g_up_bytes == 6000, "chunk bytes add up", __LINE__);
    check(g_up_address == 0x101000, "second chunk address", __LINE__);

    /* An odd sample count is padded to a whole word. */
    g_up_chunks = 0;
    check(eos_sample_upload(_upload_sink, 0, 0x200000, pcm, 3) == 8,
          "odd count padded", __LINE__);
    check(g_up_chunks == 1, "one padded chunk", __LINE__);

    /* A refused chunk stops the upload where it is. */
    g_up_chunks = 0;
    g_up_allow = 1;
    check(eos_sample_upload(_upload_sink, 0, 0x300000, pcm, 3000) == 4096,
          "refused chunk stops upload", __LINE__);
    check(g_up_chunks == 1, "only one chunk accepted", __LINE__);

    g_up_allow = 0xffffffffu;
    check(eos_sample_upload(_upload_sink, 0, 0x300000 + 4096, pcm + 2048,
                            952) == 1904,
          "upload resumes", __LINE__);
}

static void test_sample_bank(void) {

    static t_eos_sample_bank bank;
    static int16_t mono[16];
    static int16_t stereo[16];
    uint32_t i;

    for (i = 0; i < 16; i++) {
        mono[i] = (int16_t)(i * 1000);
    }

    for (i = 0; i < 8; i++) {
        stereo[i * 2] = (int16_t)(i * 1000);
        stereo[(i * 2) + 1] = (int16_t)(-(int16_t)i * 1000);
    }

    eos_sample_bank_init(&bank);
    check(!eos_sample_bank_used(&bank, 0), "bank starts empty", __LINE__);

    check(eos_sample_bank_set(&bank, 0, mono, 16, 48000, 4, 12, 1, 60),
          "slot set", __LINE__);
    check(eos_sample_bank_used(&bank, 0), "slot used", __LINE__);

    check(fabsf(eos_sample_bank_read(&bank, 0, 0, 0.0f, false)) < 1e-6f,
          "first frame", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 0, 0, 2.5f, false) -
                (2500.0f / 32768.0f)) < 1e-4f,
          "interpolates between frames", __LINE__);

    /* Looping wraps inside the loop points: 13 is 5 in a 4..12 loop. */
    check(fabsf(eos_sample_bank_read(&bank, 0, 0, 13.0f, true) -
                (5000.0f / 32768.0f)) < 1e-4f,
          "loop wraps", __LINE__);
    check(eos_sample_bank_read(&bank, 0, 0, 20.0f, false) == 0.0f,
          "past the end is silent", __LINE__);

    /* Zero loop end means the whole sample loops. */
    check(eos_sample_bank_set(&bank, 1, mono, 16, 48000, 0, 0, 1, 60),
          "open loop set", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 1, 0, 15.5f, true)) > 1e-4f,
          "open loop reads", __LINE__);

    /* Geometry that would read another sample is refused. */
    check(!eos_sample_bank_set(&bank, 2, mono, 16, 48000, 10, 5, 1, 60),
          "loop inverted refused", __LINE__);
    check(!eos_sample_bank_set(&bank, 2, mono, 16, 48000, 0, 17, 1, 60),
          "loop past end refused", __LINE__);
    check(!eos_sample_bank_set(&bank, 2, mono, 0, 48000, 0, 0, 1, 60),
          "empty sample refused", __LINE__);
    check(!eos_sample_bank_set(&bank, 2, mono, 16, 48000, 0, 16, 3, 60),
          "bad channels refused", __LINE__);

    /* Stereo keeps its channels apart. */
    check(eos_sample_bank_set(&bank, 3, stereo, 8, 48000, 0, 8, 2, 60),
          "stereo set", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 3, 0, 4.0f, false) -
                (4000.0f / 32768.0f)) < 1e-4f,
          "left channel", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 3, 1, 4.0f, false) +
                (4000.0f / 32768.0f)) < 1e-4f,
          "right channel", __LINE__);

    eos_sample_bank_clear(&bank, 0);
    check(!eos_sample_bank_used(&bank, 0), "slot cleared", __LINE__);
    check(!eos_sample_bank_used(&bank, EOS_SAMPLE_BANK_SLOTS),
          "slot range checked", __LINE__);
    check(eos_sample_bank_read(&bank, 0, 0, 0.0f, false) == 0.0f,
          "empty slot silent", __LINE__);
}

static void test_sample_arena(void) {

    static t_eos_sample_registry registry;
    static t_eos_sample_bank bank;
    static int16_t arena[4096];
    t_eos_sample_header header;
    uint32_t first;
    uint32_t second;
    uint32_t i;

    memset(&header, 0, sizeof(header));
    header.magic = EOS_SAMPLE_MAGIC;
    header.version = EOS_SAMPLE_VERSION;
    header.channels = 1;
    header.rate = 48000;
    header.frames = 100;
    header.loop_end = 100;
    header.root_note = 60;

    check(eos_sample_bytes(&header) == 200, "bytes are word aligned",
          __LINE__);

    eos_sample_registry_init(&registry);
    check(registry.seq == 1, "init bumps the sequence", __LINE__);

    first = eos_sample_arena_alloc(&registry, 200);
    check(first == 4, "first sample starts after the guard word", __LINE__);
    check(eos_sample_register(&registry, 0, &header, first), "registers",
          __LINE__);
    check(registry.seq == 2, "register bumps the sequence", __LINE__);

    second = eos_sample_arena_alloc(&registry, 200);
    check(second == 204, "second sample packs after the first", __LINE__);

    /* Freeing the first sample lets the next one reuse the gap. */
    eos_sample_unregister(&registry, 0);
    check(eos_sample_arena_alloc(&registry, 200) == 4, "gap is reused",
          __LINE__);

    check(eos_sample_arena_alloc(&registry, EOS_SAMPLE_ARENA_BYTES) == 0,
          "oversize refused", __LINE__);
    check(!eos_sample_register(&registry, 0, &header, 0), "offset 0 refused",
          __LINE__);
    check(!eos_sample_register(&registry, 0, &header, EOS_SAMPLE_ARENA_BYTES),
          "past the arena refused", __LINE__);

    /* Bank rebuilding reads the PCM at its offset in the arena. */
    eos_sample_registry_init(&registry);
    header.frames = 16;
    header.loop_end = 16;

    for (i = 0; i < 16; i++) {
        arena[2 + i] = (int16_t)(i * 1000);
    }

    check(eos_sample_register(&registry, 5, &header, 4), "register at offset 4",
          __LINE__);

    /* Root is per sample; changing it republishes the registry. */
    {
        uint32_t seq = registry.seq;

        check(eos_sample_set_root(&registry, 5, 48),
              "a registered root changes", __LINE__);
        check(registry.entry[5].root == 48, "the root is stored", __LINE__);
        check(registry.seq == (seq + 1u), "the root change publishes",
              __LINE__);
        check(!eos_sample_set_root(&registry, 4, 60),
              "an empty slot refuses a root", __LINE__);
        check(!eos_sample_set_root(&registry, 5, 128),
              "a root above MIDI range is refused", __LINE__);
        check(!eos_sample_set_root(&registry, EOS_SAMPLE_REGISTRY_SLOTS, 60),
              "a slot past the registry is refused", __LINE__);
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_apply(&bank, &registry, arena) == 1,
          "one slot applied", __LINE__);
    check(eos_sample_bank_used(&bank, 5), "applied slot is used", __LINE__);
    check(fabsf(eos_sample_bank_read(&bank, 5, 0, 3.0f, false) -
                (3000.0f / 32768.0f)) < 1e-4f,
          "applied slot reads its PCM", __LINE__);
    check(!eos_sample_bank_used(&bank, 0), "unused slot stays empty", __LINE__);
}

typedef struct {
    const uint8_t *data;
    uint32_t length;
    uint32_t pos;
} t_mem_source;

static int _mem_read(void *ctx, uint8_t *out, uint32_t length) {

    t_mem_source *source = (t_mem_source *)ctx;

    if ((source->pos + length) > source->length) {
        return -1;
    }

    memcpy(out, &source->data[source->pos], length);
    source->pos += length;

    return 0;
}

static void _put_le16(uint8_t *out, uint16_t value) {

    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
}

static void _put_le32(uint8_t *out, uint32_t value) {

    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
    out[2] = (uint8_t)((value >> 16) & 0xff);
    out[3] = (uint8_t)((value >> 24) & 0xff);
}

static uint32_t _make_wav(uint8_t *out, uint32_t frames, uint8_t channels,
                          uint8_t bits, uint32_t extra_chunk) {

    uint32_t data_bytes = frames * channels * 2u;
    uint32_t total = 12u + 24u + data_bytes + extra_chunk;
    uint32_t pos = 0;
    uint32_t i;

    memcpy(&out[pos], "RIFF", 4);
    _put_le32(&out[pos + 4], total - 8u);
    memcpy(&out[pos + 8], "WAVE", 4);
    pos += 12;

    memcpy(&out[pos], "fmt ", 4);
    _put_le32(&out[pos + 4], 16);
    _put_le16(&out[pos + 8], 1);
    _put_le16(&out[pos + 10], channels);
    _put_le32(&out[pos + 12], 48000);
    _put_le32(&out[pos + 16], 48000u * channels * 2u);
    _put_le16(&out[pos + 20], (uint16_t)(channels * 2u));
    _put_le16(&out[pos + 22], bits);
    pos += 24;

    if (extra_chunk != 0) {
        memcpy(&out[pos], "LIST", 4);
        _put_le32(&out[pos + 4], extra_chunk - 8u);
        memset(&out[pos + 8], 0, extra_chunk - 8u);
        pos += extra_chunk;
    }

    memcpy(&out[pos], "data", 4);
    _put_le32(&out[pos + 4], data_bytes);
    pos += 8;

    for (i = 0; i < data_bytes; i += 2u) {
        _put_le16(&out[pos + i], (uint16_t)((i / 2u) * 11u));
    }

    return pos + data_bytes;
}

static uint32_t g_wav_sent_bytes;
static uint32_t g_wav_words;
static uint32_t g_wav_first_word;
static uint32_t g_wav_last_word;

static bool _wav_sink(void *ctx, uint32_t address, const uint32_t *words,
                      uint16_t count) {

    (void)ctx;
    (void)address;

    if (g_wav_words == 0) {
        g_wav_first_word = words[0];
    }

    if (count > 0) {
        g_wav_last_word = words[count - 1];
    }

    g_wav_words += count;
    g_wav_sent_bytes += (uint32_t)count * 4u;

    return true;
}

static void test_wav(void) {

    static uint8_t wav[4096];
    static int16_t pcm[1000];
    t_mem_source source;
    t_eos_wav_info info;
    t_eos_sample_header header;
    uint32_t length;
    uint32_t i;

    length = _make_wav(wav, 1000, 1, 16, 0);
    check(length == 44u + 2000u, "canonical wav size", __LINE__);

    source.data = wav;
    source.length = length;
    source.pos = 0;

    check(eos_wav_parse(_mem_read, &source, &info) == 0, "wav parses", __LINE__);
    check(info.rate == 48000, "rate", __LINE__);
    check(info.channels == 1, "channels", __LINE__);
    check(info.frames == 1000, "frames", __LINE__);
    check(info.data_bytes == 2000, "data bytes", __LINE__);

    /* A LIST chunk before the data must be skipped, not mistaken for PCM. */
    length = _make_wav(wav, 100, 1, 16, 18);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == 0, "list chunk skipped",
          __LINE__);
    check(info.frames == 100, "frames after list", __LINE__);

    /* Formats the engine cannot play are refused. */
    length = _make_wav(wav, 100, 1, 8, 0);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -5, "8 bit refused",
          __LINE__);

    length = _make_wav(wav, 100, 3, 16, 0);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -5, "3 channels refused",
          __LINE__);

    wav[0] = 'X';
    length = _make_wav(wav, 100, 1, 16, 0);
    wav[0] = 'X';
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -3, "bad riff refused",
          __LINE__);

    /* A 16 bit data chunk must hold whole frames. */
    length = _make_wav(wav, 1000, 1, 16, 0);
    _put_le32(&wav[40], 2001u);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -6,
          "odd data byte count refused", __LINE__);

    /* Six bytes is one and a half stereo frames, not one. */
    length = _make_wav(wav, 100, 2, 16, 0);
    _put_le32(&wav[40], 6u);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    check(eos_wav_parse(_mem_read, &source, &info) == -6,
          "partial stereo frame refused", __LINE__);

    /* Import streams the PCM and produces a header that matches it. */
    length = _make_wav(wav, 1000, 1, 16, 0);

    for (i = 0; i < 1000; i++) {
        pcm[i] = (int16_t)((uint16_t)(i * 11u));
    }

    source.data = wav;
    source.length = length;
    source.pos = 0;
    g_wav_words = 0;
    g_wav_sent_bytes = 0;

    check(eos_wav_import(_mem_read, &source, _wav_sink, 0, 0x1000, 0, "wav",
                         &header) == 2000,
          "import reports bytes", __LINE__);
    check(header.frames == 1000, "import frames", __LINE__);
    check(header.channels == 1, "import channels", __LINE__);
    check(header.rate == 48000, "import rate", __LINE__);
    check(header.crc == eos_sample_crc(pcm, 1000), "import crc", __LINE__);
    check(g_wav_sent_bytes == 2000, "sink bytes", __LINE__);
    check(g_wav_words == 500, "sink words", __LINE__);
    check((g_wav_first_word & 0xffffu) == 0u, "first sample packed", __LINE__);
    check((g_wav_first_word >> 16) == 11u, "second sample packed", __LINE__);

    /* Three mono frames are six bytes: the last sample shares its word with
     * a zero pad, and the import still reports the file's data bytes. */
    length = _make_wav(wav, 3, 1, 16, 0);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    g_wav_words = 0;
    g_wav_sent_bytes = 0;

    check(eos_wav_import(_mem_read, &source, _wav_sink, 0, 0x3000, 0, "wav",
                         &header) == 6,
          "odd frame import reports its data bytes", __LINE__);
    check(header.frames == 3, "odd frame import frames", __LINE__);
    check(g_wav_words == 2, "the last half word is padded and sent",
          __LINE__);
    check(g_wav_sent_bytes == 8, "padded sink bytes", __LINE__);
    check((g_wav_last_word & 0xffffu) == 22u, "last sample is packed",
          __LINE__);
    check((g_wav_last_word >> 16) == 0u, "the pad is zero", __LINE__);

    /* A byte budget truncates the import. */
    length = _make_wav(wav, 1000, 1, 16, 0);
    source.data = wav;
    source.length = length;
    source.pos = 0;
    g_wav_words = 0;
    check(eos_wav_import(_mem_read, &source, _wav_sink, 0, 0x2000, 800, "wav",
                         &header) == 800,
          "import respects budget", __LINE__);
    check(header.frames == 400, "budget frames", __LINE__);
}

static void _seek_cb(void *user, uint8_t part, uint8_t step, uint8_t note,
                     uint8_t vel, uint32_t gate, uint8_t flags,
                     uint8_t instance, uint8_t instances) {

    (void)user;
    (void)part;
    (void)step;
    (void)note;
    (void)vel;
    (void)gate;
    (void)flags;
    (void)instance;
    (void)instances;
}

static void test_seek(void) {

    static t_eos_dsp_pattern pattern;
    static t_eos_shared shared;
    t_eos_playhead playhead;
    t_eos_playhead_state state;
    t_eos_publish publish;

    memset(&pattern, 0, sizeof(pattern));
    pattern.seq = 1;
    pattern.tempo_milli = 120000;
    pattern.gate_mask = 0xffff;
    pattern.parts[0].length = 16;

    memset(&state, 0, sizeof(state));
    memset(&shared, 0, sizeof(shared));

    eos_playhead_init(&playhead, 48000);
    eos_playhead_set_state(&playhead, &state);
    eos_playhead_offer(&playhead, &pattern);
    eos_playhead_play(&playhead);

    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120, _seek_cb, 0);
    check(state.step == 1, "one step played", __LINE__);

    /* The part index is published when the step begins, not when it ends. */
    eos_playhead_advance(&playhead, 1, _seek_cb, 0);
    check(state.part_step[0] == 1, "part followed", __LINE__);

    /* A jump lands on the next boundary, and the part index follows. */
    eos_playhead_seek(&playhead, 64);
    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120, _seek_cb, 0);
    eos_playhead_advance(&playhead, 1, _seek_cb, 0);
    check(state.step == 64, "seek lands where asked", __LINE__);
    check(state.part_step[0] == 0, "part index wraps with the jump", __LINE__);

    /* A step already in flight finishes before the jump. */
    eos_playhead_seek(&playhead, 96);
    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120 / 2u, _seek_cb, 0);
    check(state.step == 64, "half a step does not jump", __LINE__);
    eos_playhead_advance(&playhead, FRAMES_PER_STEP_120, _seek_cb, 0);
    eos_playhead_advance(&playhead, 1, _seek_cb, 0);
    check(state.step == 96, "jump waits for the boundary", __LINE__);

    /* The CPU requests a jump through the control block. */
    eos_publish_init(&publish, &shared);
    eos_publish_seek(&publish, 32);
    check(shared.control.seek_step == 32, "seek step published", __LINE__);
    check(shared.control.seek_seq == 1, "seek sequence bumped", __LINE__);
    eos_publish_seek(&publish, 48);
    check(shared.control.seek_seq == 2, "seek sequence increments", __LINE__);
}


/* A play range with no frames in it used to read the frame after itself when
 * looped, and the two entry points disagreed about it: the range read
 * returned nothing, the fixed one played from below the start. prepare
 * refuses the range now, so every entry point is silent and no read happens
 * outside the sample. */
static void test_sample_empty_range(void) {

    t_eos_sample_bank bank;
    t_eos_sample_head head;
    int16_t pcm[8];
    int i;

    for (i = 0; i < 8; i++) {
        pcm[i] = (int16_t)(1000 + i);
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_set(&bank, 0, pcm, 8u, 48000u, 8u, 8u, 1, 60),
          "an empty loop is still stored", __LINE__);

    check(!eos_sample_bank_prepare(&bank, 0, 0, 8u, 8u,
                                   (uint64_t)7u << EOS_SAMPLE_FRAC_BITS, 0, true,
                                   &head),
          "an empty play range is not prepared", __LINE__);
    check(eos_sample_head_next(&head) == 0.0f, "a refused head is silent",
          __LINE__);
    check(eos_sample_bank_read_fixed(&bank, 0, 0,
                                     (uint64_t)7u << EOS_SAMPLE_FRAC_BITS, 8u,
                                     8u, true) == 0.0f,
          "the fixed read of an empty range is silent", __LINE__);
    check(eos_sample_bank_read_range(&bank, 0, 0, 7.5f, 8u, 8u, true) == 0.0f,
          "the range read of an empty range is silent", __LINE__);
    check(eos_sample_bank_read_range(&bank, 0, 0, 7.5f, 4u, 4u, false) ==
              0.0f,
          "an empty range is silent one shot too", __LINE__);
    check(eos_sample_bank_read_range(&bank, 0, 0, 6.0f, 0u, 8u, true) != 0.0f,
          "a range with frames still plays", __LINE__);
}

/* Positions the engine never passes can still reach the public reads. A NaN
 * or infinite position used to be cast to an integer type, which C leaves
 * undefined, and a position far outside the loop used to be walked back one
 * span at a time, which for a big enough position does not finish. */
static void test_sample_hostile_positions(void) {

    t_eos_sample_bank bank;
    int16_t pcm[8];
    int i;

    for (i = 0; i < 8; i++) {
        pcm[i] = (int16_t)(100 * (i + 1));
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_set(&bank, 0, pcm, 8u, 48000u, 1u, 2u, 1, 60),
          "the slot for the hostile reads is stored", __LINE__);

    check(eos_sample_bank_read(&bank, 0, 0, NAN, true) ==
              eos_sample_bank_read(&bank, 0, 0, 0.0f, true),
          "a NaN position reads as zero", __LINE__);
    check(eos_sample_bank_read(&bank, 0, 0, INFINITY, true) ==
              eos_sample_bank_read(&bank, 0, 0, 0.0f, true),
          "an infinite position reads as zero", __LINE__);
    check(eos_sample_bank_read_fixed(&bank, 0, 0, (uint64_t)1u << 40, 1u, 2u,
                                     true) ==
              eos_sample_bank_read_fixed(&bank, 0, 0,
                                         (uint64_t)1u << EOS_SAMPLE_FRAC_BITS,
                                         1u, 2u, true),
          "a position far outside the loop lands inside it", __LINE__);
}

/* A loop must wrap at its own end, not at the sample end. A trimmed loop
 * inside a longer sample used to read one tail frame at the seam, and a far
 * position below the start used to land below the start. */
static void test_sample_loop_seam(void) {

    static t_eos_sample_bank bank;
    static int16_t pcm16[16];
    static int16_t pcm128[128];
    uint8_t i;
    float start;
    float last;
    float seam;
    float one_shot;
    float tail;

    for (i = 0; i < 16; i++) {
        pcm16[i] = (int16_t)(i * 100);
    }

    for (i = 0; i < 128; i++) {
        pcm128[i] = (int16_t)(i * 100);
    }

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_set(&bank, 0, pcm16, 16u, 48000u, 0u, 0u, 1, 60),
          "the seam sample is stored", __LINE__);
    check(eos_sample_bank_set(&bank, 1, pcm128, 128u, 48000u, 0u, 0u, 1, 60),
          "the far position sample is stored", __LINE__);

    start = eos_sample_bank_read_range(&bank, 0, 0, 4.0f, 4u, 12u, true);
    last = eos_sample_bank_read_range(&bank, 0, 0, 11.0f, 4u, 12u, true);
    seam = eos_sample_bank_read_range(&bank, 0, 0, 11.5f, 4u, 12u, true);
    one_shot = eos_sample_bank_read_range(&bank, 0, 0, 11.5f, 4u, 12u, false);
    tail = eos_sample_bank_read_range(&bank, 0, 0, 12.0f, 4u, 16u, false);

    check(fabsf(seam - ((start + last) * 0.5f)) < 1e-3f,
          "the loop seam uses the loop start", __LINE__);
    check(fabsf(seam - one_shot) > 1e-3f,
          "the loop seam does not use the tail", __LINE__);
    check(fabsf(one_shot - ((last + tail) * 0.5f)) < 1e-3f,
          "a one shot still uses the sample tail", __LINE__);

    check(fabsf(eos_sample_bank_read_range(&bank, 1, 0, 0.0f, 100u, 106u,
                                           true) -
                eos_sample_bank_read_range(&bank, 1, 0, 102.0f, 100u, 106u,
                                           true)) < 1e-6f,
          "a far position below the start lands inside the range", __LINE__);
}

static void test_sample_range(void) {

    static t_eos_sample_bank bank;
    static int16_t pcm[64];
    uint8_t i;

    eos_sample_bank_init(&bank);

    for (i = 0; i < 64; i++) {
        pcm[i] = (int16_t)(i * 100);
    }

    check(eos_sample_bank_set(&bank, 0, pcm, 64, 44100, 0, 0, 1, 60),
          "bank takes the sample", __LINE__);

    /* A trimmed range reads inside itself and wraps at its own loop points. */
    {
        float a = eos_sample_bank_read_range(&bank, 0, 0, 10.0f, 10u, 20u,
                                            false);
        float b = eos_sample_bank_read_range(&bank, 0, 0, 30.0f, 10u, 20u,
                                            true);
        float c = eos_sample_bank_read_range(&bank, 0, 0, 25.0f, 10u, 20u,
                                            false);

        check(a != 0.0f, "inside the range reads", __LINE__);
        check(c == 0.0f, "past the trimmed end is silent", __LINE__);
        check(b == a, "looping wraps to the same value", __LINE__);
    }

    /* Empty ranges and unused slots stay silent. */
    check(eos_sample_bank_read_range(&bank, 0, 0, 5.0f, 10u, 10u, true) ==
              0.0f,
          "empty range is silent", __LINE__);
    check(eos_sample_bank_read_range(&bank, 1, 0, 5.0f, 0u, 10u, true) ==
              0.0f,
          "unused slot is silent", __LINE__);

    /* A zero end means the end of the sample on both entry points. The fixed
     * point read used to treat it as an empty range while the float one did
     * not, and the prepared head they share now made them agree. */
    check(fabsf(eos_sample_bank_read_fixed(&bank, 0, 0,
                                           (uint64_t)5u << EOS_SAMPLE_FRAC_BITS,
                                           0u, 0u, false) -
                eos_sample_bank_read_range(&bank, 0, 0, 5.0f, 0u, 0u, false)) <
              1e-6f,
          "a zero end reads the whole sample", __LINE__);
}

static void test_sample_arena_bounds(void) {

    static t_eos_sample_registry registry;
    static t_eos_sample_bank bank;
    static int16_t arena[64];
    t_eos_sample_header header;
    t_eos_sample_entry valid;
    t_eos_sample_entry *entry;
    uint32_t i;

    memset(&header, 0, sizeof(header));
    header.magic = EOS_SAMPLE_MAGIC;
    header.version = EOS_SAMPLE_VERSION;
    header.channels = 1;
    header.rate = 48000;
    header.frames = 16;
    header.loop_end = 16;
    header.root_note = 60;

    eos_sample_registry_init(&registry);

    /* The byte count refuses geometry the engine cannot play. */
    header.frames = EOS_SAMPLE_MAX_FRAMES;
    header.channels = 2;
    check(eos_sample_bytes(&header) == EOS_SAMPLE_MAX_FRAMES * 4u,
          "the largest sample has a byte count", __LINE__);
    header.channels = 1;
    header.frames = 0;
    check(eos_sample_bytes(&header) == 0, "an empty sample has no bytes",
          __LINE__);
    header.frames = EOS_SAMPLE_MAX_FRAMES + 1u;
    check(eos_sample_bytes(&header) == 0, "an over-long sample has no bytes",
          __LINE__);
    check(!eos_sample_register(&registry, 0, &header, 4u),
          "an over-long sample is refused", __LINE__);
    header.frames = 16;
    header.channels = 3;
    check(eos_sample_bytes(&header) == 0, "a bad channel count has no bytes",
          __LINE__);

    /* A header that the bank could not play is refused at register. */
    header.channels = 1;
    header.rate = 0;
    check(!eos_sample_register(&registry, 0, &header, 4u),
          "zero rate refused", __LINE__);
    header.rate = 48000;
    header.loop_end = 17;
    check(!eos_sample_register(&registry, 0, &header, 4u),
          "loop past frames refused", __LINE__);
    header.loop_end = 16;
    header.magic = 0;
    check(!eos_sample_register(&registry, 0, &header, 4u),
          "bad magic refused", __LINE__);
    header.magic = EOS_SAMPLE_MAGIC;
    header.version = 0;
    check(!eos_sample_register(&registry, 0, &header, 4u),
          "bad version refused", __LINE__);
    header.version = EOS_SAMPLE_VERSION;
    check(!eos_sample_register(&registry, 0, &header, 6u),
          "unaligned offset refused", __LINE__);
    check(!eos_sample_register(&registry, 0, &header,
                               EOS_SAMPLE_ARENA_BYTES - 16u),
          "range past the arena refused", __LINE__);

    /* The last word-aligned range ends exactly at the arena limit. */
    {
        t_eos_sample_registry edge;

        eos_sample_registry_init(&edge);
        check(eos_sample_register(&edge, 0, &header,
                                  EOS_SAMPLE_ARENA_BYTES -
                                      eos_sample_bytes(&header)),
              "the last word-aligned range is accepted", __LINE__);
    }

    /* A valid entry applies; a corrupt published entry clears the bank slot
     * and is counted rather than read. */
    for (i = 0; i < 16; i++) {
        arena[2 + i] = (int16_t)(i * 100);
    }

    check(eos_sample_register(&registry, 0, &header, 4u),
          "valid entry registers", __LINE__);

    memset(&valid, 0, sizeof(valid));
    valid.offset = 4u;
    valid.frames = 16u;
    valid.rate = 48000u;
    valid.loop_end = 16u;
    valid.channels = 1u;
    valid.used = 1u;

    eos_sample_bank_init(&bank);
    check(eos_sample_bank_apply(&bank, &registry, arena) == 1u,
          "valid entry applies", __LINE__);
    check(bank.rejected == 0u, "a valid entry is not refused", __LINE__);
    check(eos_sample_bank_used(&bank, 0), "valid slot is used", __LINE__);

    entry = &registry.entry[0];

    *entry = valid;
    entry->offset = EOS_SAMPLE_ARENA_BYTES - 16u;
    registry.seq++;
    check(eos_sample_bank_apply(&bank, &registry, arena) == 0u,
          "an entry past the arena is not applied", __LINE__);
    check(bank.rejected == 1u, "an entry past the arena is counted",
          __LINE__);
    check(!eos_sample_bank_used(&bank, 0), "the stale slot is cleared",
          __LINE__);

    *entry = valid;
    entry->rate = 0;
    registry.seq++;
    check(eos_sample_bank_apply(&bank, &registry, arena) == 0u,
          "a zero rate entry is not applied", __LINE__);
    check(bank.rejected == 2u, "a zero rate entry is counted", __LINE__);

    *entry = valid;
    entry->loop_end = 17u;
    registry.seq++;
    check(eos_sample_bank_apply(&bank, &registry, arena) == 0u,
          "a bad loop entry is not applied", __LINE__);
    check(bank.rejected == 3u, "a bad loop entry is counted", __LINE__);

    *entry = valid;
    entry->channels = 3u;
    registry.seq++;
    check(eos_sample_bank_apply(&bank, &registry, arena) == 0u,
          "a bad channel entry is not applied", __LINE__);
    check(bank.rejected == 4u, "a bad channel entry is counted", __LINE__);
}


void run_sample(void) {

    test_sample();
    test_sample_bank();
    test_sample_arena();
    test_sample_arena_bounds();
    test_wav();
    test_seek();
    test_sample_empty_range();
    test_sample_hostile_positions();
    test_sample_loop_seam();
    test_sample_range();
}


/*----- End of file --------------------------------------------------*/
