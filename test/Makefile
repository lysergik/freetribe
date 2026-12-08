# Host tests for the portable half of ElectribeOS.
#
# The firmware needs both cross toolchains (arm-none-eabi and bfin-elf) and
# the submodules, neither of which exist on every machine. Everything that
# decides *when* and *what* to play is plain C, so it is tested here with
# the host compiler instead.

CC ?= gcc

CFLAGS ?= -std=c99 -O1 -g -Wall -Wextra -Werror \
          -I../common/apps/electribeos \
          -I../cpu/src/apps/electribeos \
          -I../common

SHARED_DIR := ../common/apps/electribeos
APP_DIR := ../cpu/src/apps/electribeos

SOURCES := test_eos.c \
           $(SHARED_DIR)/eos_playhead.c \
           $(SHARED_DIR)/eos_fx_engine.c \
           $(SHARED_DIR)/eos_live.c \
           $(SHARED_DIR)/eos_sample.c \
           $(SHARED_DIR)/eos_sample_bank.c \
           $(SHARED_DIR)/eos_sample_arena.c \
           $(SHARED_DIR)/eos_wav.c \
           $(APP_DIR)/eos_publish.c \
           $(APP_DIR)/eos_lock.c \
           $(APP_DIR)/eos_ui.c \
           $(APP_DIR)/eos_display.c \
           $(APP_DIR)/eos_sync.c \
           $(APP_DIR)/eos_chain.c \
           $(APP_DIR)/eos_patch.c \
           $(SHARED_DIR)/eos_param.c \
           $(SHARED_DIR)/eos_fx.c \
           $(SHARED_DIR)/eos_mod.c \
           $(SHARED_DIR)/eos_glide.c \
           $(SHARED_DIR)/eos_env.c \
           $(APP_DIR)/eos_scene.c \
           $(APP_DIR)/eos_seq.c \
           $(APP_DIR)/eos_storage.c

.PHONY: all test sanitize clean

all: test

test: test_eos
	./test_eos

# Same checks with the address and undefined behaviour checkers, which catch
# out of bounds reads that still pass. Run it before a release. The binary has
# its own name: reusing test_eos would leave the plain build in place, because
# make does not know the flags changed.
test_eos_san: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
test_eos_san: LDFLAGS += -fsanitize=address,undefined
test_eos_san: $(SOURCES)
	$(CC) $(CFLAGS) -o $@ $(SOURCES) -lm $(LDFLAGS)

sanitize: test_eos_san
	./test_eos_san

test_eos: $(SOURCES)
	$(CC) $(CFLAGS) -o $@ $(SOURCES) -lm $(LDFLAGS)

clean:
	rm -f test_eos test_eos_san
