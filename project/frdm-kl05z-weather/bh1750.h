#ifndef WEATHER_BH1750_H
#define WEATHER_BH1750_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t address;
} Bh1750;

typedef struct {
    uint32_t lux;
    bool saturated;
} Bh1750Reading;

bool bh1750_init(Bh1750 *dev);
bool bh1750_read(const Bh1750 *dev, Bh1750Reading *out);

#endif
