#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

#include "bh1750.h"
#include "board.h"

static uint8_t present_address;
static uint16_t raw;
static uint32_t now_ms, started_at;
static unsigned probes;
static bool powered, measuring, fail_mode, fail_read;

void board_delay_ms(uint32_t ms)
{
    now_ms += ms;
}

bool board_i2c_write(uint8_t addr, const uint8_t *data, size_t len)
{
    assert(len == 1u && (addr == 0x23u || addr == 0x5cu));
    if (data[0] == 0x01u) {
        ++probes;
        powered = addr == present_address;
        return powered;
    }
    assert(data[0] == 0x10u && powered && addr == present_address);
    if (fail_mode) {
        return false;
    }
    measuring = true;
    started_at = now_ms;
    return true;
}

BoardI2cResult board_i2c_read(uint8_t addr, uint8_t *data, size_t len)
{
    assert(addr == present_address && len == 2u && measuring);
    assert((uint32_t)(now_ms - started_at) >= 180u);
    if (fail_read) {
        return BOARD_I2C_NACK;
    }
    data[0] = (uint8_t)(raw >> 8);
    data[1] = (uint8_t)raw;
    return BOARD_I2C_OK;
}

int main(void)
{
    Bh1750 dev;
    Bh1750Reading reading;
    assert(!bh1750_init(&dev) && probes == 2u && now_ms == 0u);

    present_address = 0x23u;
    fail_mode = true;
    assert(!bh1750_init(&dev) && now_ms == 0u);
    fail_mode = false;
    assert(bh1750_init(&dev) && dev.address == 0x23u);

    raw = 0x0171u;
    assert(bh1750_read(&dev, &reading) && reading.lux == 308u && !reading.saturated);
    raw = 0u;
    assert(bh1750_read(&dev, &reading) && reading.lux == 0u && !reading.saturated);
    raw = UINT16_MAX;
    assert(bh1750_read(&dev, &reading) && reading.lux == 54613u && reading.saturated);
    fail_read = true;
    assert(!bh1750_read(&dev, &reading));
    assert(reading.lux == 54613u && reading.saturated);

    present_address = 0x5cu;
    now_ms = UINT32_MAX - 50u;
    probes = 0u;
    fail_read = false;
    assert(bh1750_init(&dev) && dev.address == 0x5cu && probes == 2u);
    raw = 360u;
    assert(bh1750_read(&dev, &reading) && reading.lux == 300u && !reading.saturated);
    puts("BH1750 tests passed");
    return 0;
}
