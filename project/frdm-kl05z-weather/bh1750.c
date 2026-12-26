#include "bh1750.h"
#include "board.h"

enum { POWER_ON = 0x01u, CONTINUOUS_HIGH_RES = 0x10u, FIRST_CONVERSION_MS = 185u };

bool bh1750_init(Bh1750 *dev)
{
    static const uint8_t addresses[] = {0x23u, 0x5cu};
    const uint8_t power_on = POWER_ON;
    const uint8_t mode = CONTINUOUS_HIGH_RES;
    for (size_t i = 0; i < sizeof(addresses); ++i) {
        const uint8_t address = addresses[i];
        if (board_i2c_write(address, &power_on, 1u) && board_i2c_write(address, &mode, 1u)) {
            dev->address = address;
            board_delay_ms(FIRST_CONVERSION_MS);
            return true;
        }
    }
    return false;
}

bool bh1750_read(const Bh1750 *dev, Bh1750Reading *out)
{
    uint8_t data[2];
    if (board_i2c_read(dev->address, data, sizeof(data)) != BOARD_I2C_OK) {
        return false;
    }
    const uint32_t raw = ((uint32_t)data[0] << 8) | data[1];
    // At the default MTreg (69), high-resolution mode returns counts at 1.2 per lux.
    out->lux = (raw * 5u + 3u) / 6u;
    out->saturated = raw == UINT16_MAX;
    return true;
}
