#include "EcuM.h"
#include "OsIf.h"
#include "Det.h"
#include "SystemHealth.h"
#include "Project_Cfg.h"
#include "AirbagS.h"
#include "AirbagS_Cfg.h"
#include "Dio.h"
#define Node_Init AirbagS_Init
#define Node_Run AirbagS_MainFunction
#define LOOP_PERIOD AIRBAGS_MAIN_PERIOD_MS
int main(void)
{
    Dio_InitBuzzerSafe();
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
        Node_Run();
        SystemHealth_CycleEnd();
        OsIf_DelayMs(LOOP_PERIOD);
    }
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
