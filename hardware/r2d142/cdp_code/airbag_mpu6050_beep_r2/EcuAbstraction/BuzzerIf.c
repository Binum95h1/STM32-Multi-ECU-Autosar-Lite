#include "BuzzerIf.h"
#include "Dio.h"
#include "OsIf.h"
#include "Project_Cfg.h"

static boolean alarm_active;
static uint32 alarm_start_tick;

Std_ReturnType BuzzerIf_Set(boolean on)
{
#if AIRBAG_BUZZER_OUTPUT_ENABLE
    Dio_WriteChannel(DIO_CHANNEL_BUZZER, (on != FALSE) ? STD_HIGH : STD_LOW);
#else
    (void)on;
#endif
    return E_OK;
}

Std_ReturnType BuzzerIf_SetAlarm(boolean active)
{
    uint32 now;
    uint32 elapsed;
    uint32 phase;
    const uint32 period = (uint32)AIRBAG_BUZZER_ON_MS +
                          (uint32)AIRBAG_BUZZER_OFF_MS;
    if (active == FALSE) {
        alarm_active = FALSE;
        return BuzzerIf_Set(FALSE);
    }
    now = OsIf_GetTimeMs();
    if (alarm_active == FALSE) {
        alarm_active = TRUE;
        alarm_start_tick = now;
    }
    /* Unsigned subtraction handles the 32-bit tick wrap. A late call selects
     * the current phase once; there is no blocking wait or catch-up loop. */
    elapsed = (uint32)(now - alarm_start_tick);
    phase = elapsed % period;
    alarm_start_tick = now - phase;
    return BuzzerIf_Set((phase < (uint32)AIRBAG_BUZZER_ON_MS) ? TRUE : FALSE);
}
