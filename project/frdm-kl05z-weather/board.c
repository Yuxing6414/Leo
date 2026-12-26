#include "board.h"

#if defined(__ICCARM__)
extern void kl05_wait_for_interrupt(void);
#endif

#define REG8(addr)  (*(volatile uint8_t *)(uintptr_t)(addr))
#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define SIM_SOPT2   REG32(0x40048004u)
#define SIM_SCGC4   REG32(0x40048034u)
#define SIM_SCGC5   REG32(0x40048038u)
#define SIM_CLKDIV1 REG32(0x40048044u)
#define PORTA_PCR(n) REG32(0x40049000u + (n) * 4u)
#define PORTB_PCR(n) REG32(0x4004a000u + (n) * 4u)
#define MCG_C1      REG8(0x40064000u)
#define MCG_C2      REG8(0x40064001u)
#define MCG_C4      REG8(0x40064003u)
#define MCG_S       REG8(0x40064006u)
#define OSC_CR      REG8(0x40065000u)
#define SYST_CSR    REG32(0xe000e010u)
#define SYST_RVR    REG32(0xe000e014u)
#define SYST_CVR    REG32(0xe000e018u)

#define UART_BDH REG8(0x4006a000u)
#define UART_BDL REG8(0x4006a001u)
#define UART_C2  REG8(0x4006a003u)
#define UART_S1  REG8(0x4006a004u)
#define UART_D   REG8(0x4006a007u)
#define UART_C4  REG8(0x4006a00au)

#define I2C_F   REG8(0x40066001u)
#define I2C_C1  REG8(0x40066002u)
#define I2C_S   REG8(0x40066003u)
#define I2C_D   REG8(0x40066004u)

enum {
    FLL_HZ = 20971520u,
    I2C_TIMEOUT_MS = 5u,
    I2C_EN = 0x80u, I2C_MST = 0x20u, I2C_TX = 0x10u,
    I2C_TXAK = 0x08u, I2C_RSTA = 0x04u,
    I2C_BUSY = 0x20u, I2C_ARBL = 0x10u, I2C_IICIF = 0x02u, I2C_RXAK = 0x01u
};

static volatile uint32_t ticks;

void SysTick_Handler(void)
{
    ++ticks;
}

uint32_t board_millis(void)
{
    return ticks;
}

void board_delay_ms(uint32_t ms)
{
    uint32_t start = board_millis();
    while ((uint32_t)(board_millis() - start) < ms) {
#if defined(__ICCARM__)
        kl05_wait_for_interrupt();
#else
        __asm__ volatile ("wfi" ::: "memory");
#endif
    }
}

static void clock_init(void)
{
    SIM_CLKDIV1 &= ~((0xfu << 28) | (7u << 16));
    SYST_RVR = FLL_HZ / 1000u - 1u;
    SYST_CVR = 0u;
    SYST_CSR = 7u;

    SIM_SCGC5 |= 1u << 9;
    PORTA_PCR(3u) = 0u;
    PORTA_PCR(4u) = 0u;
    OSC_CR = 0x86u;
    MCG_C2 = 0x04u;
    const uint32_t start = board_millis();
    while ((MCG_S & 0x02u) == 0u) {
        if ((uint32_t)(board_millis() - start) >= 1500u) {
            MCG_C2 = 0u;
            OSC_CR = 0u;
            return;
        }
        board_delay_ms(1u);
    }

    // 32.768 kHz × 640 matches the nominal reset clock while locking the UART to the crystal.
    MCG_C4 &= 0x1fu;
    MCG_C1 = 0u;
    const uint32_t switch_start = board_millis();
    while ((MCG_S & 0x1cu) != 0u) {
        if ((uint32_t)(board_millis() - switch_start) >= 20u) {
            MCG_C1 = 0x04u;
            break;
        }
    }
    board_delay_ms(2u);
}

void board_init(void)
{
    clock_init();
    SIM_SOPT2 = (SIM_SOPT2 & ~(3u << 26)) | (1u << 26);
    SIM_SCGC4 |= (1u << 6) | (1u << 10);
    SIM_SCGC5 |= 1u << 10;

    PORTB_PCR(1u) = 2u << 8;
    PORTB_PCR(2u) = 2u << 8;
    UART_C2 = 0u;
    UART_C4 = 25u;
    UART_BDH = 0u;
    UART_BDL = 7u;
    UART_C2 = 1u << 3;

    PORTB_PCR(3u) = 2u << 8;
    PORTB_PCR(4u) = 2u << 8;
    I2C_C1 = 0u;
    // ICR=0x22 divides by 224; MULT=0 permits repeated START on affected silicon.
    I2C_F = 0x22u;
    I2C_S = I2C_ARBL | I2C_IICIF;
    I2C_C1 = I2C_EN;
}

