/*
 * Minimal exception vectors for the SysEx bootloader.
 *
 * The bootloader does not use interrupts. These handlers only keep the
 * startup vector table complete; a fault stops the CPU instead of pulling in
 * the full kernel fatal-error UI.
 */

        .global UndefInstHandler
        .global SWIHandler
        .global AbortHandler
        .global IRQHandler
        .global FIQHandler

        .text
        .align 2
        .code 32

UndefInstHandler:
        b       UndefInstHandler

SWIHandler:
        b       SWIHandler

AbortHandler:
        b       AbortHandler

IRQHandler:
        b       IRQHandler

FIQHandler:
        b       FIQHandler
