#include "aht20.h"
#include "board.h"

enum { ADDRESS = 0x38u, BUSY = 0x80u, CALIBRATED = 0x08u };

static Aht20Status wait_ready(uint8_t *status, uint32_t timeout_ms)
{
    const uint32_t start = board_millis();
    do {
        if (board_i2c_read(ADDRESS, status, 1u) != BOARD_I2C_OK) {
            return AHT20_IO_ERROR;
        }
        if ((*status & BUSY) == 0u) {
            return AHT20_OK;
        }
        board_delay_ms(5u);
    } while ((uint32_t)(board_millis() - start) < timeout_ms);
    return AHT20_TIMEOUT;
}

Aht20Status aht20_init(void)
{
    uint8_t status;
    const BoardI2cResult result = board_i2c_read(ADDRESS, &status, 1u);
    if (result == BOARD_I2C_NACK) {
        return AHT20_NOT_FOUND;
    }
    if (result != BOARD_I2C_OK) {
        return AHT20_IO_ERROR;
    }
    if ((status & BUSY) != 0u) {
        const Aht20Status ready = wait_ready(&status, 120u);
        if (ready != AHT20_OK) {
            return ready;
        }
    }
    if ((status & CALIBRATED) == 0u) {
        static const uint8_t init[] = {0xbeu, 0x08u, 0x00u};
        if (!board_i2c_write(ADDRESS, init, sizeof(init))) {
            return AHT20_IO_ERROR;
        }
        board_delay_ms(350u);
        const Aht20Status ready = wait_ready(&status, 120u);
        if (ready != AHT20_OK) {
            return ready;
        }
    }
    return (status & CALIBRATED) != 0u ? AHT20_OK : AHT20_INVALID_DATA;
}

static uint8_t crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xffu;
    while (len != 0u) {
        crc ^= *data++;
        --len;
        for (unsigned bit = 0; bit < 8u; ++bit) {
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80u) != 0u ? 0x31u : 0u));
        }
    }
    return crc;
}

Aht20Status aht20_sample(Aht20Reading *out)
{
    static const uint8_t trigger[] = {0xacu, 0x33u, 0x00u};
    if (!board_i2c_write(ADDRESS, trigger, sizeof(trigger))) {
        return AHT20_IO_ERROR;
    }
    board_delay_ms(80u);
    uint8_t status;
    const Aht20Status ready = wait_ready(&status, 120u);
    if (ready != AHT20_OK) {
        return ready;
    }

    uint8_t frame[7];
    if (board_i2c_read(ADDRESS, frame, sizeof(frame)) != BOARD_I2C_OK) {
        return AHT20_IO_ERROR;
    }
    if ((frame[0] & (BUSY | CALIBRATED)) != CALIBRATED || crc8(frame, 6u) != frame[6]) {
        return AHT20_INVALID_DATA;
    }

    const uint32_t raw_h = ((uint32_t)frame[1] << 12) | ((uint32_t)frame[2] << 4) | (frame[3] >> 4);
    const uint32_t raw_t = ((uint32_t)(frame[3] & 0x0fu) << 16) | ((uint32_t)frame[4] << 8) | frame[5];
    out->humidity_milli_pct = (uint32_t)(((uint64_t)raw_h * 100000u + (1u << 19)) >> 20);
    out->temperature_centi_c = (int32_t)(((uint64_t)raw_t * 20000u + (1u << 19)) >> 20) - 5000;
    return AHT20_OK;
}
