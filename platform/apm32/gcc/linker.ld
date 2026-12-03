/* SPDX-License-Identifier: MIT */
/**
 * @file linker.ld
 * @brief GNU memory layout, startup symbols, and retained SRTOS registration tables.
 */
ENTRY(Reset_Handler)
MEMORY
{
    FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 128K
    RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 32K
}
PHDRS { vectors PT_LOAD FLAGS(4); code PT_LOAD FLAGS(5); ram PT_LOAD FLAGS(6); }

__srtos_msp_top = ORIGIN(RAM) + LENGTH(RAM); /* Initial main stack pointer used by the vector table. */
_end_stack = __srtos_msp_top;
_start_address_init_data = __data_load;
_start_address_data = __data_start;
_end_address_data = __data_end;
_start_address_bss = __bss_start;
_end_address_bss = __bss_end;
SECTIONS
{
    .vectors ORIGIN(FLASH) : { KEEP(*(.vectors .isr_vector .apm32_isr_vector)) } > FLASH :vectors
    .text  :
    {
        *(.text*)
        *(.rodata*)
        KEEP(*(.init))
        . = ALIGN(4);
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array))
        PROVIDE_HIDDEN(__preinit_array_end = .);
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN(__init_array_end = .);
        . = ALIGN(4);
        __srtos_start = .;
        KEEP(*(srtos_registry))
        __srtos_end = .;
        . = ALIGN(4);
    } > FLASH :code
    .data : ALIGN(4)
    {
        __data_start = .; /* Start of initialized data in RAM. */
        *(.data*)
        . = ALIGN(4);
        __data_end = .; /* Exclusive end of initialized data in RAM. */
    } > RAM AT > FLASH :ram
    __data_load = LOADADDR(.data); /* Flash source address for the startup data copy. */
    .bss (NOLOAD) : ALIGN(8)
    {
        __bss_start = .; /* Start of the startup zero-fill range. */
        *(.bss*) *(COMMON) *(.noinit*)
        . = ALIGN(8);
        __bss_end = .; /* Exclusive end of the startup zero-fill range. */
    } > RAM :NONE
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) }
}
ASSERT((__bss_end + 0x800) <= __srtos_msp_top, "Insufficient room for the interrupt stack")