void board_uart_putc(char ch)
{
    while ((UART_S1 & (1u << 7)) == 0u) {
    }
    UART_D = (uint8_t)ch;
}

static bool i2c_idle(void)
{
    uint32_t start = board_millis();
    while ((I2C_S & I2C_BUSY) != 0u) {
        if ((uint32_t)(board_millis() - start) >= I2C_TIMEOUT_MS) {
            return false;
        }
    }
    return true;
}

static void i2c_abort(void)
{
    I2C_C1 = I2C_EN;
    (void)i2c_idle();
    I2C_C1 = 0u;
    I2C_S = I2C_ARBL | I2C_IICIF;
    I2C_C1 = I2C_EN;
}

static bool i2c_byte_complete(uint8_t *flags)
{
    uint32_t start = board_millis();
    do {
        uint8_t s = I2C_S;
        if ((s & I2C_ARBL) != 0u) {
            return false;
        }
        if ((s & I2C_IICIF) != 0u) {
            I2C_S = I2C_IICIF;
            *flags = s;
            return true;
        }
    } while ((uint32_t)(board_millis() - start) < I2C_TIMEOUT_MS);
    return false;
}

static BoardI2cResult i2c_send(uint8_t value)
{
    uint8_t flags;
    I2C_D = value;
    if (!i2c_byte_complete(&flags)) {
        return BOARD_I2C_ERROR;
    }
    return (flags & I2C_RXAK) == 0u ? BOARD_I2C_OK : BOARD_I2C_NACK;
}

static bool i2c_start(void)
{
    if (!i2c_idle()) {
        return false;
    }
    I2C_S = I2C_ARBL | I2C_IICIF;
    I2C_C1 = I2C_EN | I2C_MST | I2C_TX;
    return true;
}

static bool i2c_stop(void)
{
    I2C_C1 = I2C_EN;
    if (!i2c_idle()) {
        i2c_abort();
        return false;
    }
    return true;
}

bool board_i2c_write(uint8_t addr, const uint8_t *data, size_t len)
{
    if (len == 0u) {
        return false;
    }
    if (!i2c_start() || i2c_send((uint8_t)(addr << 1)) != BOARD_I2C_OK) {
        i2c_abort();
        return false;
    }
    while (len != 0u) {
        if (i2c_send(*data++) != BOARD_I2C_OK) {
            i2c_abort();
            return false;
        }
        --len;
    }
    return i2c_stop();
}

bool board_i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return board_i2c_write(addr, data, sizeof(data));
}

static bool i2c_receive(uint8_t *data, size_t len)
{
    I2C_C1 = I2C_EN | I2C_MST | (len == 1u ? I2C_TXAK : 0u);
    (void)I2C_D;
    while (len != 0u) {
        uint8_t flags;
        if (!i2c_byte_complete(&flags)) {
            i2c_abort();
            return false;
        }
        // Reading D starts the next byte, so arm the NACK one read early.
        if (len == 2u) {
            I2C_C1 = I2C_EN | I2C_MST | I2C_TXAK;
        } else if (len == 1u) {
            I2C_C1 = I2C_EN | I2C_TXAK;
        }
        *data++ = I2C_D;
        --len;
    }
    return i2c_stop();
}

BoardI2cResult board_i2c_read(uint8_t addr, uint8_t *data, size_t len)
{
    if (len == 0u) {
        return BOARD_I2C_ERROR;
    }
    if (!i2c_start()) {
        i2c_abort();
        return BOARD_I2C_ERROR;
    }
    const BoardI2cResult result = i2c_send((uint8_t)((addr << 1) | 1u));
    if (result == BOARD_I2C_NACK) {
        return i2c_stop() ? BOARD_I2C_NACK : BOARD_I2C_ERROR;
    }
    if (result != BOARD_I2C_OK) {
        i2c_abort();
        return BOARD_I2C_ERROR;
    }
    return i2c_receive(data, len) ? BOARD_I2C_OK : BOARD_I2C_ERROR;
}

bool board_i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *data, size_t len)
{
    if (len == 0u) {
        return false;
    }
    if (!i2c_start() || i2c_send((uint8_t)(addr << 1)) != BOARD_I2C_OK ||
        i2c_send(reg) != BOARD_I2C_OK) {
        i2c_abort();
        return false;
    }
    I2C_C1 = I2C_EN | I2C_MST | I2C_TX | I2C_RSTA;
    if (i2c_send((uint8_t)((addr << 1) | 1u)) != BOARD_I2C_OK) {
        i2c_abort();
        return false;
    }
    return i2c_receive(data, len);
}
