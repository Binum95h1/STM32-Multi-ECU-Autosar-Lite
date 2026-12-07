/*
 * bm_uart.h - USART2 TX ring buffer (IRQ driven) and framed log records.
 * Record format is the same as the AUTOSAR-lite build so the existing
 * log tools can parse both:  @R2|<role>|<ms>|<seq>|<text>|<CRC16>\r\n
 */
#ifndef BM_UART_H
#define BM_UART_H

#include <stdint.h>

void uart_init(void);
void log_print(const char *text);
void log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t uart_dropped_records(void);

#endif
