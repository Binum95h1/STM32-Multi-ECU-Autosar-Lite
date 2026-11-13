#include "EcuM.h"
#include "Mcu.h"
#include "Dio.h"
#include "Uart.h"
#include "Can.h"
#include "CanIf.h"
#include "PduR.h"
#include "ComIf.h"
#include "BswM.h"
#include "SchM.h"
#include "Det.h"
#include "MotorIf.h"
#include "Project_Cfg.h"

volatile uint8 g_ecum_can_started = 0U;

#define ECUM_START_SEC_CODE
#include "MemMap.h"

void EcuM_Init(void)
{
    Mcu_Init();
    SchM_Init();
    Dio_Init();
    Uart_Init();
    Det_Init();
    Det_Start();
    MotorIf_Init();
    Can_Init(&Can_Config);
    CanIf_Init(&CanIf_Config);
    PduR_Init(&PduR_Config);
    ComIf_Init();
    BswM_Init();
    g_ecum_can_started = (Can_SetControllerMode(CAN_MAIN_CONTROLLER,
                                               CAN_CS_STARTED) == E_OK) ? 1U : 0U;
}

void EcuM_StartupTwo(void)
{
    Det_Print("\r\nManual AUTOSAR Classic-like STM32F103 ABS Demo - Level 3-lite\r\n");
    Det_Printf("[ABS] CAN IDs: RX_MAIN=0x%03lX TX_MAIN=0x%03lX DIAG=0x%03lX\r\n",
               (unsigned long)CAN_ID_MAIN_TO_ABS,
               (unsigned long)CAN_ID_ABS_TO_MAIN,
               (unsigned long)CAN_ID_CAN_DIAG_STATUS);
    Det_Printf("[PWM_MAP] MOTOR1=PA%u TIM1_CH%u OUT=%u FREQ_HZ=2000 CAP_PERCENT=%u",
               ABS_PWM_MOTOR1_PIN, ABS_PWM_MOTOR1_PIN == 10 ? 3U : 1U, ABS_MOTOR_OUTPUT_ENABLE, ABS_PWM_MAX_PERCENT);
    Det_Print("BOOT OK\r\n");
    Det_Print("UART2 OK\r\n");
#if ABS_STANDALONE_TEST
    Det_Print(g_ecum_can_started ? "CAN STARTED | SILENT LOOPBACK\r\n"
                                : "CAN START FAILED\r\n");
#else
    Det_Print(g_ecum_can_started ? "CAN STARTED | NORMAL 500 kbit/s\r\n"
                                : "CAN START FAILED\r\n");
#endif
#if ABS_MOTOR_OUTPUT_ENABLE
    Det_Print("MOTOR OUTPUT: ENABLED\r\n");
#else
    Det_Print("MOTOR OUTPUT: DISABLED | CAN integration build\r\n");
#endif
    Det_Print(g_ecum_can_started ? "CAN RX FIFO1 IRQ READY\r\n" : "CAN RX NOT READY\r\n");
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
