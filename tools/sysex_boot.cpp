/*
 * Host-side SysEx loader for the ElectribeOS second-stage bootloader.
 *
 * The Hacktribe Freetribe loader receives a small image at 0x80000000 and
 * executes it. That image then receives a flat kernel image in DDR at
 * 0xC0000000 and jumps there.
 *
 * Build:
 *     make -C tools
 *
 * Run:
 *     ./tools/sysex_boot build/sysex_boot/sysex_boot.bin \
 *         build/kernel/kernel.bin
 */

#include <rtmidi/RtMidi.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using Bytes = std::vector<unsigned char>;
using Clock = std::chrono::steady_clock;

constexpr unsigned char SYSEX_SOX = 0xF0;
constexpr unsigned char SYSEX_EOX = 0xF7;

constexpr unsigned char CMD_SEARCH = 0x50;
constexpr unsigned char CMD_SET_ADDRESS = 0x53;
constexpr unsigned char CMD_WRITE = 0x54;
constexpr unsigned char CMD_EXECUTE = 0x57;
constexpr unsigned char CMD_READY = 0x59;
constexpr unsigned char CMD_ACK = 0x21;

constexpr uint32_t BOOT_ENTRY = 0x80000000u;
constexpr uint32_t KERNEL_ENTRY = 0xC0000000u;
constexpr uint32_t KERNEL_END = 0xC4000000u;
constexpr size_t BOOT_MAX_SIZE = 0x1C000u;
constexpr size_t KERNEL_MAX_SIZE = KERNEL_END - KERNEL_ENTRY;

const Bytes HEADER = {0x42, 0x30, 0x00, 0x01, 0x24};

class Error : public std::runtime_error {
public:
    explicit Error(const std::string &message) : std::runtime_error(message) {}
};

[[noreturn]] void fail(const std::string &message)
{
    throw Error(message);
}

std::string hex(const Bytes &data)
{
    std::ostringstream out;
    out << std::hex << std::uppercase << std::setfill('0');

    for (size_t i = 0; i < data.size(); ++i) {
        if (i != 0u) {
            out << ' ';
        }
        out << std::setw(2) << static_cast<unsigned>(data[i]);
    }

    return out.str();
}

std::string hex_u32(uint32_t value)
{
    std::ostringstream out;
    out << std::hex << std::uppercase << std::setw(8) << std::setfill('0')
        << value;
    return out.str();
}

int hex_digit(unsigned char value)
{
    if (value >= '0' && value <= '9') {
        return value - '0';
    }
    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }
    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }
    return -1;
}

uint32_t parse_hex_u32(const unsigned char *text, size_t length,
                       const char *what)
{
    uint32_t value = 0;

    if (length != 8u) {
        fail(std::string(what) + " is not eight hex digits");
    }

    for (size_t i = 0; i < length; ++i) {
        int digit = hex_digit(text[i]);
        if (digit < 0) {
            fail(std::string(what) + " is not hexadecimal");
        }
        value = (value << 4) | static_cast<uint32_t>(digit);
    }

    return value;
}

Bytes syx_enc(const Bytes &data)
{
    Bytes out;
    Bytes block;
    unsigned header = 0;
    unsigned count = 0;

    out.reserve(((data.size() + 6u) / 7u) * 8u);
    block.reserve(7);

    for (unsigned char value : data) {
        header |= static_cast<unsigned>(value >> 7) << count;
        block.push_back(value & 0x7Fu);
        ++count;

        if (count == 7u) {
            out.push_back(static_cast<unsigned char>(header));
            out.insert(out.end(), block.begin(), block.end());
            block.clear();
            header = 0;
            count = 0;
        }
    }

    if (count != 0u) {
        out.push_back(static_cast<unsigned char>(header));
        out.insert(out.end(), block.begin(), block.end());
    }

    return out;
}

Bytes pack_words(uint32_t first, uint32_t second)
{
    Bytes out(8);
    out[0] = static_cast<unsigned char>(first);
    out[1] = static_cast<unsigned char>(first >> 8);
    out[2] = static_cast<unsigned char>(first >> 16);
    out[3] = static_cast<unsigned char>(first >> 24);
    out[4] = static_cast<unsigned char>(second);
    out[5] = static_cast<unsigned char>(second >> 8);
    out[6] = static_cast<unsigned char>(second >> 16);
    out[7] = static_cast<unsigned char>(second >> 24);
    return out;
}

