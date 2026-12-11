/*
 * Host-side SysEx loader for the ElectribeOS SD-card bootloader.
 *
 * The Hacktribe Freetribe loader accepts a raw image at 0x80000000.  This
 * helper sends that image through the first-stage protocol and executes it.
 * The image is the SD-card bootloader: it mounts the card, shows the file
 * browser on the Electribe display, and loads the selected .bin itself.
 *
 * Build:
 *     make -C tools
 *
 * Run:
 *     ./tools/sysex_boot bin/sysex_boot.bin
 */

#include <rtmidi/RtMidi.h>

#include <algorithm>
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
constexpr unsigned char CMD_WRITE = 0x54;
constexpr unsigned char CMD_EXECUTE = 0x57;
constexpr unsigned char CMD_ACK = 0x21;

constexpr uint32_t BOOT_ENTRY = 0x80000000u;
constexpr size_t BOOT_MAX_SIZE = 0x1C000u;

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
    std::this_thread::sleep_for(std::chrono::seconds(1));
}

void self_test()
{
    if (!syx_enc({}).empty()) {
        fail("empty SysEx encoding is not empty");
    }

    Bytes data;
    for (unsigned i = 0; i < 1024u; ++i) {
        data.push_back(static_cast<unsigned char>(i & 0xFFu));
    }

    Bytes encoded = syx_enc(data);
    if (encoded.size() != 1171u) {
        fail("SysEx encoding produced " + std::to_string(encoded.size()) +
             " bytes, expected 1171");
    }
    if (encoded.front() != 0x00u || encoded.back() != 0x7Fu) {
        fail("SysEx encoding header or final data byte is wrong");
    }

    Bytes words = pack_words(0xC0000000u, 0x00000100u);
    const Bytes expected = {0x00, 0x00, 0x00, 0xC0, 0x00, 0x01, 0x00, 0x00};
    if (words != expected) {
        fail("word packing is wrong");
    }

    std::cout << "sysex_boot self-test: PASS\n";
}

void list_ports()
{
    RtMidiIn input;
    RtMidiOut output;

    std::cout << "MIDI inputs:\n";
    for (unsigned i = 0; i < input.getPortCount(); ++i) {
        std::cout << "  [" << i << "] " << input.getPortName(i) << "\n";
    }

    std::cout << "MIDI outputs:\n";
    for (unsigned i = 0; i < output.getPortCount(); ++i) {
        std::cout << "  [" << i << "] " << output.getPortName(i) << "\n";
    }
}

struct Options {
    std::string bootloader = "bin/sysex_boot.bin";
    std::string input_port;
    std::string output_port;
    size_t chunk = 256;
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
                   arg == "--chunk") {
            if (i + 1 >= argc) {
                fail(arg + " needs a value");
            }
            std::string value = argv[++i];
            if (arg == "--in-port") {
                options.input_port = value;
            } else if (arg == "--out-port") {
                options.output_port = value;
            } else {
                options.chunk = parse_size(value, arg);
            }
        } else if (!arg.empty() && arg[0] == '-') {
            fail("unknown option " + arg);
        } else if (!have_bootloader) {
            options.bootloader = arg;
            have_bootloader = true;
        } else {
            fail("unexpected argument " + arg);
        }
    }

    return options;
}

void print_usage(const char *program)
{
    std::cout
        << "Usage: " << program << " [options] [bootloader.bin]\n"
        << "\n"
        << "Load the ElectribeOS SD-card bootloader through an Electribe 2.\n"
        << "The bootloader then reads the kernel .bin from the SD card.\n"
        << "\n"
        << "Options:\n"
        << "  --in-port NAME|INDEX     MIDI input (default: first Electribe)\n"
        << "  --out-port NAME|INDEX    MIDI output (default: first Electribe)\n"
        << "  --chunk N                transfer chunk size, 1..1024 (default: 256)\n"
        << "  --dry-run                load and validate the file, do not send\n"
        << "  --self-test              run the codec self-test\n"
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

    std::cout << "bootloader: " << options.bootloader << " ("
              << bootloader.size() << " bytes)\n";
    std::cout << "entry:      0x" << hex_u32(BOOT_ENTRY) << "\n";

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
    std::cout << "loading the SD-card bootloader...\n";
    load_first_stage(midi, bootloader, options.chunk);
    std::cout << "executing the SD-card bootloader...\n";
    execute_bootloader(midi);
    std::cout << "done; the Electribe should show the SD-card browser\n";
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
