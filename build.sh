#!/usr/bin/env bash
#
# One entry point for a Debian or Ubuntu machine, a container or a Codespace:
# install the toolchains the project needs, build both processors, run the
# host test suites. This is the Dockerfile's setup without Docker.
#
#     ./build.sh --install       apt packages and the Blackfin toolchain
#     ./build.sh doctor          report what is installed and what is missing
#     ./build.sh host            host test suites (no toolchain needed)
#     ./build.sh firmware        ARM kernel + Blackfin DSP
#     ./build.sh all             host, then firmware (the default)
#     ./build.sh clean           remove build output
#
# The Blackfin toolchain is the one part with no Debian package: it is the
# 2014R1 release from Analog Devices, unpacked under /opt (or ~/.local/opt
# when not root), exactly as the Dockerfile does.

set -euo pipefail

cd "$(dirname "$0")"

BFIN_TARBALL_URL="https://sourceforge.net/projects/adi-toolchain/files/2014R1/2014R1-RC2/x86_64/blackfin-toolchain-elf-gcc-4.3-2014R1-RC2.x86_64.tar.bz2/download"

# The Dockerfile's package list, with two corrections: gdb-arm-none-eabi is
# not in bookworm (gdb-multiarch is), and dfu-util was still an open question.
APT_PACKAGES="
    build-essential
    gcc-arm-none-eabi
    binutils-arm-none-eabi
    libnewlib-arm-none-eabi
    libnewlib-dev
    gdb-multiarch
    cmake
    ninja-build
    openocd
    pkg-config
    librtmidi-dev
    python3
    git
    wget
    ca-certificates
    xxd
    file
"

JOBS="$(nproc 2>/dev/null || echo 4)"
COMMAND="all"
INSTALL=0

say()  { printf '\033[1m==>\033[0m %s\n' "$*"; }
warn() { printf 'warning: %s\n' "$*" >&2; }
die()  { printf 'error: %s\n' "$*" >&2; exit 1; }
have() { command -v "$1" >/dev/null 2>&1; }

if [ "$(id -u)" -eq 0 ]; then
    SUDO=""
elif have sudo; then
    SUDO="sudo"
else
    SUDO=""
fi

usage() {
    awk 'NR > 2 { if ($0 !~ /^#/) exit; sub(/^# ?/, ""); print }' "$0"
}

#
# Toolchain detection
#

# Prints the directory that holds bfin-elf-gcc's bin, or nothing.
bfin_bin() {
    local p

    for p in "${BFIN_TOOLCHAIN:-}" /opt/uClinux/bfin-elf/bin \
             "$HOME/.local/opt/uClinux/bfin-elf/bin"; do

        if [ -n "$p" ] && [ -x "$p/bfin-elf-gcc" ]; then
            echo "${p%/}"
            return 0
        fi
    done

    return 1
}

# Exports what CMakeLists.txt expects: the two compilers on PATH, and the
# newlib and gcc support directories that are otherwise guessed wrong on a
# multi version Debian install.
export_toolchain() {
    local bin

    if bin="$(bfin_bin)"; then
        export BFIN_TOOLCHAIN="$bin"
        case ":$PATH:" in
            *":$bin:"*) ;;
            *) PATH="$bin:$PATH"; export PATH ;;
        esac
    fi

    if [ -z "${LIB_GCC:-}" ]; then
        LIB_GCC="$(ls -d /usr/lib/gcc/arm-none-eabi/*/ 2>/dev/null |
                   sort -V | tail -1 || true)"
        export LIB_GCC="${LIB_GCC%/}"
    fi

    if [ -z "${LIB_C:-}" ]; then
        if [ -d /usr/lib/arm-none-eabi/include ]; then
            export LIB_C=/usr/lib/arm-none-eabi
        elif [ -d /usr/lib/arm-none-eabi/newlib/include ]; then
            export LIB_C=/usr/lib/arm-none-eabi/newlib
        fi
    fi

    # Debian and Ubuntu split newlib into headers and libraries; the ARM
    # release keeps both under one root. CMake takes the two halves.
    if [ -z "${NEWLIB_INC:-}" ] && [ -d /usr/include/newlib ]; then
        export NEWLIB_INC=/usr/include/newlib
    fi
    if [ -z "${NEWLIB_LIB:-}" ] && [ -d /usr/lib/arm-none-eabi/newlib ]; then
        export NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib
    fi
}

#
# Setup
#

