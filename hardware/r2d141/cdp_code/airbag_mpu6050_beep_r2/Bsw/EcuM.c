#include "EcuM.h"
#include "Mcu.h"
#include "Dio.h"
#include "Uart.h"
#include "I2c.h"
#include "Can.h"
#include "CanIf.h"
#include "PduR.h"
#include "ComIf.h"
#include "BswM.h"
#include "SchM.h"
#include "Det.h"
#include "OsIf.h"
#include "AccelIf.h"
#include "Project_Cfg.h"
#include "BuzzerIf.h"

#define ECUM_START_SEC_CODE
#include "MemMap.h"

void EcuM_Init(void)
{
    Mcu_Init(NULL_PTR);
    Mcu_InitSysTick();
    SchM_Init();
    Dio_Init(NULL_PTR);
    Uart_Init(&Uart_Config);
    Det_Init();
    Det_Start();
    I2c_Init(&I2c_Config);
#if !AIRBAG_SENSOR_ONLY
    Can_Init(&Can_Config);
    (void)Can_SetControllerMode(CAN_MAIN_CONTROLLER, CAN_CS_STARTED);
    CanIf_Init(&CanIf_Config);
    PduR_Init(&PduR_Config);
    ComIf_Init();
    BswM_Init();
#endif
}

void EcuM_StartupTwo(void)
{
    Det_Print("\r\nManual AUTOSAR Classic-like STM32F103 Airbag Demo - Level 3-lite\r\n");
    /* Normal power-up/reset is silent. Only collision enables the pattern. */
    (void)BuzzerIf_SetAlarm(FALSE);

    (void)AccelIf_Init();
    Det_Print("[SENSOR INIT] COOPERATIVE RETRY; HEALTH=INITIALIZING");
    BswM_RequestMode(BSWM_STATE_RUN);
}

void EcuM_MainFunction(void)
{
    BswM_MainFunction();
    CanIf_MainFunction();
    PduR_MainFunction();
}

#define ECUM_STOP_SEC_CODE
#include "MemMap.h"
