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
          -I../cpu/src/api \
          -I../cpu/src/kernel \
          -I../cpu/src/kernel/device \
          -I../cpu/src/kernel/service \
          -I../cpu/src/user \
          -I../cpu/lib \
          -I../common

SHARED_DIR := ../common/apps/electribeos
APP_DIR := ../cpu/src/apps/electribeos

SOURCES := test_eos.c \
           test_host.c \
           test_seq.c \
           test_engine.c \
           test_sample.c \
           test_song.c \
           test_project.c \
           test_param.c \
           test_midi.c \
           test_midi_clock.c \
           test_storage.c \
           test_ui.c \
           test_screen.c \
           test_panel.c \
           test_panel_led.c \
           test_actions.c \
           test_app_routes.c \
           test_record.c \
           test_step.c \
           test_proto.c \
           test_bootlog.c \
           ../cpu/src/kernel/knl_bootlog.c \
           $(SHARED_DIR)/eos_playhead.c \
           $(SHARED_DIR)/eos_fx_engine.c \
           $(SHARED_DIR)/eos_live.c \
           $(SHARED_DIR)/eos_sample.c \
           $(SHARED_DIR)/eos_sample_bank.c \
           $(SHARED_DIR)/eos_sample_arena.c \
           $(SHARED_DIR)/eos_wav.c \
           $(SHARED_DIR)/eos_song.c \
           $(SHARED_DIR)/eos_project.c \
           $(APP_DIR)/eos_publish.c \
           $(APP_DIR)/eos_lock.c \
           $(APP_DIR)/eos_ui.c \
           $(APP_DIR)/eos_display.c \
           $(APP_DIR)/eos_gfx.c \
           $(APP_DIR)/eos_screen.c \
           $(APP_DIR)/eos_panel_nav.c \
           $(APP_DIR)/eos_panel_actions.c \
           $(APP_DIR)/eos_sync.c \
           $(APP_DIR)/eos_chain.c \
           $(APP_DIR)/eos_patch.c \
           $(APP_DIR)/eos_midi.c \
           $(APP_DIR)/eos_midi_clock.c \
           $(SHARED_DIR)/eos_param.c \
           $(SHARED_DIR)/eos_fx.c \
           $(SHARED_DIR)/eos_mod.c \
           $(SHARED_DIR)/eos_glide.c \
           $(SHARED_DIR)/eos_env.c \
           $(APP_DIR)/eos_scene.c \
           $(APP_DIR)/eos_storage.c \
           $(APP_DIR)/eos_app_panel.c \
           $(APP_DIR)/eos_app_midi.c \
           $(APP_DIR)/eos_app_sample.c \
           ../cpu/src/kernel/service/svc_panel_led.c \
           ../cpu/src/kernel/device/dev_dsp_boot.c \
           ../cpu/src/kernel/device/dev_dsp_guard.c

.PHONY: all test dsp sanitize syntax kernel_syntax docs clean test_program_loader test_program_loader_san

all: test dsp

docs:
	python3 check_docs.py
	python3 ../tools/verify_bringup_log.py --self-test

test: test_eos test_uevent test_svc_midi test_program_loader
	./test_eos
	./test_uevent
	./test_svc_midi
	./test_program_loader

