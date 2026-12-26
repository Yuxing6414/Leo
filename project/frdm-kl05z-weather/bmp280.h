#ifndef WEATHER_BMP280_H
#define WEATHER_BMP280_H

#include <stdint.h>

typedef enum {
    BMP280_OK,
    BMP280_NOT_FOUND,
    BMP280_IO_ERROR,
    BMP280_TIMEOUT,
    BMP280_INVALID_DATA
} Bmp280Status;

typedef struct {
    uint16_t t1, p1;
    int16_t t2, t3;
    int16_t p2, p3, p4, p5, p6, p7, p8, p9;
    uint8_t address;
} Bmp280;

Bmp280Status bmp280_init(Bmp280 *dev);
Bmp280Status bmp280_sample(const Bmp280 *dev, uint32_t *out_pa);

#endif