class Sha256 {
public:
    void update(const unsigned char *data, size_t length)
    {
        bit_length_ += static_cast<uint64_t>(length) * 8u;

        for (size_t i = 0; i < length; ++i) {
            buffer_[buffer_length_++] = data[i];
            if (buffer_length_ == buffer_.size()) {
                transform(buffer_.data());
                buffer_length_ = 0;
            }
        }
    }

    std::array<unsigned char, 32> finish()
    {
        std::array<unsigned char, 32> digest{};
        uint64_t bits = bit_length_;

        buffer_[buffer_length_++] = 0x80u;

        if (buffer_length_ > 56u) {
            while (buffer_length_ < buffer_.size()) {
                buffer_[buffer_length_++] = 0u;
            }
            transform(buffer_.data());
            buffer_length_ = 0;
        }

        while (buffer_length_ < 56u) {
            buffer_[buffer_length_++] = 0u;
        }

        for (size_t i = 0; i < 8u; ++i) {
            buffer_[56u + i] = static_cast<unsigned char>(bits >> (56u - i * 8u));
        }
        transform(buffer_.data());

        for (size_t i = 0; i < 8u; ++i) {
            digest[i * 4u + 0u] = static_cast<unsigned char>(state_[i] >> 24);
            digest[i * 4u + 1u] = static_cast<unsigned char>(state_[i] >> 16);
            digest[i * 4u + 2u] = static_cast<unsigned char>(state_[i] >> 8);
            digest[i * 4u + 3u] = static_cast<unsigned char>(state_[i]);
        }

        return digest;
    }

private:
    static uint32_t rotate_right(uint32_t value, unsigned count)
    {
        return (value >> count) | (value << (32u - count));
    }

