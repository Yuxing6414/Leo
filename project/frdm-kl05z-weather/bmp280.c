#include "bmp280.h"
#include "board.h"

enum {
    REG_CALIB_TP = 0x88, REG_ID = 0xd0, REG_RESET = 0xe0,
    REG_STATUS = 0xf3, REG_CTRL_MEAS = 0xf4, REG_CONFIG = 0xf5, REG_DATA = 0xf7,
    BMP280_ID = 0x58, RESET_COMMAND = 0xb6, NVM_UPDATING = 1u, MEASURING = 8u,
    FORCED_TP_X1 = (1u << 5) | (1u << 2) | 1u
};

static uint16_t u16le(const uint8_t *b)
{
    return (uint16_t)((unsigned)b[0] | ((unsigned)b[1] << 8));
}

static int16_t s16le(const uint8_t *b)
{
    return (int16_t)((int32_t)(u16le(b) ^ 0x8000u) - 0x8000);
}

static uint32_t u20be(const uint8_t *b)
{
    return ((uint32_t)b[0] << 12) | ((uint32_t)b[1] << 4) | (b[2] >> 4);
}

static Bmp280Status wait_clear(uint8_t addr, uint8_t mask)
{
    uint32_t start = board_millis();
    do {
        uint8_t status;
        if (!board_i2c_read_regs(addr, REG_STATUS, &status, 1u)) {
            return BMP280_IO_ERROR;
        }
        if ((status & mask) == 0u) {
            return BMP280_OK;
        }
        board_delay_ms(1u);
    } while ((uint32_t)(board_millis() - start) < 25u);
    return BMP280_TIMEOUT;
}

Bmp280Status bmp280_init(Bmp280 *dev)
{
    uint8_t addr;
    for (addr = 0x76u; addr <= 0x77u; ++addr) {
        uint8_t id;
        if (board_i2c_read_regs(addr, REG_ID, &id, 1u) && id == BMP280_ID) {
            break;
        }
    }
    if (addr > 0x77u) {
        return BMP280_NOT_FOUND;
    }
    if (!board_i2c_write_reg(addr, REG_RESET, RESET_COMMAND)) {
        return BMP280_IO_ERROR;
    }
    board_delay_ms(3u);
    const Bmp280Status status = wait_clear(addr, NVM_UPDATING);
    if (status != BMP280_OK) {
        return status;
    }

    uint8_t tp[24];
    if (!board_i2c_read_regs(addr, REG_CALIB_TP, tp, sizeof(tp))) {
        return BMP280_IO_ERROR;
    }
    dev->t1 = u16le(tp);
    dev->t2 = s16le(tp + 2);
    dev->t3 = s16le(tp + 4);
    dev->p1 = u16le(tp + 6);
    dev->p2 = s16le(tp + 8);
    dev->p3 = s16le(tp + 10);
    dev->p4 = s16le(tp + 12);
    dev->p5 = s16le(tp + 14);
    dev->p6 = s16le(tp + 16);
    dev->p7 = s16le(tp + 18);
    dev->p8 = s16le(tp + 20);
    dev->p9 = s16le(tp + 22);
    if (dev->t1 == 0u || dev->t1 == UINT16_MAX || dev->p1 == 0u || dev->p1 == UINT16_MAX) {
        return BMP280_INVALID_DATA;
    }
    if (!board_i2c_write_reg(addr, REG_CONFIG, 0u)) {
        return BMP280_IO_ERROR;
    }
    dev->address = addr;
    return BMP280_OK;
}

static int32_t temperature_fine(const Bmp280 *dev, uint32_t raw)
{
    int64_t d1 = (raw >> 3) - (int64_t)dev->t1 * 2;
    int64_t d2 = (raw >> 4) - (int64_t)dev->t1;
    return (int32_t)(((d1 * dev->t2) >> 11) + ((((d2 * d2) >> 12) * dev->t3) >> 14));
}

static bool pressure_pa(const Bmp280 *dev, int32_t fine, uint32_t raw, uint32_t *out)
{
    int64_t v = (int64_t)fine - 128000;
    int64_t offset = v * v * dev->p6 + v * dev->p5 * 131072 + (int64_t)dev->p4 * 34359738368LL;
    int64_t gain = 140737488355328LL + ((v * v * dev->p3) >> 8) + v * dev->p2 * 4096;
    if (gain <= 0) {
        return false;
    }
    gain = (int64_t)(((uint64_t)gain * dev->p1) >> 33);
    int64_t numerator = (1048576LL - raw) * 2147483648LL - offset;
    if (gain <= 0 || numerator <= 0 || numerator > INT64_MAX / 3125) {
        return false;
    }
    int64_t p = (numerator * 3125) / gain;
    if (p > (INT64_C(1) << 34)) {
        return false;
    }
    int64_t x = p >> 13;
    p = ((p + ((dev->p9 * x * x) >> 25) + ((dev->p8 * p) >> 19)) >> 8) + dev->p7 * 16;
    if (p <= 0) {
        return false;
    }
    *out = (uint32_t)((p + 128) >> 8);
    return true;
}

Bmp280Status bmp280_sample(const Bmp280 *dev, uint32_t *out_pa)
{
    if (!board_i2c_write_reg(dev->address, REG_CTRL_MEAS, FORCED_TP_X1)) {
        return BMP280_IO_ERROR;
    }
    // Polling immediately can precede the hardware setting MEASURING.
    board_delay_ms(12u);
    const Bmp280Status status = wait_clear(dev->address, MEASURING);
    if (status != BMP280_OK) {
        return status;
    }
    uint8_t data[6];
    if (!board_i2c_read_regs(dev->address, REG_DATA, data, sizeof(data))) {
        return BMP280_IO_ERROR;
    }
    const uint32_t raw_p = u20be(data);
    const uint32_t raw_t = u20be(data + 3);
    if (raw_p == 0x80000u || raw_t == 0x80000u) {
        return BMP280_INVALID_DATA;
    }
    const int32_t fine = temperature_fine(dev, raw_t);
    const int32_t centi_c = (fine * 5 + 128) >> 8;
    if (centi_c < -4000 || centi_c > 8500 || !pressure_pa(dev, fine, raw_p, out_pa)) {
        return BMP280_INVALID_DATA;
    }
    return BMP280_OK;
}
