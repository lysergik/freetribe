# Build image for ElectribeOS.
#
# Two cross compilers, no host toolchain needed:
#
#   docker build -t electribeos .
#   docker run --rm -v "$PWD:/freetribe" electribeos ./build.sh firmware
#
# The output lands in build/kernel/kernel.bin and build/dsp/boot.ldr in the
# checkout. .devcontainer/devcontainer.json uses this same image.

FROM debian:bookworm

# ca-certificates must be installed before the https download below. gcc,
# binutils and newlib for the ARM are Debian packages; gdb-multiarch and
# OpenOCD are for the board, not for the build.
RUN apt-get update && \
    apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        file \
        gcc-arm-none-eabi \
        binutils-arm-none-eabi \
        libnewlib-arm-none-eabi \
        libnewlib-dev \
        cmake \
        ninja-build \
        pkg-config \
        librtmidi-dev \
        gdb-multiarch \
        openocd \
        git \
        python3 \
        sudo \
        wget \
        xxd && \
    apt-get clean && \
    rm -rf /var/lib/apt/lists/*

# The Blackfin compiler has no Debian package. 2014R1 is the last Analog
# Devices release for the BF527; it unpacks to /opt/uClinux/bfin-elf, which is
# where build.sh looks when BFIN_TOOLCHAIN is not set. The version check makes
# a broken or truncated download fail the build here, not later.
RUN wget --progress=dot:giga --no-check-certificate \
        -O /tmp/blackfin-toolchain.tar.bz2 \
        "https://sourceforge.net/projects/adi-toolchain/files/2014R1/2014R1-RC2/x86_64/blackfin-toolchain-elf-gcc-4.3-2014R1-RC2.x86_64.tar.bz2/download" && \
    tar -xjf /tmp/blackfin-toolchain.tar.bz2 -C / && \
    rm /tmp/blackfin-toolchain.tar.bz2 && \
    /opt/uClinux/bfin-elf/bin/bfin-elf-gcc --version

# Debian keeps newlib's headers and libraries apart; the build takes both
# halves when LIB_C does not name one root.
ENV NEWLIB_INC=/usr/include/newlib
ENV NEWLIB_LIB=/usr/lib/arm-none-eabi/newlib

ENV BFIN_TOOLCHAIN=/opt/uClinux/bfin-elf/bin
ENV PATH=/opt/uClinux/bfin-elf/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

# The devcontainer runs as this user, and a bind-mounted checkout stays
# writable because useradd gives it uid 1000.
RUN useradd -G sudo -ms /bin/bash user && \
    echo "ALL ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/user && \
    chmod 0440 /etc/sudoers.d/user

USER user
WORKDIR /freetribe

# CMD, not ENTRYPOINT: `docker run image ./build.sh firmware` must replace it.
CMD ["/bin/bash"]
