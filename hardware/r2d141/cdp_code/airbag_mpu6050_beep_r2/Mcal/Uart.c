#include "Uart.h"
#include "Project_Cfg.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define TX_SIZE 2048U
static uint8 tx[TX_SIZE];
static volatile uint16 head, tail;
static volatile uint32 transmitted, dropped_records, dropped_bytes, high_water;
#ifdef UART_HOST_TEST
extern void UartHost_WriteByte(uint8 byte);
static uint32 SaveIrq(void)
{
    return 0U;
}
static void RestoreIrq(uint32 value)
{
    (void)value;
}
static void Kick(void)
{
}
boolean Uart_InInterrupt(void)
{
    return FALSE;
}
#else
#define UR(a) (*(volatile uint32 *)(a))
static uint32 SaveIrq(void)
{
    uint32 v;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(v)::"memory");
    return v;
}
static void RestoreIrq(uint32 value)
{
    __asm volatile("msr primask, %0" ::"r"(value) : "memory");
}
static void Kick(void)
{
    UR(0x4000440CUL) |= 1UL << 7U;
}
boolean Uart_InInterrupt(void)
{
    uint32 v;
    __asm volatile("mrs %0, ipsr" : "=r"(v));
    return v ? TRUE : FALSE;
}
#endif
void Uart_Init(const Uart_ConfigType *cfg)
{
    (void)cfg;
    head = 0U;
    tail = 0U;
    transmitted = 0U;
    dropped_records = 0U;
    dropped_bytes = 0U;
    high_water = 0U;
#ifndef UART_HOST_TEST
    UR(0x40021018UL) |= (1UL << 2U) | (1UL << 0U);
    UR(0x4002101CUL) |= 1UL << 17U;
    UR(0x40010800UL) = (UR(0x40010800UL) & ~(0xFFUL << 8U)) | (0x4BUL << 8U);
    UR(0x4000440CUL) = 0U;
    UR(0x40004410UL) = 0U;
    UR(0x40004414UL) = 0U;
    UR(0x40004408UL) = 0x139U;
    UR(0xE000E284UL) = 1UL << 6U;
    (*(volatile uint8 *)(0xE000E400UL + 38U)) = 0xC0U;
    UR(0xE000E104UL) = 1UL << 6U;
    UR(0x4000440CUL) = (1UL << 13U) | (1UL << 3U);
#endif
}
Std_ReturnType Uart_QueueRecord(const char *buf, uint16 len)
{
    uint32 key;
    uint16 used;
    if (buf == NULL_PTR || len == 0U)
        return E_NOT_OK;
    key = SaveIrq();
    used = (uint16)((head - tail) & (TX_SIZE - 1U));
    if (len > TX_SIZE - 1U - used)
    {
        dropped_records++;
        dropped_bytes += len;
        RestoreIrq(key);
        return E_NOT_OK;
    }
    for (uint16 i = 0U; i < len; i++)
    {
        tx[head] = (uint8)buf[i];
        head = (uint16)((head + 1U) & (TX_SIZE - 1U));
    }
    used = (uint16)(used + len);
    if (used > high_water)
        high_water = used;
    Kick();
    RestoreIrq(key);
    return E_OK;
}
Std_ReturnType Uart_SendByte(uint8 byte)
{
    return Uart_QueueRecord((const char *)&byte, 1U);
}
void Uart_SendBuffer(const char *buf, uint16 len)
{
    (void)Uart_QueueRecord(buf, len);
}
void Uart_WriteString(const char *s)
{
    if (s != NULL_PTR)
        (void)Uart_QueueRecord(s, (uint16)strlen(s));
}
void Uart_Printf(const char *fmt, ...)
{
    char b[224];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    if (n > 0 && n < (int)sizeof(b))
        Uart_SendBuffer(b, (uint16)n);
}
void Uart_GetStats(Uart_Stats *out)
{
    if (out != NULL_PTR)
    {
        uint32 key = SaveIrq();
        out->queuedBytes = (uint16)((head - tail) & (TX_SIZE - 1U));
        out->transmittedBytes = transmitted;
        out->droppedRecords = dropped_records;
        out->droppedBytes = dropped_bytes;
        out->highWater = high_water;
        RestoreIrq(key);
    }
}
void USART2_IRQHandler(void)
{
#ifndef UART_HOST_TEST
    if ((UR(0x40004400UL) & (1UL << 7U)) == 0U)
        return;
#endif
    if (tail != head)
    {
        uint8 value = tx[tail];
        tail = (uint16)((tail + 1U) & (TX_SIZE - 1U));
        transmitted++;
#ifdef UART_HOST_TEST
        UartHost_WriteByte(value);
#else
        UR(0x40004404UL) = value;
#endif
    }
    else
    {
#ifndef UART_HOST_TEST
        UR(0x4000440CUL) &= ~(1UL << 7U);
#endif
    }
}
void Uart_Init_115200(void)
{
    Uart_Init(&Uart_Config);
}
