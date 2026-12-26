.syntax unified
.cpu cortex-m0plus
.thumb

.section .vectors,"a",%progbits
.balign 4
.word __stack_top
.word Reset_Handler
.word Default_Handler
.word Default_Handler
.rept 7
.word 0
.endr
.word Default_Handler
.word 0
.word 0
.word Default_Handler
.word SysTick_Handler
.rept 32
.word Default_Handler
.endr

.section .flash_config,"a",%progbits
.byte 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
.byte 0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff

.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.type Reset_Handler,%function
.thumb_func
Reset_Handler:
    ldr r0, =0x40048100
    movs r1, #0
    str r1, [r0]

    ldr r0, =__data_load
    ldr r1, =__data_start
    ldr r2, =__data_end
1:
    cmp r1, r2
    bhs 2f
    ldmia r0!, {r3}
    stmia r1!, {r3}
    b 1b
2:
    ldr r1, =__bss_start
    ldr r2, =__bss_end
    movs r3, #0
3:
    cmp r1, r2
    bhs 4f
    stmia r1!, {r3}
    b 3b
4:
    bl main
    b Default_Handler
.size Reset_Handler, .-Reset_Handler
.ltorg

.section .text.Default_Handler,"ax",%progbits
.type Default_Handler,%function
.thumb_func
Default_Handler:
    b Default_Handler
.size Default_Handler, .-Default_Handler

.section .note.GNU-stack,"",%progbits
