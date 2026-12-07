#include "EcuM.h"
#include "OsIf.h"
#include "Det.h"
#include "SystemHealth.h"
#include "Project_Cfg.h"
#include "AbsNodeS.h"
#if ABS_PIN_PROBE
#include "PinProbe.h"
#endif
#define Node_Init AbsNodeS_Init
#define Node_Run AbsNodeS_MainFunction
#define LOOP_PERIOD ABS_MAIN_PERIOD_MS 
#if ABS_STANDALONE_TEST
#include "Project_Protocol.h"

typedef struct {
    uint32_t until_ms;
    uint16_t adc;
    uint8_t brake, direction, send, bad_crc;
} BenchStep;

static void Bench_Service(void)
{
    #if ABS_STANDALONE_MOTOR_TEST
    static const BenchStep steps[] = {
        {5000U,    0U, 0U, 0U, 1U, 0U},
        {6500U, 4095U, 0U, 0U, 1U, 0U},
        {0xFFFFFFFFUL, 0U, 1U, 0U, 1U, 0U}
    };
#else
    static const BenchStep steps[] = {
        { 3000U,    0U, 0U, 0U, 1U, 0U},
        { 8000U, 1024U, 0U, 0U, 1U, 0U},
        {10000U,    0U, 0U, 0U, 1U, 0U},
        {15000U, 2048U, 0U, 0U, 1U, 0U},
        {17000U, 2048U, 1U, 0U, 1U, 0U},
        {20000U, 2048U, 0U, 0U, 1U, 0U},
        {22000U,    0U, 0U, 0U, 1U, 0U},
        {27000U, 2048U, 0U, 1U, 1U, 0U},
        {32000U, 2048U, 0U, 0U, 1U, 0U},
        {33000U,    0U, 0U, 0U, 0U, 0U},
        {36000U, 2048U, 0U, 0U, 1U, 0U},
        {38000U,    0U, 0U, 0U, 1U, 0U},
        {43000U,    0U, 0U, 0U, 1U, 1U},
        {46000U,    0U, 0U, 0U, 1U, 0U},
        {50000U, 1024U, 0U, 0U, 1U, 0U},
        {0xFFFFFFFFUL, 0U, 0U, 0U, 1U, 0U}
    };
#endif
    static uint32_t start, last_tx;
    static uint8_t initialized, phase, sequence, printed;
    const uint32_t now = OsIf_GetTimeMs();

    if (!initialized) {
        start = now;
        last_tx = now - 20U;
        initialized = 1U;
#if ABS_STANDALONE_MOTOR_TEST
        Det_Print("[BENCH MOTOR] PULSE_MS=1500 CAP=20 OUT=1 ONE_SHOT=1");
#else
        Det_Print("[BENCH] APP_INJECTION=1 CAN=SILENT_LOOPBACK MOTOR_OUT=0");
#endif 
   }

    const uint32_t elapsed = (uint32_t)(now - start);
    const uint8_t count =
        (uint8_t)(sizeof(steps) / sizeof(steps[0]));

    while ((uint8_t)(phase + 1U) < count &&
           elapsed >= steps[phase].until_ms) {
        phase++;
        printed = 0U;
    }

    const BenchStep *s = &steps[phase];

    if (!printed) {
        Det_Printf(
            "[BENCH] PHASE=%u ADC=%u BRK=%u DIR=%u SEND=%u BADCRC=%u",
            (unsigned)phase, (unsigned)s->adc,
            (unsigned)s->brake, (unsigned)s->direction,
            (unsigned)s->send, (unsigned)s->bad_crc);
        printed = 1U;
    }

    if ((uint32_t)(now - last_tx) < 20U) return;
    last_tx = now;
    if (!s->send) return;

    uint8_t data[8] = {
        (uint8_t)s->adc, (uint8_t)(s->adc >> 8U),
        s->brake, s->direction, sequence++, 0U, 0U, 0U
    };

    Protocol_Seal(CAN_ID_MAIN_TO_ABS, data, 0xB1U);
    if (s->bad_crc) data[7] ^= 1U;

    AbsNodeS_CanRxIndication(CAN_ID_MAIN_TO_ABS, data, 8U);
}
#endif
int main(void)
{
#if ABS_PIN_PROBE
    PinProbe_Run();
#else
    EcuM_Init();
    SystemHealth_Init();
    Det_Printf("[BOOT] FW=R2D142 PROTOCOL=2 ROLE=%u SESSION=%u RESET=0x%08lX WDG=%u TEST=%u",
               PROJECT_ROLE, SystemHealth_GetSession(), (unsigned long)SystemHealth_GetResetFlags(),
               PROJECT_IWDG_ENABLE, PROJECT_TEST_HOOKS);
    EcuM_StartupTwo();
    Node_Init();
    Det_Print("[READY] PROTOCOL=2 DLC=8 CRC=APP UART=TX_IRQ");
    for (;;)
    {
#if PROJECT_TEST_HOOKS && defined(PROJECT_TEST_STALL_AT_MS)
        /* Logic-only watchdog qualification. One deliberate stall per power-on. */
        if (OsIf_GetTimeMs() >= PROJECT_TEST_STALL_AT_MS &&
            !(SystemHealth_GetResetFlags() & (1UL << 29U)))
            SystemHealth_Trap();
#endif
        SystemHealth_CycleBegin();
                EcuM_MainFunction();

#if ABS_STANDALONE_TEST
        Bench_Service();
#endif

        Node_Run();
        SystemHealth_CycleEnd();
        OsIf_DelayMs(LOOP_PERIOD);
    }
#endif
}
void NMI_Handler(void)
{
    SystemHealth_Trap();
}
void HardFault_Handler(void)
{
    SystemHealth_Trap();
}
void MemManage_Handler(void)
{
    SystemHealth_Trap();
}
void BusFault_Handler(void)
{
    SystemHealth_Trap();
}
void UsageFault_Handler(void)
{
    SystemHealth_Trap();
}
