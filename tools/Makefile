CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Werror
CXXFLAGS += -std=c++17
LDFLAGS ?=
LDLIBS ?=

RTMIDI_CFLAGS := $(shell pkg-config --cflags rtmidi 2>/dev/null)
RTMIDI_LIBS := $(shell pkg-config --libs rtmidi 2>/dev/null)

ifeq ($(strip $(RTMIDI_LIBS)),)
RTMIDI_CFLAGS := -I/usr/include/rtmidi
RTMIDI_LIBS := -lrtmidi
endif

CPPFLAGS += $(RTMIDI_CFLAGS)
LDLIBS += $(RTMIDI_LIBS)

.PHONY: all test clean help

all: sysex_boot

sysex_boot: sysex_boot.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)

test: sysex_boot
	./sysex_boot --self-test

clean:
	rm -f sysex_boot

help:
	@printf '%s\n' \
		'make            build tools/sysex_boot' \
		'make test       run the codec and kernel-trailer self-test' \
		'make clean      remove the binary' \
		'' \
		'Needs librtmidi-dev (Debian/Ubuntu):' \
		'  sudo apt-get install -y librtmidi-dev'
