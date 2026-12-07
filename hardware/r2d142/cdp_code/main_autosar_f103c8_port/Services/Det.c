#include "Det.h"
#include "Uart.h"
#include "OsIf.h"
#include "Project_Cfg.h"
#include "Project_Protocol.h"
#include <stdio.h>
#include <string.h>
static uint32 record_sequence, isr_rejected, truncated;
void Det_Init(void)
{
    record_sequence = 0U;
    isr_rejected = 0U;
    truncated = 0U;
}
void Det_Start(void)
{
}
uint32 Det_GetRejectedIsrCount(void)
{
    return isr_rejected;
}
uint32 Det_GetTruncatedCount(void)
{
    return truncated;
}
static void Record(const char *s, uint16 len)
{
    char line[300];
    const char role = (PROJECT_ROLE == 1) ? 'M' : (PROJECT_ROLE == 2) ? 'A' : 'B';
    int n =
        snprintf(line, sizeof(line), "@R2|%c|%lu|%lu|%.*s", role, (unsigned long)OsIf_GetTimeMs(),
                 (unsigned long)record_sequence++, (int)len, s);
    if (n <= 0 || n > (int)sizeof(line) - 8)
    {
        truncated++;
        return;
    }
    uint16 crc = Protocol_Crc16(line, (uint16)n);
    int end = snprintf(line + n, sizeof(line) - (size_t)n, "|%04X\r\n", (unsigned int)crc);
    if (end > 0)
        (void)Uart_QueueRecord(line, (uint16)(n + end));
}
void Det_Print(const char *s)
{
    if (s == NULL_PTR)
        return;
    if (Uart_InInterrupt())
    {
        isr_rejected++;
        return;
    }
    while (*s)
    {
        const char *start = s;
        uint16 n = 0U;
        while (*s && *s != '\r' && *s != '\n')
        {
            s++;
            n++;
        }
        if (n > 224U)
        {
            truncated++;
            Record("[LOG FORMAT_TRUNCATED]", 22U);
        }
        else if (n)
            Record(start, n);
        while (*s == '\r' || *s == '\n')
            s++;
    }
}
void Det_VPrintf(const char *format, va_list args)
{
    char b[225];
    int n;
    if (format == NULL_PTR)
        return;
    if (Uart_InInterrupt())
    {
        isr_rejected++;
        return;
    }
    n = vsnprintf(b, sizeof(b), format, args);
    if (n < 0 || n >= (int)sizeof(b))
    {
        truncated++;
        Det_Print("[LOG FORMAT_TRUNCATED]");
        return;
    }
    Det_Print(b);
}
void Det_Printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    Det_VPrintf(format, args);
    va_end(args);
}
Std_ReturnType Det_ReportError(uint16 m, uint8 i, uint8 a, uint8 e)
{
    Det_Printf("[DET] MOD=%u INST=%u API=%u ERR=%u", m, i, a, e);
    return E_OK;
}
Std_ReturnType Det_ReportRuntimeError(uint16 m, uint8 i, uint8 a, uint8 e)
{
    return Det_ReportError(m, i, a, e);
}
