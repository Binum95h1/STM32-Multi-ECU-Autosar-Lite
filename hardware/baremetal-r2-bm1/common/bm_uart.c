/*
 * bm_uart.c - 115200 8N1 on PA2 (USART2_TX), 2 KiB TX ring, TXE interrupt.
 */
#include "bm_uart.h"
#include "bm_reg.h"
#include "bm_sys.h"
#include "bm_proto.h"
#include <stdarg.h>
#include <stdio.h>

#ifndef BM_ROLE_CHAR
#error "BM_ROLE_CHAR must be defined by the ECU Makefile"
#endif

#define TX_SIZE 2048U

static uint8_t tx_buf[TX_SIZE];
static volatile uint16_t tx_head;
static volatile uint16_t tx_tail;
static volatile uint32_t dropped;
static uint32_t record_seq;

static inline uint32_t irq_save(void)
{
    uint32_t primask;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask)::"memory");
    return primask;
}

static inline void irq_restore(uint32_t primask)
{
    __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
}

static inline int in_isr(void)
{
    uint32_t ipsr;
    __asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    return ipsr != 0U;
}

void uart_init(void)
{
    tx_head = 0U;
    tx_tail = 0U;
    dropped = 0U;
    record_seq = 0U;
    RCC->APB2ENR |= (1UL << 2) | (1UL << 0); /* GPIOA, AFIO */
    RCC->APB1ENR |= 1UL << 17;               /* USART2 */
    /* PA2 AF push-pull 50 MHz, PA3 floating input */
    GPIOA->CRL = (GPIOA->CRL & ~(0xFFUL << 8)) | (0x4BUL << 8);
    USART2->CR1 = 0U;
    USART2->CR2 = 0U;
    USART2->CR3 = 0U;
    USART2->BRR = 0x139U; /* 36 MHz / 115200 */
    NVIC_ICPR(1) = 1UL << (USART2_IRQ - 32U);
    NVIC_IPR8(USART2_IRQ) = 0xC0U; /* lowest used priority */
    NVIC_ISER(1) = 1UL << (USART2_IRQ - 32U);
    USART2->CR1 = (1UL << 13) | (1UL << 3); /* UE, TE */
}

static void queue(const char *data, uint16_t len)
{
    uint32_t key = irq_save();
    uint16_t used = (uint16_t)((tx_head - tx_tail) & (TX_SIZE - 1U));
    if (len > (uint16_t)(TX_SIZE - 1U - used))
    {
        dropped++;
        irq_restore(key);
        return;
    }
    for (uint16_t i = 0U; i < len; i++)
    {
        tx_buf[tx_head] = (uint8_t)data[i];
        tx_head = (uint16_t)((tx_head + 1U) & (TX_SIZE - 1U));
    }
    USART2->CR1 |= 1UL << 7; /* TXEIE */
    irq_restore(key);
}

static void record(const char *text, uint16_t len)
{
    char line[300];
    int n = snprintf(line, sizeof(line), "@R2|%c|%lu|%lu|%.*s", BM_ROLE_CHAR,
                     (unsigned long)millis(), (unsigned long)record_seq++, (int)len, text);
    if ((n <= 0) || (n > (int)sizeof(line) - 8))
    {
        return;
    }
    uint16_t crc = crc16_ccitt(line, (uint16_t)n);
    int end = snprintf(line + n, sizeof(line) - (size_t)n, "|%04X\r\n", (unsigned int)crc);
    if (end > 0)
    {
        queue(line, (uint16_t)(n + end));
    }
}

void log_print(const char *text)
{
    if ((text == 0) || in_isr())
    {
        return;
    }
    while (*text != '\0')
    {
        const char *start = text;
        uint16_t n = 0U;
        while ((*text != '\0') && (*text != '\r') && (*text != '\n'))
        {
            text++;
            n++;
        }
        if (n > 224U)
        {
            record("[LOG FORMAT_TRUNCATED]", 22U);
        }
        else if (n > 0U)
        {
            record(start, n);
        }
        while ((*text == '\r') || (*text == '\n'))
        {
            text++;
        }
    }
}

void log_printf(const char *fmt, ...)
{
    char buf[225];
    va_list args;
    if (in_isr())
    {
        return;
    }
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if ((n < 0) || (n >= (int)sizeof(buf)))
    {
        log_print("[LOG FORMAT_TRUNCATED]");
        return;
    }
    log_print(buf);
}

uint32_t uart_dropped_records(void)
{
    return dropped;
}

void USART2_IRQHandler(void)
{
    if ((USART2->SR & (1UL << 7)) == 0U)
    {
        return;
    }
    if (tx_tail != tx_head)
    {
        USART2->DR = tx_buf[tx_tail];
        tx_tail = (uint16_t)((tx_tail + 1U) & (TX_SIZE - 1U));
    }
    else
    {
        USART2->CR1 &= ~(1UL << 7);
    }
}
