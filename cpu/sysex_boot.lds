/*
 * Linker script for the second-stage SysEx bootloader.
 *
 * The Hacktribe Freetribe loader copies this image to 0x80000000 and jumps
 * there. Keep the image and BSS below the MMU page table at 0x8001C000.
 */

OUTPUT_FORMAT("elf32-littlearm", "elf32-littlearm", "elf32-littlearm")
OUTPUT_ARCH(arm)

VECTOR_TABLE_SIZE = 0x80;
STACK_SIZE = 0x1F80;
MMU_PAGE_TABLE_SIZE = 0x4000;
OC_CODE_HEADROOM_SIZE = 0x800;

MEMORY
{
    OC_RAM (rwx)       : ORIGIN = 0x80000000, LENGTH = 112K
    OC_MMU_RAM (rw)    : ORIGIN = 0x8001C000, LENGTH = 16K
    ARM_RAM (rwx)      : ORIGIN = 0xFFFF0000, LENGTH = 8K
}

SECTIONS
{
    .rsthand :
    {
        *init.S.o(.text)
    } > OC_RAM

    .text : ALIGN(4)
    {
        *(.text .text.*)
        *(.rodata .rodata.*)
    } > OC_RAM

    .ARM.extab : ALIGN(4)
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > OC_RAM

    .ARM.exidx : ALIGN(4)
    {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
    } > OC_RAM

    .data : ALIGN(4)
    {
        *(.data .data.*)
    } > OC_RAM

    .bss : ALIGN(8)
    {
        _bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        _bss_end = .;
    } > OC_RAM

    ASSERT(. + OC_CODE_HEADROOM_SIZE <= ORIGIN(OC_MMU_RAM),
           "SysEx bootloader image and BSS overlap the MMU page table")

    .mmu_page_table ORIGIN(OC_MMU_RAM) (NOLOAD) :
    {
        _mmu_page_table_start = .;
        KEEP(*(.mmu_page_table))
        . = ALIGN(0x4000);
        _mmu_page_table_end = .;
    } > OC_MMU_RAM

    ASSERT(SIZEOF(.mmu_page_table) == MMU_PAGE_TABLE_SIZE,
           "SysEx bootloader MMU page table must occupy exactly 16 KiB")

    .vector_table ORIGIN(ARM_RAM) (NOLOAD) : ALIGN(8)
    {
        _vector_table = .;
        . += VECTOR_TABLE_SIZE;
    } > ARM_RAM

    .stack (NOLOAD) : ALIGN(8)
    {
        _stack_low = .;
        . += STACK_SIZE;
        _stack = .;
    } > ARM_RAM
}
