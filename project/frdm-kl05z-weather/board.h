#ifndef WEATHER_BOARD_H
#define WEATHER_BOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void board_init(void);
uint32_t board_millis(void);
void board_delay_ms(uint32_t ms);
void board_uart_putc(char ch);

typedef enum {
    BOARD_I2C_OK,
    BOARD_I2C_NACK,
    BOARD_I2C_ERROR
} BoardI2cResult;

bool board_i2c_write(uint8_t addr, const uint8_t *data, size_t len);
BoardI2cResult board_i2c_read(uint8_t addr, uint8_t *data, size_t len);
bool board_i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t value);
bool board_i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *data, size_t len);

#endif
