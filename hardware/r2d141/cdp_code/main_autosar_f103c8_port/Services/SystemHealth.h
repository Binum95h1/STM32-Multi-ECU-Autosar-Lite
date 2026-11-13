#ifndef SYSTEM_HEALTH_H
#define SYSTEM_HEALTH_H
#include "Std_Types.h"
#ifndef PROJECT_IWDG_ENABLE
#define PROJECT_IWDG_ENABLE 0
#endif
void SystemHealth_Init(void);
uint8 SystemHealth_GetSession(void);
uint32 SystemHealth_GetResetFlags(void);
uint32 SystemHealth_GetCycleMaxMs(void);
void SystemHealth_CycleBegin(void);
void SystemHealth_CycleEnd(void);
void SystemHealth_ForceSafeOutputs(void);
void SystemHealth_Trap(void);
#endif
