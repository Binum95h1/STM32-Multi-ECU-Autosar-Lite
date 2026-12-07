#ifndef PROJECT_UART_H
#define PROJECT_UART_H
#include "Std_Types.h"
#include "Uart_Types.h"
#include "Uart_Cfg.h"
void Uart_Init(const Uart_ConfigType *cfg);
void Uart_Init_115200(void);
Std_ReturnType Uart_SendByte(uint8 byte);
void Uart_SendBuffer(const char *buf, uint16 len);
void Uart_WriteString(const char *s);
void Uart_Printf(const char *fmt, ...);
Std_ReturnType Uart_QueueRecord(const char *buf, uint16 len);
void USART2_IRQHandler(void);
boolean Uart_InInterrupt(void);
typedef struct
{
    uint32 queuedBytes, transmittedBytes, droppedRecords, droppedBytes, highWater;
} Uart_Stats;
void Uart_GetStats(Uart_Stats *out);
#endif