    void transform(const unsigned char *block)
    {
        static constexpr std::array<uint32_t, 64> K = {
            0x428A2F98u, 0x71374491u, 0xB5C0FBCFu, 0xE9B5DBA5u,
            0x3956C25Bu, 0x59F111F1u, 0x923F82A4u, 0xAB1C5ED5u,
            0xD807AA98u, 0x12835B01u, 0x243185BEu, 0x550C7DC3u,
            0x72BE5D74u, 0x80DEB1FEu, 0x9BDC06A7u, 0xC19BF174u,
            0xE49B69C1u, 0xEFBE4786u, 0x0FC19DC6u, 0x240CA1CCu,
            0x2DE92C6Fu, 0x4A7484AAu, 0x5CB0A9DCu, 0x76F988DAu,
            0x983E5152u, 0xA831C66Du, 0xB00327C8u, 0xBF597FC7u,
            0xC6E00BF3u, 0xD5A79147u, 0x06CA6351u, 0x14292967u,
            0x27B70A85u, 0x2E1B2138u, 0x4D2C6DFCu, 0x53380D13u,
            0x650A7354u, 0x766A0ABBu, 0x81C2C92Eu, 0x92722C85u,
            0xA2BFE8A1u, 0xA81A664Bu, 0xC24B8B70u, 0xC76C51A3u,
            0xD192E819u, 0xD6990624u, 0xF40E3585u, 0x106AA070u,
            0x19A4C116u, 0x1E376C08u, 0x2748774Cu, 0x34B0BCB5u,
            0x391C0CB3u, 0x4ED8AA4Au, 0x5B9CCA4Fu, 0x682E6FF3u,
            0x748F82EEu, 0x78A5636Fu, 0x84C87814u, 0x8CC70208u,
            0x90BEFFFAu, 0xA4506CEBu, 0xBEF9A3F7u, 0xC67178F2u
        };

        uint32_t w[64];

        for (size_t i = 0; i < 16u; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4u]) << 24) |
                   (static_cast<uint32_t>(block[i * 4u + 1u]) << 16) |
                   (static_cast<uint32_t>(block[i * 4u + 2u]) << 8) |
                   static_cast<uint32_t>(block[i * 4u + 3u]);
        }

        for (size_t i = 16u; i < 64u; ++i) {
            uint32_t s0 = rotate_right(w[i - 15u], 7) ^
                          rotate_right(w[i - 15u], 18) ^ (w[i - 15u] >> 3);
            uint32_t s1 = rotate_right(w[i - 2u], 17) ^
                          rotate_right(w[i - 2u], 19) ^ (w[i - 2u] >> 10);
            w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
        }

        uint32_t a = state_[0];
        uint32_t b = state_[1];
        uint32_t c = state_[2];
        uint32_t d = state_[3];
        uint32_t e = state_[4];
        uint32_t f = state_[5];
        uint32_t g = state_[6];
        uint32_t h = state_[7];

        for (size_t i = 0; i < 64u; ++i) {
            uint32_t s1 = rotate_right(e, 6) ^ rotate_right(e, 11) ^
                          rotate_right(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t temp1 = h + s1 + ch + K[i] + w[i];
            uint32_t s0 = rotate_right(a, 2) ^ rotate_right(a, 13) ^
                          rotate_right(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = s0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
        state_[5] += f;
        state_[6] += g;
        state_[7] += h;
    }

    std::array<uint32_t, 8> state_ = {
        0x6A09E667u, 0xBB67AE85u, 0x3C6EF372u, 0xA54FF53Au,
        0x510E527Fu, 0x9B05688Cu, 0x1F83D9ABu, 0x5BE0CD19u
    };
    std::array<unsigned char, 64> buffer_{};
    size_t buffer_length_ = 0;
    uint64_t bit_length_ = 0;
};

std::string sha256_hex8(const Bytes &data)
{
    Sha256 hash;
    hash.update(data.data(), data.size());
    auto digest = hash.finish();

    std::ostringstream out;
    out << std::hex << std::uppercase << std::setfill('0');
    for (size_t i = 0; i < 4u; ++i) {
        out << std::setw(2) << static_cast<unsigned>(digest[i]);
    }
    return out.str();
}

Bytes read_file(const std::string &path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        fail("cannot open " + path);
    }

    std::streamoff size = input.tellg();
    if (size < 0) {
        fail("cannot size " + path);
    }

    Bytes data(static_cast<size_t>(size));
    input.seekg(0, std::ios::beg);
    if (!data.empty()) {
        input.read(reinterpret_cast<char *>(data.data()),
                   static_cast<std::streamsize>(data.size()));
        if (!input) {
            fail("cannot read " + path);
        }
    }

    return data;
}

Bytes strip_kernel_trailer(const Bytes &data)
{
    if (data.size() < 64u ||
        std::memcmp(data.data() + data.size() - 64u, "FTKERNL1", 8u) != 0) {
        return data;
    }

    const unsigned char *trailer = data.data() + data.size() - 64u;
    uint32_t payload_size = parse_hex_u32(trailer + 16u, 8u,
                                          "kernel trailer payload size");
    Bytes payload(data.begin(), data.end() - 64);

    if (payload_size != payload.size()) {
        fail("kernel trailer says " + std::to_string(payload_size) +
             " bytes, file has " + std::to_string(payload.size()));
    }

    std::string expected(reinterpret_cast<const char *>(trailer + 24u), 8u);
    std::transform(expected.begin(), expected.end(), expected.begin(),
                   [](unsigned char value) {
                       return static_cast<char>(std::toupper(value));
                   });

    std::string actual = sha256_hex8(payload);
    if (actual != expected) {
        fail("kernel trailer checksum does not match the payload (" + expected +
             " != " + actual + ")");
    }

    return payload;
}

Bytes load_bootloader(const std::string &path)
{
    Bytes data = read_file(path);
    if (data.empty()) {
        fail("bootloader is empty: " + path);
    }
    if (data.size() > BOOT_MAX_SIZE) {
        fail("bootloader is " + std::to_string(data.size()) +
             " bytes, larger than the " + std::to_string(BOOT_MAX_SIZE) +
             " byte on-chip image window");
    }
    return data;
}

