/*
 * main_io.h - MAIN ECU local I/O: throttle ADC (PA4), brake/direction
 * switches (PB0/PB1, active low), I2C1 (PB6/PB7) and LCD1602 via PCF8574.
 */
#ifndef MAIN_IO_H
#define MAIN_IO_H

#include <stdint.h>

void io_init_gpio(void);
void adc_init(void);
uint16_t adc_read(void);
int adc_healthy(void);
uint8_t brake_pressed(void);
uint8_t direction_reverse(void);

void lcd_init(void);
void lcd_service(void); /* advances the non-blocking init sequence */
int lcd_ready(void);
void lcd_set_cursor(uint8_t row, uint8_t col);
void lcd_putc(char c);

#endif
