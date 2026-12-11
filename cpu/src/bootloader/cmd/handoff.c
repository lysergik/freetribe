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
 * @file    handoff.c
 *
 * @brief   Methods for establishing compatible hardware state.
 * 
 * @author  vanasoft23 (mvandijk303@gmail.com)
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#include <hw_syscfg0_AM1808.h>
#include <hw_aintc.h>
#include <soc_AM1808.h>
#include <csl_interrupt.h>
#include <csl_cp15.h>
#include <csl_cpu.h>
#include <csl_gpio.h>

#include "per_uart.h"
#include "per_spi.h"
#include "per_timer.h"
#include "per_aintc.h"
#include "per_gpio.h"
#include "per_pinmux.h"

#include "dev_lcd.h"
#include "dev_sdcard.h"

#include "usb/boot_usb.h"


/*----- Static function prototypes -----------------------------------*/

static void _drain_write_buffer(void);

#if 0
extern void boot_sanitize_and_jump(void) __attribute__((noreturn));
void boot_sanitize_ddr_and_caches(void);
#endif

/*----- Extern function implementations ------------------------------*/

static void _drain_write_buffer(void)
{
        asm volatile("mcr p15, 0, r0, c7, c10, 4" : : : "r0");
}

#if 0

__attribute__((noreturn))
void handoff_factory_firmware(void)
{
	// Patch over product ID check; otherwise what lies in firmware
	// MUST be the same firmware.
	// @TODO: check if can still boot with broken flash (bad checksum etc)
	*(u8*)0xc0025e4f = 0xea;

	// Disable interrupts
	CPUirqd();
	CPUfiqd();
	IntGlobalDisable();
	// HWREG(SOC_SPI_1_REGS + SPI_SPIPC(0)) = 0x01010e00;
	// HWREG(SOC_SPI_1_REGS + SPI_SPIPC(1)) = 0x00000003;

	// Uninitialize peripherals used by bootloader that
	// firmware expects not to be initialized.
	per_spi_unregister_interrupts(0); // LCD
	boot_usb_terminate();
	per_uart_terminate(0); // MCU UART
	dev_sdcard_terminate();

	// Match GPIO
	GPIOBankOutputDataSet(SOC_GPIO_0_REGS, 0, 0x0);
	GPIOBankDirModeSet(SOC_GPIO_0_REGS, 0, 0xffffffff);

	// Match pinmux. Factory flash driver bitbangs SPI CS pins
	HWREG(SOC_SYSCFG_0_REGS + SYSCFG0_PINMUX(5)) = 0x81118188;

	// Point vector table to DDR
	CP15HighVectorDisable();
	HWREG(SOC_AINTC_0_REGS + AINTC_VBR) = 0xC0000000;

	////// boot_sanitize_and_jump();
	while(1){}
}

__attribute__((noreturn))
void handoff_freetribe_kernel(void)
{
	// Disable interrupts
	CPUirqd();
	CPUfiqd();
	IntGlobalDisable();

	// Uninitialize peripherals used by bootloader that
	// firmware expects not to be initialized.
	per_spi_unregister_interrupts(0); // LCD
	boot_usb_terminate();
	per_uart_terminate(0); // MCU UART
	dev_sdcard_terminate();

	// Match GPIO
	// GPIOBankOutputDataSet(SOC_GPIO_0_REGS, 0, 0x0);
	// GPIOBankDirModeSet(SOC_GPIO_0_REGS, 0, 0xffffffff);

	// Match pinmux
	// HWREG(SOC_SYSCFG_0_REGS + SYSCFG0_PINMUX(5)) = 0x81118188;

	// // Point vector table to DDR
	// CP15HighVectorDisable();
	// HWREG(SOC_AINTC_0_REGS + AINTC_VBR) = 0xC0000000;

	///////// boot_sanitize_and_jump();
	while(1){}
}

#endif




__attribute__((noreturn))
void handoff_program(u32 entry_addr)
{
	CPUirqd();
	CPUfiqd();
	IntGlobalDisable();

	per_spi_unregister_interrupts(0);
	boot_usb_terminate();
	per_uart_terminate(0);
	dev_sdcard_terminate();
	
	// Match GPIO
	GPIOBankOutputDataSet(SOC_GPIO_0_REGS, 0, 0x0);
	GPIOBankDirModeSet(SOC_GPIO_0_REGS, 0, 0xffffffff);

	// Match pinmux. Factory flash driver bitbangs SPI CS pins
	HWREG(SOC_SYSCFG_0_REGS + SYSCFG0_PINMUX(5)) = 0x81118188;

	// Point vector table to DDR
	CP15HighVectorDisable();
	HWREG(SOC_AINTC_0_REGS + AINTC_VBR) = 0xC0000000;

	CP15DCacheCleanFlush();
	_drain_write_buffer();
	CP15ICacheFlush();

	asm volatile(
		"bx %0"
		:
		: "r"(entry_addr)
		: "memory"
	);

	for (;;)
		;
}


#if 0
/* CACHE LEGEN */
extern u8 _ddr2_start;
extern u8 _program_ddr_end;
#define ALLOWED_DDR_START ((u32)(uintptr_t)&_ddr2_start)
#define ALLOWED_DDR_END   ((u32)(uintptr_t)&_program_ddr_end)

/**
 * @brief   Puts memory into a known hardware state.
 *
 * @details
 * First cleans and invalidates the D-cache.
 * Then zeroes the rest of 62 MiB of DDR (right above firmware image).
 * Finally, the instruction cache is invalidated.
 */
void boot_sanitize_ddr_and_caches(void)
{
	CP15DCacheCleanFlush();

	// Use uncached DDR alias, that's why we start at 0xC4200000.
	u32 *ptr = (u32 *)0xC4200000;
	u32 *end = (u32 *)0xC8000000;
	while (ptr < end)
		*ptr++ = 0;
	_drain_write_buffer();

	CP15ICacheFlush();
}

#endif

#if 0
/* AINTC mappings taken straight from SBL decompilation */
static void factory_sbl_aintc_channel_mappings()
{
    const u32 baseAddr = SOC_AINTC_0_REGS;

    const u32 DAT_800023fc = 0xC3C00838;
    for (int c = 0; c < 0x65; c = c + 1) {
        HWREG(DAT_800023fc + c * 4) = 0;
    }
    HWREG(DAT_800023fc + 0xe8) = 3;
    HWREG(DAT_800023fc + 0xd4) = 6;
    HWREG(DAT_800023fc + 0x110) = 5;
    HWREG(DAT_800023fc + 0x54) = 8;
    HWREG(DAT_800023fc + 0x40) = 4;

    HWREG(baseAddr + 0x400) = 0;
    HWREG(baseAddr + 0x404) = 0;
    HWREG(baseAddr + 0x408) = 0;
    HWREG(baseAddr + 0x40c) = 0;
    HWREG(baseAddr + 0x410) = 4;
    HWREG(baseAddr + 0x414) = 0x800;
    HWREG(baseAddr + 0x418) = 0;
    HWREG(baseAddr + 0x41c) = 0;
    HWREG(baseAddr + 0x420) = 0;
    HWREG(baseAddr + 0x424) = 0;
    HWREG(baseAddr + 0x428) = 0;
    HWREG(baseAddr + 0x42c) = 0;
    HWREG(baseAddr + 0x430) = 0;
    HWREG(baseAddr + 0x434) = 0x600;
    HWREG(baseAddr + 0x438) = 0x30000;
    HWREG(baseAddr + 0x43c) = 0;
    HWREG(baseAddr + 0x440) = 0;
    HWREG(baseAddr + 0x444) = 5;
}
#endif