Bytes load_kernel(const std::string &path)
{
    Bytes data = strip_kernel_trailer(read_file(path));

    if (data.empty()) {
        fail("kernel is empty: " + path);
    }
    if (data.size() > KERNEL_MAX_SIZE) {
        fail("kernel is " + std::to_string(data.size()) +
             " bytes, larger than the " + std::to_string(KERNEL_MAX_SIZE) +
             " byte DDR load window");
    }
    if (data.size() >= 4u && data[0] == 0x7Fu && data[1] == 'E' &&
        data[2] == 'L' && data[3] == 'F') {
        fail("kernel is an ELF file; use the flat .bin image");
    }

    return data;
}

bool contains_case_insensitive(const std::string &text,
                               const std::string &needle)
{
    auto lower = [](unsigned char value) {
        return static_cast<char>(std::tolower(value));
    };

    std::string haystack(text);
    std::string pattern(needle);
    std::transform(haystack.begin(), haystack.end(), haystack.begin(), lower);
    std::transform(pattern.begin(), pattern.end(), pattern.begin(), lower);
    return haystack.find(pattern) != std::string::npos;
}

unsigned choose_port(RtMidi &midi, const std::string &spec,
                     const std::string &direction)
{
    unsigned count = midi.getPortCount();
    if (count == 0u) {
        fail("no MIDI " + direction + " ports found");
    }

    if (!spec.empty()) {
        unsigned index = 0;
        auto [end, error] = std::from_chars(spec.data(),
                                            spec.data() + spec.size(), index);
        if (error == std::errc{} && end == spec.data() + spec.size()) {
            if (index >= count) {
                fail("MIDI " + direction + " port index " + spec +
                     " is out of range");
            }
            return index;
        }

        for (unsigned i = 0; i < count; ++i) {
            if (contains_case_insensitive(midi.getPortName(i), spec)) {
                return i;
            }
        }

        fail("no MIDI " + direction + " port matches " + spec);
    }

    for (unsigned i = 0; i < count; ++i) {
        if (contains_case_insensitive(midi.getPortName(i), "electribe")) {
            return i;
        }
    }

    return 0;
}

class MidiPorts {
public:
    MidiPorts(const std::string &input_spec, const std::string &output_spec)
        : input_(), output_()
    {
        input_.ignoreTypes(false, true, true);

        unsigned input_port = choose_port(input_, input_spec, "input");
        unsigned output_port = choose_port(output_, output_spec, "output");

        input_name_ = input_.getPortName(input_port);
        output_name_ = output_.getPortName(output_port);

        input_.openPort(input_port, "electribeos sysex_boot input");
        output_.openPort(output_port, "electribeos sysex_boot output");
    }

    const std::string &input_name() const { return input_name_; }
    const std::string &output_name() const { return output_name_; }

    void send(const Bytes &data)
    {
        Bytes message;
        message.reserve(data.size() + 2u);
        message.push_back(SYSEX_SOX);
        message.insert(message.end(), data.begin(), data.end());
        message.push_back(SYSEX_EOX);
        output_.sendMessage(&message);
    }

    Bytes wait(double seconds)
    {
        auto deadline = Clock::now() +
                        std::chrono::duration_cast<Clock::duration>(
                            std::chrono::duration<double>(seconds));
        Bytes response;

        if (!wait_until(deadline, response)) {
            fail("timed out waiting for a SysEx response");
        }

        return response;
    }

