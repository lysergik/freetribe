/*----------------------------------------------------------------------

                     This file is part of Freetribe

                https://github.com/bangcorrupt/freetribe

                                License

                   GNU AFFERO GENERAL PUBLIC LICENSE
                      Version 3, 19 November 2007

                           AGPL-3.0-or-later

 Freetribe is free software: you can redistribute it and/or modify it
under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

     Freetribe is distributed in the hope that it will be useful,
      but WITHOUT ANY WARRANTY; without even the implied warranty
        of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
          See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

                       Copyright bangcorrupt 2023

----------------------------------------------------------------------*/

/**
 * @file    dev_cpu_ipc.h
 *
 * @brief   Public API for high-bandwidth communication with the DSP.
 */

#ifndef DEV_DSP_IPC_H
#define DEV_DSP_IPC_H

#ifdef __cplusplus
extern "C" {
#endif

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
	IPC_SUCCESS = 0,
	IPC_FAILED,
	IPC_INVALID_ARGUMENT,
	IPC_QUEUE_FULL,
	IPC_DRIVER_LOCKED,
} t_ipc_status;

/*----- Extern variable declarations ---------------------------------*/

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Initialize high speed communication channel with the DSP.
 */
void dev_dsp_ipc_init();

/**
 * @brief   Request to transfer data to the DSP memory.
 * 
 * @param   dsp_address   Address in the DSP's virtual memory map to write to.
 * @param   buffer        Pointer to the buffer of 32-bit values to write
 * @param   count         Number of 32-bit values to write.
 * @param   callback      Function to call when failed or completed.
 * @param   user_ctx      User provided context for callback.
 */
t_ipc_status dev_dsp_ipc_transfer(u32 dsp_address,
								  const u32* buffer,
								  u16 count,
								  void (*callback)(void *, t_ipc_status),
								  void *user_ctx);

/**
 * @brief   Request a buffer of data from the DSP's memory.
 * 
 * @param   dsp_address   Address in the DSP's virtual memory map to read from.
 * @param   destination   Pointer to buffer of 32-bit values to write read memory from.
 * @param   count         Number of 32-bit values to request.
 * @param   callback      Function to call when failed or completed.
 * @param   user_ctx      User provided context for callback.
 */
t_ipc_status dev_dsp_ipc_read(u32 dsp_address,
							  u32 *destination,
							  u16 count,
							  void (*callback)(void *, t_ipc_status),
							  void *user_ctx);

/**
 * @brief   Run transfer callbacks queued by the interrupt handlers.
 *
 * Call from a task, once a pass. Completions are queued rather than called in
 * the interrupt, so a callback can take a mutex, post to a FreeRTOS queue or
 * block without stalling the bus.
 *
 * @return  Number of completions handled.
 */
u32 dev_dsp_ipc_poll(void);

/** True when the bus latched an error and refuses transfers. */
bool dev_dsp_ipc_failed(void);

/**
 * @brief   Clear a latched bus error and re-arm the channel.
 *
 * @return  true if there was an error to clear.
 */
bool dev_dsp_ipc_reset(void);

/**
 * @brief   Fail every queued and in-flight transfer, then re-arm the bus.
 *
 * For a response that never came: callbacks run with IPC_FAILED instead of
 * waiting forever. Returns the number of transfers failed.
 */
u32 dev_dsp_ipc_abort(void);

#ifdef __cplusplus
}
#endif
#endif

/*----- End of file --------------------------------------------------*/