install_deps() {
    [ -n "$SUDO" ] || [ "$(id -u)" -eq 0 ] ||
        die "installing needs root or sudo; run the apt and tarball steps by hand,
or use the devcontainer, which has both toolchains already"

    say "installing apt packages"
    $SUDO apt-get update -qq
    # shellcheck disable=SC2086
    DEBIAN_FRONTEND=noninteractive $SUDO apt-get install -y --no-install-recommends \
        $APT_PACKAGES

    if bfin_bin >/dev/null; then
        say "Blackfin toolchain already installed"
        return 0
    fi

    local prefix tmp

    if [ "$(id -u)" -eq 0 ]; then
        prefix=/opt
    else
        prefix="$HOME/.local/opt"
    fi

    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' RETURN

    say "downloading the Blackfin toolchain (about 100 MB)"
    wget --progress=dot:giga --no-check-certificate \
        -O "$tmp/bfin.tar.bz2" "$BFIN_TARBALL_URL"

    say "unpacking it into $prefix"
    tar -xjf "$tmp/bfin.tar.bz2" -C "$tmp"
    [ -d "$tmp/opt/uClinux/bfin-elf" ] ||
        die "the tarball did not contain opt/uClinux/bfin-elf"
    $SUDO mkdir -p "$prefix"
    $SUDO cp -a "$tmp/opt/uClinux" "$prefix/"
}

ensure_submodules() {
    [ -d .git ] || return 0

    if git submodule status 2>/dev/null | grep -q '^-'; then
        say "fetching submodules"
        git submodule update --init --recursive
    fi
}

#
# Commands
#

cmd_doctor() {
    local t

    export_toolchain

    for t in git cc g++ make cmake ninja pkg-config arm-none-eabi-gcc \
             arm-none-eabi-objcopy bfin-elf-gcc bfin-elf-ldr gdb-multiarch \
             openocd; do

        if have "$t"; then
            printf '  %-24s ok\n' "$t"
        else
            printf '  %-24s MISSING\n' "$t"
        fi
    done

    if have pkg-config && pkg-config --exists rtmidi 2>/dev/null; then
        printf '  %-24s ok\n' rtmidi
    else
        printf '  %-24s MISSING\n' rtmidi
    fi

    printf '  %-24s %s\n' LIB_GCC "${LIB_GCC:-unset}"
    printf '  %-24s %s\n' LIB_C "${LIB_C:-unset}"
    printf '  %-24s %s\n' NEWLIB_INC "${NEWLIB_INC:-unset}"
    printf '  %-24s %s\n' NEWLIB_LIB "${NEWLIB_LIB:-unset}"
    printf '  %-24s %s\n' BFIN_TOOLCHAIN "${BFIN_TOOLCHAIN:-unset}"

    if [ -d .git ]; then

        if git submodule status 2>/dev/null | grep -q '^-'; then
            printf '  %-24s missing (./build.sh runs the update)\n' submodules
        else
            printf '  %-24s ok\n' submodules
        fi
    fi
}

cmd_host() {
    say "host test suites"
    make -C test
}

cmd_firmware() {
    export_toolchain

    have cmake || die "cmake is missing; run ./build.sh --install"
    have arm-none-eabi-gcc ||
        die "arm-none-eabi-gcc is missing; run ./build.sh --install"
    have bfin-elf-gcc ||
        die "bfin-elf-gcc is missing; run ./build.sh --install"

    ensure_submodules

    say "configuring (electribeos-debug)"
    set -- --preset electribeos-debug
    [ -n "${NEWLIB_INC:-}" ] && set -- "$@" "-DNEWLIB_INC=$NEWLIB_INC"
    [ -n "${NEWLIB_LIB:-}" ] && set -- "$@" "-DNEWLIB_LIB=$NEWLIB_LIB"
    cmake "$@"

    say "building kernel, DSP and SD-card bootloader"
    cmake --build --preset electribeos-kernel --parallel "$JOBS"

    say "artifacts"
    find build \( -name '*.bin' -o -name '*.elf' -o -name '*.ldr' \) \
        2>/dev/null | sort || true
}

cmd_clean() {
    say "removing build output"
    rm -rf build
    make -C test clean
}

#
# Arguments
#

while [ $# -gt 0 ]; do

    case "$1" in
        --install)
            INSTALL=1
            shift
            ;;
        --jobs|-j)
            [ $# -ge 2 ] || die "--jobs needs a number"
            JOBS="$2"
            shift 2
            ;;
        --help|-h|help)
            usage
            exit 0
            ;;
        all|host|firmware|doctor|clean)
            COMMAND="$1"
            shift
            ;;
        *)
            die "unknown argument '$1' (try --help)"
            ;;
    esac
done

if [ "$INSTALL" -eq 1 ]; then
    install_deps
fi

export_toolchain

case "$COMMAND" in
    doctor)   cmd_doctor ;;
    host)     cmd_host ;;
    firmware) cmd_firmware ;;
    clean)    cmd_clean ;;
    all)
        cmd_doctor
        cmd_host
        cmd_firmware
        ;;
esac
