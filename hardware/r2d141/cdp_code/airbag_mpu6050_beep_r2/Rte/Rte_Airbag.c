#include "Rte_Airbag.h"
#include "BuzzerIf.h"
#include "ComIf.h"
#include "CanIf.h"
#include "Can_Cfg.h"
#include "OsIf.h"
#include "Det.h"
#include <stdarg.h>
#include <stdio.h>

Std_ReturnType Rte_Read_AirbagS_Acceleration(AccelIf_AxesMgType *axes)
{
    return AccelIf_ReadAxesMg(axes);
}

Std_ReturnType Rte_Call_AirbagS_Buzzer_Set(boolean on)
{
    return BuzzerIf_Set(on);
}

Std_ReturnType Rte_Call_AirbagS_Buzzer_SetAlarm(boolean active)
{
    return BuzzerIf_SetAlarm(active);
}

Std_ReturnType Rte_Call_AirbagS_Com_SendDeployFlag(boolean flag)
{
    return ComIf_SendDeployFlag(flag);
}

Std_ReturnType Rte_Call_AirbagS_Com_SendCanDiagStatus(const Can_DebugStatusType *status)
{
    return ComIf_SendCanDiagStatus(status);
}

Std_ReturnType Rte_Call_AirbagS_CanIf_GetDebugStatus(Can_DebugStatusType *status)
{
    return CanIf_GetDebugStatus(CAN_MAIN_CONTROLLER, status);
}

uint32 Rte_Call_AirbagS_Com_GetDeployTxOkCount(void)
{
    return ComIf_GetDeployTxOkCount();
}

uint32 Rte_Call_AirbagS_Com_GetDeployTxFailCount(void)
{
    return ComIf_GetDeployTxFailCount();
}

uint8 Rte_Call_AirbagS_Com_GetDeploySeqCounter(void)
{
    return ComIf_GetDeploySeqCounter();
}

uint32 Rte_Call_AirbagS_OsIf_GetTimeMs(void)
{
    return OsIf_GetTimeMs();
}

void Rte_Call_AirbagS_OsIf_DelayMs(uint32 ms)
{
    OsIf_DelayMs(ms);
}

void Rte_Call_AirbagS_Det_Log(const char *s)
{
    Det_Print(s);
}

void Rte_Call_AirbagS_Det_Logf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    Det_VPrintf(fmt, args);
    va_end(args);
}

void Rte_Call_AirbagS_Sensor_Service(void)
{
    (void)AccelIf_Service();
}
void Rte_Read_AirbagS_SensorStatus(AccelIf_StatusType *out)
{
    AccelIf_GetStatus(out);
}
Std_ReturnType Rte_Call_AirbagS_Com_SendHealth(boolean deploy, uint8 health, uint8 step, uint8 age)
{
    return ComIf_SendAirbagStatus(deploy, health, step, age);
}
