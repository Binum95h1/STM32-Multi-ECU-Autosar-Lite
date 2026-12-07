#include "EcuM.h"
#include "Mcu.h"
#include "Dio.h"
#include "Uart.h"
#include "Adc.h"
#include "I2c.h"
#include "Can.h"
#include "CanIf.h"
#include "PduR.h"
#include "ComIf.h"
#include "BswM.h"
#include "SchM.h"
#include "Det.h"
#include "Project_Cfg.h"

volatile uint8 g_ecum_can_started = 0U;

void EcuM_Init(void)
{
    Mcu_InitClock();
    Mcu_InitSysTick();
    SchM_Init();
    Dio_Init();
    Uart_Init();
    Det_Init();
    Det_Start();
    Adc_Init();
    I2c_Init();
    Can_Init(&Can_Config);
    CanIf_Init(&CanIf_Config);
    PduR_Init(&PduR_Config);
    ComIf_Init();
    BswM_Init();
    /* Start reception only after all routing/buffers are initialized. */
    g_ecum_can_started = (Can_SetControllerMode(CAN_MAIN_CONTROLLER,
                                               CAN_CS_STARTED) == E_OK) ? 1U : 0U;
}

void EcuM_StartupTwo(void)
{
    Det_Print("\r\n=============================\r\n");
    Det_Print("Manual AUTOSAR Classic-like STM32F103C8T6 Main Demo - Level 3-lite\r\n");
    Det_Printf("[MAIN] CAN IDs: TX_ABS=0x%03lX RX_AIRBAG=0x%03lX RX_ABS=0x%03lX DIAG=0x%03lX\r\n",
               (unsigned long)CAN_ID_MAIN_TO_ABS,
               (unsigned long)CAN_ID_AIRBAG_TO_MAIN,
               (unsigned long)CAN_ID_ABS_TO_MAIN,
               (unsigned long)CAN_ID_CAN_DIAG_STATUS);
    Det_Print("BOOT OK\r\n");
    Det_Print("UART2 OK\r\n");
    Det_Print((g_ecum_can_started != 0U) ? "CAN STARTED (runtime RX/TX still to test)\r\n"
                                          : "CAN START FAILED\r\n");
#if CAN_SILENT_LOOPBACK_TEST
    extern void LoopbackProbe_Run(void);
    Det_Print("TEST BUILD: SILENT LOOPBACK, NOT NORMAL BUS MODE\r\n");
    LoopbackProbe_Run();
#endif
    BswM_RequestMode(BSWM_STATE_RUN);
}

void EcuM_MainFunction(void)
{
    BswM_MainFunction();
    CanIf_MainFunction();
    PduR_MainFunction();
}