    bool wait_until(Clock::time_point deadline, Bytes &response)
    {
        while (Clock::now() < deadline) {
            Bytes message;
            input_.getMessage(&message);

            if (!message.empty() && message.front() == SYSEX_SOX &&
                message.back() == SYSEX_EOX) {
                response = std::move(message);
                return true;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }

        return false;
    }

private:
    RtMidiIn input_;
    RtMidiOut output_;
    std::string input_name_;
    std::string output_name_;
};

void expect_ack(const Bytes &response, const std::string &what)
{
    if (response.size() < 6u || response[5] != CMD_ACK) {
        fail(what + " failed: " + hex(response));
    }
}

void search(MidiPorts &midi)
{
    midi.send(Bytes{0x42, CMD_SEARCH, 0x00, 0x00});
    Bytes response = midi.wait(5.0);

    if (response.size() < 4u || response[0] != SYSEX_SOX ||
        response[1] != 0x42 || response[2] != CMD_SEARCH ||
        response[3] != 0x01) {
        fail("unexpected search response: " + hex(response));
    }
}

void pivot(MidiPorts &midi)
{
    Bytes message = HEADER;
    message.push_back(0x58);
    Bytes encoded = syx_enc(Bytes(8, 0));
    message.insert(message.end(), encoded.begin(), encoded.end());
    midi.send(message);
    std::this_thread::sleep_for(std::chrono::seconds(1));
}

void test_magic(MidiPorts &midi)
{
    Bytes message = HEADER;
    const Bytes magic = {0x64, 0x01, 0x23, 0x45, 0x67};
    message.insert(message.end(), magic.begin(), magic.end());
    midi.send(message);

    Bytes response = midi.wait(5.0);
    const Bytes expected = {0x76, 0x54, 0x32, 0x10};
    if (response.size() < 9u ||
        !std::equal(expected.begin(), expected.end(), response.begin() + 5)) {
        fail("Hacktribe Freetribe loader did not answer the magic word; got " +
             hex(response));
    }
}

void load_first_stage(MidiPorts &midi, const Bytes &image, size_t chunk_size)
{
    Bytes padded = image;
    if (padded.size() % chunk_size != 0u) {
        padded.resize(padded.size() + chunk_size -
                      (padded.size() % chunk_size));
    }

    size_t total = padded.size() / chunk_size;
    for (size_t index = 0; index < total; ++index) {
        Bytes message = HEADER;
        message.push_back(CMD_WRITE);
        Bytes chunk(padded.begin() + static_cast<std::ptrdiff_t>(index * chunk_size),
                    padded.begin() +
                        static_cast<std::ptrdiff_t>((index + 1u) * chunk_size));
        Bytes encoded = syx_enc(chunk);
        message.insert(message.end(), encoded.begin(), encoded.end());
        midi.send(message);
        expect_ack(midi.wait(10.0),
                   "first-stage chunk " + std::to_string(index + 1u) + "/" +
                       std::to_string(total));
    }
}

void execute_bootloader(MidiPorts &midi)
{
    Bytes message = HEADER;
    message.push_back(CMD_EXECUTE);
    Bytes encoded = syx_enc(pack_words(BOOT_ENTRY, 0));
    message.insert(message.end(), encoded.begin(), encoded.end());
    midi.send(message);

    auto deadline = Clock::now() + std::chrono::seconds(15);
    Bytes response;

    while (midi.wait_until(deadline, response)) {
        if (response.size() > 5u && response[5] == CMD_READY) {
            return;
        }
    }

    fail("bootloader did not send its ready message");
}

void set_address(MidiPorts &midi, uint32_t address, uint32_t length)
{
    Bytes message = HEADER;
    message.push_back(CMD_SET_ADDRESS);
    Bytes encoded = syx_enc(pack_words(address, length));
    message.insert(message.end(), encoded.begin(), encoded.end());
    midi.send(message);
    expect_ack(midi.wait(10.0), "set address 0x" + hex_u32(address));
}

void write_chunk(MidiPorts &midi, uint32_t address, const Bytes &chunk)
{
    set_address(midi, address, static_cast<uint32_t>(chunk.size()));

    Bytes message = HEADER;
    message.push_back(CMD_WRITE);
    Bytes encoded = syx_enc(chunk);
    message.insert(message.end(), encoded.begin(), encoded.end());
    midi.send(message);
    expect_ack(midi.wait(10.0), "write 0x" + hex_u32(address));
}

void load_kernel(MidiPorts &midi, const Bytes &image, size_t chunk_size)
{
    size_t total = (image.size() + chunk_size - 1u) / chunk_size;

    for (size_t index = 1; index <= total; ++index) {
        size_t offset = (index - 1u) * chunk_size;
        size_t length = std::min(chunk_size, image.size() - offset);
        Bytes chunk(image.begin() + static_cast<std::ptrdiff_t>(offset),
                    image.begin() +
                        static_cast<std::ptrdiff_t>(offset + length));
        write_chunk(midi, KERNEL_ENTRY + static_cast<uint32_t>(offset), chunk);

        if (index == 1u || index == total || index % 100u == 0u) {
            std::cout << "  kernel chunk " << index << "/" << total << "\n";
        }
    }
}

void execute_kernel(MidiPorts &midi)
{
    Bytes message = HEADER;
    message.push_back(CMD_EXECUTE);
    Bytes encoded = syx_enc(pack_words(KERNEL_ENTRY, 0));
    message.insert(message.end(), encoded.begin(), encoded.end());
    midi.send(message);
    expect_ack(midi.wait(10.0), "kernel execute");
}

Bytes make_trailer(const Bytes &payload)
{
    Bytes trailer;
    const char magic[] = "FTKERNL1";
    const char version[] = "00000001";
    trailer.insert(trailer.end(), magic, magic + 8);
    trailer.insert(trailer.end(), version, version + 8);

    std::string size = hex_u32(static_cast<uint32_t>(payload.size()));
    trailer.insert(trailer.end(), size.begin(), size.end());

    std::string checksum = sha256_hex8(payload);
    trailer.insert(trailer.end(), checksum.begin(), checksum.end());
    trailer.insert(trailer.end(), 32u, ' ');
    return trailer;
}

void self_test()
{
    if (sha256_hex8(Bytes{}) != "E3B0C442") {
        fail("SHA-256 empty-vector check failed");
    }
    if (sha256_hex8(Bytes{'a', 'b', 'c'}) != "BA7816BF") {
        fail("SHA-256 abc-vector check failed");
    }

    if (!syx_enc({}).empty()) {
        fail("empty SysEx encode did not stay empty");
    }
    if (syx_enc(Bytes(7, 0)) != Bytes(8, 0)) {
        fail("seven zero bytes did not encode to eight bytes");
    }
    if (syx_enc(Bytes(8, 0)) != Bytes(10, 0)) {
        fail("eight zero bytes did not encode to ten bytes");
    }

    if (syx_enc(Bytes{0x80}) != Bytes{0x01, 0x00}) {
        fail("high bit was not moved into the SysEx header");
    }

    Bytes high_first(8, 0);
    high_first[0] = 0x80;
    Bytes expected_first = Bytes(10, 0);
    expected_first[0] = 0x01;
    if (syx_enc(high_first) != expected_first) {
        fail("first byte high bit moved into the wrong block");
    }

    Bytes high_last(8, 0);
    high_last[7] = 0x80;
    Bytes expected_last(8, 0);
    expected_last.push_back(0x01);
    expected_last.push_back(0x00);
    if (syx_enc(high_last) != expected_last) {
        fail("last byte high bit moved into the wrong block");
    }

    Bytes payload;
    const char text[] = "ABCABCABCABCABCABCABCABCABCABC";
    payload.insert(payload.end(), text, text + sizeof(text) - 1u);
    Bytes trailer = make_trailer(payload);

    if (strip_kernel_trailer(payload) != payload) {
        fail("payload without a trailer was changed");
    }
    if (strip_kernel_trailer([&] {
            Bytes data = payload;
            data.insert(data.end(), trailer.begin(), trailer.end());
            return data;
        }()) != payload) {
        fail("valid kernel trailer did not strip to the payload");
    }

    Bytes bad = trailer;
    std::fill(bad.begin() + 24, bad.begin() + 32, '0');
    Bytes with_bad = payload;
    with_bad.insert(with_bad.end(), bad.begin(), bad.end());

    bool rejected = false;
    try {
        (void)strip_kernel_trailer(with_bad);
    } catch (const Error &) {
        rejected = true;
    }
    if (!rejected) {
        fail("bad kernel trailer was accepted");
    }

    std::cout << "sysex_boot self-test: PASS\n";
}

void list_ports()
{
    RtMidiIn input;
    RtMidiOut output;

    std::cout << "MIDI inputs:\n";
    for (unsigned i = 0; i < input.getPortCount(); ++i) {
        std::cout << "  " << input.getPortName(i) << "\n";
    }

    std::cout << "MIDI outputs:\n";
    for (unsigned i = 0; i < output.getPortCount(); ++i) {
        std::cout << "  " << output.getPortName(i) << "\n";
    }
}

struct Options {
    std::string bootloader = "build/sysex_boot/sysex_boot.bin";
    std::string kernel = "build/kernel/kernel.raw.bin";
    std::string input_port;
    std::string output_port;
    size_t chunk = 256;
    size_t first_stage_chunk = 256;
    bool dry_run = false;
    bool self_test = false;
    bool list_ports = false;
    bool help = false;
};

size_t parse_size(const std::string &text, const std::string &option)
{
    size_t value = 0;
    auto [end, error] = std::from_chars(text.data(),
                                        text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        fail(option + " needs a number");
    }
    if (value < 1u || value > 1024u) {
        fail(option + " must be between 1 and 1024");
    }
    return value;
}

Options parse_options(int argc, char **argv)
{
    Options options;
    bool have_bootloader = false;
    bool have_kernel = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--self-test") {
            options.self_test = true;
        } else if (arg == "--list-ports") {
            options.list_ports = true;
        } else if (arg == "--dry-run") {
            options.dry_run = true;
        } else if (arg == "--in-port" || arg == "--out-port" ||
                   arg == "--chunk" || arg == "--first-stage-chunk") {
            if (i + 1 >= argc) {
                fail(arg + " needs a value");
            }
            std::string value = argv[++i];
            if (arg == "--in-port") {
                options.input_port = value;
            } else if (arg == "--out-port") {
                options.output_port = value;
            } else if (arg == "--chunk") {
                options.chunk = parse_size(value, arg);
            } else {
                options.first_stage_chunk = parse_size(value, arg);
            }
        } else if (!arg.empty() && arg[0] == '-') {
            fail("unknown option " + arg);
        } else if (!have_bootloader) {
            options.bootloader = arg;
            have_bootloader = true;
        } else if (!have_kernel) {
            options.kernel = arg;
            have_kernel = true;
        } else {
            fail("unexpected argument " + arg);
        }
    }

    return options;
}

