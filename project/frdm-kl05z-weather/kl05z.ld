ENTRY(Reset_Handler)

MEMORY {
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 32K
    RAM   (rwx) : ORIGIN = 0x1ffffc00, LENGTH = 4K
}

__stack_top = ORIGIN(RAM) + LENGTH(RAM);
__stack_limit = __stack_top - 0x400;

SECTIONS {
    .vectors ORIGIN(FLASH) : {
        KEEP(*(.vectors))
    } > FLASH

    .flash_config 0x400 : {
        KEEP(*(.flash_config))
    } > FLASH

    .text 0x410 : {
        *(.text.Reset_Handler)
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.extab : { *(.ARM.extab*) } > FLASH
    .ARM.exidx : {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > FLASH

    .data : ALIGN(4) {
        __data_start = .;
        *(.data*)
        . = ALIGN(4);
        __data_end = .;
    } > RAM AT> FLASH
    __data_load = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(4) {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    /DISCARD/ : { *(.note.GNU-stack) }
}

ASSERT(SIZEOF(.vectors) == 192, "Vector table must contain 16 core + 32 device entries")
ASSERT(SIZEOF(.flash_config) == 16, "KL05 flash configuration field must be 16 bytes")
ASSERT(__bss_end <= __stack_limit, "Static RAM would overlap the 1 KiB stack reservation")
