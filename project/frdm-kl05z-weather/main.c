#include "aht20.h"
#include "bh1750.h"
#include "bmp280.h"
#include "board.h"

#ifndef SAMPLE_PERIOD_MS
#define SAMPLE_PERIOD_MS 2000u
#endif

_Static_assert(SAMPLE_PERIOD_MS > 0u && SAMPLE_PERIOD_MS < UINT32_MAX / 2u,
               "SAMPLE_PERIOD_MS must be positive and less than half the tick range");

static void uart_str(const char *s)
{
    while (*s != '\0') {
        board_uart_putc(*s++);
    }
}

static void uart_u32(uint32_t n)
{
    char digits[10];
    unsigned count = 0;
    do {
        digits[count++] = (char)('0' + n % 10u);
        n /= 10u;
    } while (n != 0u);
    do {
        board_uart_putc(digits[--count]);
    } while (count != 0u);
}

static void uart_i32(int32_t n)
{
    if (n < 0) {
        board_uart_putc('-');
        uart_u32(0u - (uint32_t)n);
    } else {
        uart_u32((uint32_t)n);
    }
}

static void report_error(const char *reason)
{
    uart_str("{\"status\":\"error\",\"reason\":\"");
    uart_str(reason);
    uart_str("\"}\r\n");
}

static const char *bmp280_error(Bmp280Status status)
{
    switch (status) {
    case BMP280_NOT_FOUND:    return "bmp280_not_found";
    case BMP280_IO_ERROR:     return "bmp280_i2c_error";
    case BMP280_TIMEOUT:      return "bmp280_timeout";
    case BMP280_INVALID_DATA: return "bmp280_invalid_data";
    default:                  return "unknown";
    }
}

static const char *aht20_error(Aht20Status status)
{
    switch (status) {
    case AHT20_NOT_FOUND:    return "aht20_not_found";
    case AHT20_IO_ERROR:     return "aht20_i2c_error";
    case AHT20_TIMEOUT:      return "aht20_timeout";
    case AHT20_INVALID_DATA: return "aht20_invalid_data";
    default:                 return "unknown";
    }
}

static void report_reading(const Aht20Reading *air, uint32_t pressure_pa, const Bh1750Reading *light)
{
    uart_str("{\"status\":\"ok\",\"temperature_centi_c\":");
    uart_i32(air->temperature_centi_c);
    uart_str(",\"humidity_milli_pct\":");
    uart_u32(air->humidity_milli_pct);
    uart_str(",\"pressure_pa\":");
    uart_u32(pressure_pa);
    uart_str(",\"illuminance_lux\":");
    uart_u32(light->lux);
    if (light->saturated) {
        uart_str(",\"illuminance_saturated\":true");
    }
    uart_str("}\r\n");
}

typedef struct {
    Bmp280 pressure;
    Bh1750 light;
    bool pressure_ready;
    bool air_ready;
    bool light_ready;
} WeatherSensors;

static void sample_weather(WeatherSensors *sensors)
{
    if (!sensors->pressure_ready) {
        const Bmp280Status status = bmp280_init(&sensors->pressure);
        if (status != BMP280_OK) {
            report_error(bmp280_error(status));
            return;
        }
        sensors->pressure_ready = true;
    }
    if (!sensors->air_ready) {
        const Aht20Status status = aht20_init();
        if (status != AHT20_OK) {
            report_error(aht20_error(status));
            return;
        }
        sensors->air_ready = true;
    }
    if (!sensors->light_ready) {
        sensors->light_ready = bh1750_init(&sensors->light);
        if (!sensors->light_ready) {
            report_error("bh1750_init_failed");
            return;
        }
    }

    uint32_t pressure_pa;
    const Bmp280Status bmp = bmp280_sample(&sensors->pressure, &pressure_pa);
    if (bmp != BMP280_OK) {
        sensors->pressure_ready = false;
        report_error(bmp280_error(bmp));
        return;
    }
    Aht20Reading air;
    const Aht20Status aht = aht20_sample(&air);
    if (aht != AHT20_OK) {
        sensors->air_ready = false;
        report_error(aht20_error(aht));
        return;
    }
    Bh1750Reading light;
    if (!bh1750_read(&sensors->light, &light)) {
        sensors->light_ready = false;
        report_error("bh1750_i2c_error");
        return;
    }
    report_reading(&air, pressure_pa, &light);
}

int main(void)
{
    static WeatherSensors sensors;
    board_init();
    board_delay_ms(100u);

    for (;;) {
        const uint32_t start = board_millis();
        sample_weather(&sensors);
        const uint32_t elapsed = board_millis() - start;
        if (elapsed < SAMPLE_PERIOD_MS) {
            board_delay_ms(SAMPLE_PERIOD_MS - elapsed);
        }
    }
}