void print_usage(const char *program)
{
    std::cout
        << "Usage: " << program << " [options] [bootloader.bin] [kernel.bin]\n"
        << "\n"
        << "Load the SysEx bootloader, then a kernel, through an Electribe 2.\n"
        << "\n"
        << "Options:\n"
        << "  --in-port NAME|INDEX     MIDI input (default: first Electribe)\n"
        << "  --out-port NAME|INDEX    MIDI output (default: first Electribe)\n"
        << "  --chunk N                kernel chunk size, 1..1024 (default: 256)\n"
        << "  --first-stage-chunk N    Hacktribe chunk size, 1..1024 (default: 256)\n"
        << "  --dry-run                load and validate the files, do not send\n"
        << "  --self-test              run the codec and trailer tests\n"
        << "  --list-ports             print MIDI input and output ports\n"
        << "  -h, --help               show this help\n";
}

int run(int argc, char **argv)
{
    Options options = parse_options(argc, argv);

    if (options.help) {
        print_usage(argv[0]);
        return 0;
    }
    if (options.self_test) {
        self_test();
        return 0;
    }
    if (options.list_ports) {
        list_ports();
        return 0;
    }

    Bytes bootloader = load_bootloader(options.bootloader);
    Bytes kernel = load_kernel(options.kernel);

    std::cout << "bootloader: " << options.bootloader << " ("
              << bootloader.size() << " bytes)\n";
    std::cout << "kernel:     " << options.kernel << " (" << kernel.size()
              << " bytes)\n";
    std::cout << "entry:      0x" << hex_u32(KERNEL_ENTRY) << "\n";

    if (options.dry_run) {
        return 0;
    }

    MidiPorts midi(options.input_port, options.output_port);
    std::cout << "MIDI input:  " << midi.input_name() << "\n";
    std::cout << "MIDI output: " << midi.output_name() << "\n";

    std::cout << "searching for the Electribe...\n";
    search(midi);
    std::cout << "pivoting to the Hacktribe Freetribe loader...\n";
    pivot(midi);
    test_magic(midi);
    std::cout << "loading the SysEx bootloader...\n";
    load_first_stage(midi, bootloader, options.first_stage_chunk);
    std::cout << "executing the SysEx bootloader...\n";
    execute_bootloader(midi);
    std::cout << "loading the kernel...\n";
    load_kernel(midi, kernel, options.chunk);
    std::cout << "executing the kernel...\n";
    execute_kernel(midi);
    std::cout << "done\n";
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    try {
        return run(argc, argv);
    } catch (const std::exception &error) {
        std::cerr << "error: " << error.what() << "\n";
        return 1;
    }
}
