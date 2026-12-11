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
 * @file    test_eos.c
 *
 * @brief   The host suite entry point: run every concern, print one total.
 *
 * The checks live in one file per concern: test_seq.c is the sequencer,
 * test_engine.c the voice and modulation logic, test_sample.c the sample
 * bank and WAV import, test_storage.c storage and patch sync, test_ui.c the
 * panel and display, test_screen.c the shell, test_panel.c the screen stack
 * mapping, test_panel_led.c the LED message cache, test_actions.c the real
 * knob, storage and sample messages, test_param.c the parameter registry and
 * its generated page, lock and MIDI maps, test_midi.c the transport-free CC,
 * NRPN, program-change and realtime input, test_midi_clock.c the MIDI clock
 * follower and output generator, test_app_routes.c the panel save,
 * load and sample routes with no storage,
 * and test_proto.c the shared block ABI, publisher, patch file, live ring and
 * DSP request guard. A failure names its file and line.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

/*----- Extern function prototypes -----------------------------------*/

void run_proto(void);
void run_song(void);
void run_seq(void);
void run_engine(void);
void run_ui(void);
void run_screen(void);
void run_panel(void);
void run_panel_led(void);
void run_actions(void);
void run_app_routes(void);
void run_record(void);
void run_step(void);
void run_storage(void);
void run_sample(void);
void run_song(void);
void run_project(void);
void run_param(void);
void run_midi(void);
void run_midi_clock(void);
void run_bootlog(void);

/*----- Extern function implementations ------------------------------*/

int main(void) {

    run_proto();
    run_song();
    run_seq();
    run_engine();
    run_ui();
    run_screen();
    run_panel();
    run_panel_led();
    run_actions();
    run_app_routes();
    run_record();
    run_step();
    run_storage();
    run_sample();
    run_song();
    run_project();
    run_param();
    run_midi();
    run_midi_clock();
    run_bootlog();

    printf("%d checks, %d failures\n", g_checks, g_failures);

    return (g_failures == 0) ? 0 : 1;
}

/*----- End of file --------------------------------------------------*/
