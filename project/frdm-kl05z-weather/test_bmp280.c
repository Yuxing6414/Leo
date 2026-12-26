#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "bmp280.h"
#include "board.h"

static uint8_t sensor_address = 0x77u;
static uint8_t chip_id = 0x58u;
static uint8_t registers[256];
static uint32_t now_ms, reset_at, forced_at;
static bool reset_seen, configured, forced_seen;
static bool fail_measurement_read, stuck_measuring, stuck_nvm;

uint32_t board_millis(void)
{
    return now_ms;
}

void board_delay_ms(uint32_t ms)
{
    now_ms += ms;
}

bool board_i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t value)
{
    if (addr != sensor_address) {
        return false;
    }
    switch (reg) {
    case 0xe0:
        assert(chip_id == 0x58u && value == 0xb6u);
        reset_at = now_ms;
        reset_seen = true;
        configured = forced_seen = false;
        break;
    case 0xf5:
        assert(reset_seen && (uint32_t)(now_ms - reset_at) >= 5u && value == 0u);
        configured = true;
        break;
    case 0xf4:
        assert(configured && value == 0x25u);
        forced_at = now_ms;
        forced_seen = true;
        break;
    default:
        assert(false);
    }
    return true;
}

bool board_i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *data, size_t len)
{
    assert(addr == 0x76u || addr == 0x77u);
    if (addr != sensor_address) {
        return false;
    }
    if (reg == 0xd0u) {
        assert(len == 1u);
        data[0] = chip_id;
        return true;
    }
    assert(reset_seen);
    if (reg == 0xf3u) {
        assert(len == 1u);
        if (forced_seen) {
            data[0] = (stuck_measuring || (uint32_t)(now_ms - forced_at) < 14u) ? 8u : 0u;
        } else {
            data[0] = (stuck_nvm || (uint32_t)(now_ms - reset_at) < 5u) ? 1u : 0u;
        }
        return true;
    }
    if (reg == 0xf7u) {
        assert(forced_seen && len == 6u && (uint32_t)(now_ms - forced_at) >= 14u);
        if (fail_measurement_read) {
            return false;
        }
    } else {
        assert(reg == 0x88u && len == 24u && (uint32_t)(now_ms - reset_at) >= 5u);
    }
    memcpy(data, registers + reg, len);
    return true;
}

static void put_le16(uint8_t reg, int value)
{
    const uint16_t bits = (uint16_t)value;
    registers[reg] = (uint8_t)bits;
    registers[reg + 1u] = (uint8_t)(bits >> 8);
}

static void put_be20(uint8_t reg, uint32_t value)
{
    registers[reg] = (uint8_t)(value >> 12);
    registers[reg + 1u] = (uint8_t)(value >> 4);
    registers[reg + 2u] = (uint8_t)(value << 4);
}

int main(void)
{
    // Bosch BMP280 compensation example.
    const int coefficients[] = {27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000};
    for (size_t i = 0; i < sizeof(coefficients) / sizeof(coefficients[0]); ++i) {
        put_le16((uint8_t)(0x88u + i * 2u), coefficients[i]);
    }
    now_ms = UINT32_MAX - 2u;
    Bmp280 dev;
    uint32_t pa;
    assert(bmp280_init(&dev) == BMP280_OK && dev.address == 0x77u);
    put_be20(0xf7u, 415148u);
    put_be20(0xfau, 519888u);
    assert(bmp280_sample(&dev, &pa) == BMP280_OK && pa == 100653u);
    put_be20(0xfau, 400000u);
    assert(bmp280_sample(&dev, &pa) == BMP280_OK && pa == 94916u);

    put_be20(0xfau, 0x80000u);
    assert(bmp280_sample(&dev, &pa) == BMP280_INVALID_DATA && pa == 94916u);
    put_be20(0xfau, 519888u);
    put_be20(0xf7u, 0x80000u);
    assert(bmp280_sample(&dev, &pa) == BMP280_INVALID_DATA);
    fail_measurement_read = true;
    assert(bmp280_sample(&dev, &pa) == BMP280_IO_ERROR);
    fail_measurement_read = false;
    stuck_measuring = true;
    now_ms = UINT32_MAX - 14u;
    assert(bmp280_sample(&dev, &pa) == BMP280_TIMEOUT);
    stuck_measuring = false;

    sensor_address = 0x76u;
    assert(bmp280_init(&dev) == BMP280_OK && dev.address == 0x76u);
    stuck_nvm = true;
    assert(bmp280_init(&dev) == BMP280_TIMEOUT);
    stuck_nvm = false;
    put_le16(0x8eu, 0);
    assert(bmp280_init(&dev) == BMP280_INVALID_DATA);
    chip_id = 0x60u;
    assert(bmp280_init(&dev) == BMP280_NOT_FOUND);
    sensor_address = 0xffu;
    assert(bmp280_init(&dev) == BMP280_NOT_FOUND);
    puts("BMP280 tests passed");
    return 0;
}
