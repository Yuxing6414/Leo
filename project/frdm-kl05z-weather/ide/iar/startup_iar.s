        MODULE  ?kl05_startup

        EXTERN  __iar_program_start
        EXTERN  SysTick_Handler
        PUBLIC  __vector_table
        PUBLIC  Reset_Handler
        PUBLIC  kl05_wait_for_interrupt

        SECTION CSTACK:DATA:NOROOT(3)
        SECTION .intvec:CODE:NOROOT(2)
        DATA
__vector_table:
        DCD     sfe(CSTACK)
        DCD     Reset_Handler
        DCD     Default_Handler
        DCD     Default_Handler
        DCD     0, 0, 0, 0, 0, 0, 0
        DCD     Default_Handler
        DCD     0, 0
        DCD     Default_Handler
        DCD     SysTick_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler
        DCD     Default_Handler, Default_Handler, Default_Handler, Default_Handler

        SECTION .flash_config:CONST:NOROOT(2)
        DATA
        DCB     0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
        DCB     0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff

        SECTION .text:CODE:REORDER:NOROOT(2)
        THUMB
Reset_Handler:
        LDR     R0, =0x40048100
        MOVS    R1, #0
        STR     R1, [R0]
        LDR     R0, =__iar_program_start
        BX      R0

Default_Handler:
        B       Default_Handler

kl05_wait_for_interrupt:
        WFI
        BX      LR

        END
