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
 along with this program.  If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    eos_app_midi.h
 *
 * @brief   App bridge from parsed MIDI control changes to the live pattern.
 *
 * The kernel MIDI task parses the TRS byte stream and posts a control change
 * to the user task. This bridge feeds that event to the transport-free
 * router for the selected part and marks the pattern dirty when a mapped
 * value lands. The normal publish loop sends the change to the DSP.
 */

#ifndef EOS_APP_MIDI_H
#define EOS_APP_MIDI_H

/*----- Extern function prototypes -----------------------------------*/

/** Register the control change callback and reset the router state. */
void eos_app_midi_attach(void);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_APP_MIDI_H */
