#include <stdint.h>

extern const uint32_t Image$$ARM_LIB_STACK$$ZI$$Limit;
extern void SysTick_Handler(void);
extern void __main(void) __attribute__((noreturn));

void Reset_Handler(void)
{
    *(volatile uint32_t *)0x40048100u = 0u;
    __main();
}

static void Default_Handler(void)
{
    for (;;) {
        __asm__ volatile ("wfi");
    }
}

typedef union {
    const void *sp;
    void (*handler)(void);
} Vector;

__attribute__((used, section(".vectors")))
const Vector kl05_vectors[48] = {
    [0].sp = &Image$$ARM_LIB_STACK$$ZI$$Limit,
    [1].handler = Reset_Handler,
    [2].handler = Default_Handler,
    [3].handler = Default_Handler,
    [11].handler = Default_Handler,
    [14].handler = Default_Handler,
    [15].handler = SysTick_Handler,
    [16 ... 47].handler = Default_Handler
};

__attribute__((used, section(".flash_config")))
const uint8_t kl05_flash_config[16] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff
};

_Static_assert(sizeof(kl05_vectors) == 192, "Invalid Cortex-M0+ vector table size");