# The DSP engine, run on the host against the shared block mapped at the
# address it uses on target. It makes sound, so the checks are about samples.
DSP_MODULE := $(wildcard ../dsp/src/modules/electribeos/*.c)

DSP_LIBS := $(SHARED_DIR)/eos_playhead.c \
            $(APP_DIR)/eos_publish.c \
            $(SHARED_DIR)/eos_fx_engine.c \
            $(SHARED_DIR)/eos_fx.c \
            $(SHARED_DIR)/eos_live.c \
            $(SHARED_DIR)/eos_sample.c \
            $(SHARED_DIR)/eos_sample_bank.c \
            $(SHARED_DIR)/eos_sample_arena.c \
            $(SHARED_DIR)/eos_mod.c \
            $(SHARED_DIR)/eos_env.c \
            $(SHARED_DIR)/eos_sat.c \
            $(SHARED_DIR)/eos_glide.c \
            $(SHARED_DIR)/eos_param.c

DSP_INCLUDES := -I../dsp/src/kernel \
                -I../dsp/src/kernel/system

test_dsp: test_dsp.c $(DSP_MODULE) $(DSP_LIBS)
	$(CC) $(CFLAGS) $(DSP_INCLUDES) -o $@ test_dsp.c $(DSP_MODULE) $(DSP_LIBS) -lm $(LDFLAGS)

dsp: test_dsp
	./test_dsp

# The firmware halves need the cross toolchains to build, but the host
# compiler still catches type and warning mistakes in the code that only runs
# on target. Nothing is linked, so the target headers and libraries are not
# needed either.
SYNTAX_FLAGS := -std=c99 -Wall -Wextra -Werror -fsyntax-only

APP_INCLUDES := -I../common \
                -I../common/apps/electribeos \
                -I../cpu/src/apps/electribeos \
                -I../cpu/src/api \
                -I../cpu/src/kernel \
                -I../cpu/src/kernel/device \
                -I../cpu/src/kernel/peripheral \
                -I../cpu/src/kernel/service \
                -I../cpu/src/kernel/system \
                -I../cpu/src/user \
                -I../cpu/src/bootloader \
                -I../cpu/lib \
                -I../cpu/lib/FatFS

DSP_INCLUDES := -I../common \
                -I../common/apps/electribeos \
                -I../dsp/src/kernel \
                -I../dsp/src/kernel/system

APP_SOURCES := $(wildcard ../cpu/src/apps/electribeos/*.c)
DSP_SOURCES := $(wildcard ../dsp/src/modules/electribeos/*.c)

syntax:
	@for f in $(APP_SOURCES); do \
	    echo "  CHECK $$f"; \
	    $(CC) $(SYNTAX_FLAGS) $(APP_INCLUDES) $$f || exit 1; \
	done
	@for f in $(DSP_SOURCES); do \
	    echo "  CHECK $$f"; \
	    $(CC) $(SYNTAX_FLAGS) $(DSP_INCLUDES) $$f || exit 1; \
	done

# The kernel sources cannot be built here: the FreeRTOS submodule is not
# checked out and the target needs a cross compiler. They can still be parsed
# against the declarations in stubs/freertos, which catches signatures and
# types. Nothing links against the stubs.
KERNEL_INCLUDES := -Istubs \
                   -Istubs/freertos \
                   -I../common \
                   -I../common/apps/electribeos \
                   -I../cpu/src/apps/electribeos \
                   -I../cpu/src/api \
                   -I../cpu/src/kernel \
                   -I../cpu/src/kernel/device \
                   -I../cpu/src/kernel/peripheral \
                   -I../cpu/src/kernel/service \
                   -I../cpu/src/kernel/system \
                   -I../cpu/src/kernel/system/rtos \
                   -I../cpu/src/user \
                   -I../cpu/src/resources \
                   -I../cpu/lib \
                   -I../cpu/lib/am1802-csl/src \
                   -I../cpu/lib/am1802-csl/src/hardware \
                   -I../cpu/lib/FatFS \
                   -I../cpu/src/bootloader

KERNEL_SOURCES := ../cpu/src/kernel/main.c \
                  ../cpu/src/kernel/knl_bootlog.c \
                  ../cpu/src/kernel/knl_sdlog.c \
                  ../cpu/src/kernel/knl_tasks.c \
                  ../cpu/src/kernel/device/dev_board.c \
                  ../cpu/src/kernel/device/dev_dsp_boot.c \
                  ../cpu/src/kernel/device/dev_dsp_ipc.c \
                  ../cpu/src/kernel/service/svc_display.c \
                  ../cpu/src/kernel/service/svc_dsp.c \
                  ../cpu/src/kernel/service/svc_midi.c \
                  ../cpu/src/kernel/service/svc_panel.c \
                  ../cpu/src/kernel/service/svc_panel_led.c \
                  ../cpu/src/user/usr_main.c \
                  ../cpu/src/api/freetribe.c \
                  ../cpu/src/apps/electribeos/eos_storage_fatfs.c \
                  ../cpu/src/apps/electribeos/electribeos.c \
                  ../cpu/src/apps/electribeos/eos_app_panel.c \
                  ../cpu/src/apps/electribeos/eos_app_sample.c

kernel_syntax:
	@for f in $(KERNEL_SOURCES); do \
	    echo "  CHECK $$f"; \
	    $(CC) $(SYNTAX_FLAGS) -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
	        $(KERNEL_INCLUDES) $$f || exit 1; \
	done
# No kernel source includes the real port header, because the stubs replace
# the FreeRTOS tree. Parse it directly, with GNU C because the target compiler
# is GNU and the port uses the asm keyword. Inline assembly is not assembled
# here: this catches type and clobber-list mistakes only.
	@echo "  CHECK portmacro.h"
	@$(CC) -std=gnu99 -Wall -Wextra -Werror -fsyntax-only $(KERNEL_INCLUDES) \
	    -include FreeRTOSConfig.h -include portmacro.h -x c /dev/null

# Same checks with the address and undefined behaviour checkers, which catch
# out of bounds reads that still pass. Run it before a release. The binary has
# its own name: reusing test_eos would leave the plain build in place, because
# make does not know the flags changed.
test_eos_san: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
test_eos_san: LDFLAGS += -fsanitize=address,undefined
test_eos_san: $(SOURCES)
	$(CC) $(CFLAGS) -o $@ $(SOURCES) -lm $(LDFLAGS)

test_uevent_san: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
test_uevent_san: LDFLAGS += -fsanitize=address,undefined
test_uevent_san: test_uevent.c ../cpu/src/kernel/knl_tasks.c \
                 ../cpu/src/kernel/knl_bootlog.c
	$(CC) $(CFLAGS) -DDEBUG $(KERNEL_INCLUDES) -o $@ test_uevent.c \
	    ../cpu/src/kernel/knl_tasks.c ../cpu/src/kernel/knl_bootlog.c \
	    $(LDFLAGS)

test_dsp_san: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
test_dsp_san: LDFLAGS += -fsanitize=address,undefined
test_dsp_san: test_dsp.c $(DSP_MODULE) $(DSP_LIBS)
	$(CC) $(CFLAGS) $(DSP_INCLUDES) -o $@ test_dsp.c $(DSP_MODULE) $(DSP_LIBS) -lm $(LDFLAGS)

test_svc_midi_san: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
test_svc_midi_san: LDFLAGS += -fsanitize=address,undefined
test_svc_midi_san: test_svc_midi.c ../cpu/src/kernel/service/svc_midi.c
	$(CC) $(CFLAGS) $(KERNEL_INCLUDES) -o $@ test_svc_midi.c \
	    ../cpu/src/kernel/service/svc_midi.c $(LDFLAGS)

sanitize: test_eos_san test_dsp_san test_uevent_san test_svc_midi_san test_program_loader_san
	./test_eos_san
	./test_dsp_san
	./test_uevent_san
	./test_svc_midi_san
	./test_program_loader_san

test_eos: $(SOURCES)
	$(CC) $(CFLAGS) -o $@ $(SOURCES) -lm $(LDFLAGS)

# The kernel's user event queue, with the FreeRTOS calls replaced by a small
# fake. It proves the drop count and the pump limit, not the scheduler.
test_uevent: test_uevent.c ../cpu/src/kernel/knl_tasks.c \
             ../cpu/src/kernel/knl_bootlog.c
	$(CC) $(CFLAGS) -DDEBUG $(KERNEL_INCLUDES) -o $@ test_uevent.c \
	    ../cpu/src/kernel/knl_tasks.c ../cpu/src/kernel/knl_bootlog.c

# The MIDI service state machine, with the FSM and UART replaced by stubs.
test_svc_midi: test_svc_midi.c ../cpu/src/kernel/service/svc_midi.c
	$(CC) $(CFLAGS) $(KERNEL_INCLUDES) -o $@ test_svc_midi.c \
	    ../cpu/src/kernel/service/svc_midi.c

# The bootloader's program detector accepts ELF, VSB and the flat kernel.bin
# trailer. The test maps the DDR window low so it can exercise the copy.
PROGRAM_LOADER_SOURCES := test_program_loader.c \
                          ../cpu/src/bootloader/cmd/program_loader.c
PROGRAM_LOADER_FLAGS := -I../cpu/src/bootloader \
                        -I../cpu/src/bootloader/cmd \
                        -no-pie \
                        -Wl,--defsym=_ddr2_start=0x10000000 \
                        -Wl,--defsym=_program_ddr_end=0x10002000

test_program_loader: $(PROGRAM_LOADER_SOURCES)
	$(CC) $(CFLAGS) $(PROGRAM_LOADER_FLAGS) -o $@ $(PROGRAM_LOADER_SOURCES)

test_program_loader_san: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
test_program_loader_san: LDFLAGS += -fsanitize=address,undefined
test_program_loader_san: $(PROGRAM_LOADER_SOURCES)
	$(CC) $(CFLAGS) $(PROGRAM_LOADER_FLAGS) -o $@ $(PROGRAM_LOADER_SOURCES) $(LDFLAGS)

clean:
	rm -f test_eos test_eos_san test_dsp test_dsp_san test_uevent \
	      test_uevent_san test_svc_midi test_svc_midi_san \
	      test_program_loader test_program_loader_san \
	      bench_dsp bench_pcs icount

# What the engine costs. The benchmark times a 128 frame block at a chosen
# load; icount single steps one block and counts instructions, because this
# machine has no performance counters to borrow.
bench_dsp: bench_dsp.c $(DSP_MODULE) $(DSP_LIBS)
	$(CC) $(CFLAGS) $(DSP_INCLUDES) -o $@ bench_dsp.c $(DSP_MODULE) $(DSP_LIBS) -lm $(LDFLAGS)

bench: bench_dsp
	./bench_dsp

icount: icount.c
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror -o $@ icount.c

# The same benchmark, not position independent, so that the addresses the
# counter reports are the addresses nm and objdump print.
bench_pcs: bench_dsp.c $(DSP_MODULE) $(DSP_LIBS)
	$(CC) $(CFLAGS) $(DSP_INCLUDES) -no-pie -o $@ bench_dsp.c $(DSP_MODULE) $(DSP_LIBS) -lm $(LDFLAGS) -no-pie

.PHONY: bench report
