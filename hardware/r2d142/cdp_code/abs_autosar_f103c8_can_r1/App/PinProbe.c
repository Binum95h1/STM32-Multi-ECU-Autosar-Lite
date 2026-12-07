#include "Project_Cfg.h"
#if ABS_PIN_PROBE
#include "PinProbe.h"
#include "Mcu.h"
#include "SchM.h"
#include "Dio.h"
#include "Uart.h"
#include "Det.h"
#include "OsIf.h"
#include "Pwm_Encoder.h"
_Noreturn void PinProbe_Run(void)
{
    uint32_t start;
    uint8_t last = 255U;
    Mcu_Init();
    SchM_Init();
    Dio_Init(); /* Direction outputs LOW throughout test. */
    Uart_Init();
    Det_Init();
    Det_Start();
    PwmEncoder_Init();
    start = OsIf_GetTimeMs();
    for (;;) {
        uint32_t elapsed = (uint32_t)(OsIf_GetTimeMs() - start);
        uint8_t stage = elapsed < 4000U ? 0U : elapsed < 8000U ? 1U : elapsed < 12000U ? 2U : 3U;
        if (stage != last) {
            PwmProbe_SetStage(stage);
            last = stage;
        }
        Det_Printf("[PIN_PROBE] PA%u STAGE=%u EXPECT=%s CAN=OFF MOTOR=DISCONNECTED",
                   ABS_PWM_MOTOR1_PIN, stage,
                   stage == 1U ? "HIGH_3V3" : stage == 2U ? "PWM20_2KHZ" : "LOW_0V");
        OsIf_DelayMs(1000U);
        /* Stage 3 latches LOW even after tick wrap; power/reset explicitly to repeat. */
        if (stage == 3U) for (;;) { OsIf_DelayMs(1000U); }
    }
}
#endif
