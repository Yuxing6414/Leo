#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "aht20.h"
#include "board.h"

static uint32_t now_ms, triggered_at, initialized_at;
static bool initialized, calibrated, triggered, stuck_busy, fail_init;
static bool fail_write, fail_frame_read;
static BoardI2cResult read_result;
static uint8_t frame[7];

uint32_t board_millis(void)
{
    return now_ms;
}

void board_delay_ms(uint32_t ms)
{
    now_ms += ms;
}

bool board_i2c_write(uint8_t addr, const uint8_t *data, size_t len)
{
    assert(addr == 0x38u && len == 3u && data[2] == 0u);
    if (fail_write) {
        return false;
    }
    if (data[0] == 0xbeu) {
        assert(data[1] == 0x08u && !calibrated);
        initialized = true;
        initialized_at = now_ms;
    } else {
        assert(data[0] == 0xacu && data[1] == 0x33u && calibrated);
        triggered = true;
        triggered_at = now_ms;
    }
    return true;
}

BoardI2cResult board_i2c_read(uint8_t addr, uint8_t *data, size_t len)
{
    assert(addr == 0x38u && (len == 1u || len == sizeof(frame)));
    if (read_result != BOARD_I2C_OK) {
        return read_result;
    }
    if (initialized && (uint32_t)(now_ms - initialized_at) >= 10u) {
        calibrated = !fail_init;
    }
    const uint32_t since_trigger = now_ms - triggered_at;
    const bool busy = stuck_busy || (triggered && since_trigger < 90u);
    if (len == 1u) {
        assert(!triggered || since_trigger >= 80u);
        data[0] = (calibrated ? 0x08u : 0u) | (busy ? 0x80u : 0u);
    } else {
        assert(triggered && !busy);
        if (fail_frame_read) {
            return BOARD_I2C_ERROR;
        }
        memcpy(data, frame, sizeof(frame));
    }
    return BOARD_I2C_OK;
}

int main(void)
{
    read_result = BOARD_I2C_NACK;
    assert(aht20_init() == AHT20_NOT_FOUND);
    read_result = BOARD_I2C_ERROR;
    assert(aht20_init() == AHT20_IO_ERROR);
    read_result = BOARD_I2C_OK;

    fail_init = true;
    assert(aht20_init() == AHT20_INVALID_DATA && initialized);
    fail_init = false;
    initialized = false;
    assert(aht20_init() == AHT20_OK && initialized && calibrated);
    initialized = false;
    const uint32_t start = now_ms;
    assert(aht20_init() == AHT20_OK && !initialized && now_ms == start);

    static const struct {
        uint8_t packet[7];
        int32_t temperature;
        uint32_t humidity;
    } vectors[] = {
        {{0x08, 0x80, 0x00, 0x06, 0x00, 0x00, 0xa6},  2500,  50000},
        {{0x08, 0xab, 0xcd, 0xe2, 0xab, 0xcd, 0x25}, -1661,  67111},
        {{0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb0}, -5000,      0},
        {{0x08, 0xff, 0xff, 0xff, 0xff, 0xff, 0x92}, 15000, 100000}
    };
    Aht20Reading reading;
    for (size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); ++i) {
        memcpy(frame, vectors[i].packet, sizeof(frame));
        assert(aht20_sample(&reading) == AHT20_OK);
        assert(reading.temperature_centi_c == vectors[i].temperature);
        assert(reading.humidity_milli_pct == vectors[i].humidity);
    }
    frame[6] ^= 1u;
    assert(aht20_sample(&reading) == AHT20_INVALID_DATA);
    assert(reading.temperature_centi_c == 15000 && reading.humidity_milli_pct == 100000u);
    const uint8_t uncalibrated[] = {0x00, 0x80, 0x00, 0x06, 0x00, 0x00, 0x7c};
    memcpy(frame, uncalibrated, sizeof(frame));
    assert(aht20_sample(&reading) == AHT20_INVALID_DATA);

    fail_frame_read = true;
    assert(aht20_sample(&reading) == AHT20_IO_ERROR);
    fail_frame_read = false;
    fail_write = true;
    assert(aht20_sample(&reading) == AHT20_IO_ERROR);
    fail_write = false;
    stuck_busy = true;
    now_ms = UINT32_MAX - 100u;
    assert(aht20_sample(&reading) == AHT20_TIMEOUT);
    stuck_busy = false;
    memcpy(frame, vectors[0].packet, sizeof(frame));
    assert(aht20_sample(&reading) == AHT20_OK);

    puts("AHT20 tests passed");
    return 0;
}
