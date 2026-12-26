#ifndef WEATHER_AHT20_H
#define WEATHER_AHT20_H

#include <stdint.h>

typedef enum {
    AHT20_OK,
    AHT20_NOT_FOUND,
    AHT20_IO_ERROR,
    AHT20_TIMEOUT,
    AHT20_INVALID_DATA
} Aht20Status;

typedef struct {
    int32_t temperature_centi_c;
    uint32_t humidity_milli_pct;
} Aht20Reading;

Aht20Status aht20_init(void);
Aht20Status aht20_sample(Aht20Reading *out);

#endif
