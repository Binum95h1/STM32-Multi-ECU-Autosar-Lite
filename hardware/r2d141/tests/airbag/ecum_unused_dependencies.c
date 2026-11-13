/* Link-only dependencies for the actual EcuM_StartupTwo host test.
 * Resolve the full EcuM translation unit without relying on section GC.
 * Calling any of these functions is a test-scope error, never a fake PASS.
 * This file is not part of the firmware Makefile or deployed source tree.
 */
#include <stdio.h>
#include <stdlib.h>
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

/* Dummy config objects are addressable for linking only, never consumed. */
const Uart_ConfigType Uart_Config = {0};
const I2c_ConfigType I2c_Config = {0};
const Can_ConfigType Can_Config = {0};
const CanIf_ConfigType CanIf_Config = {0};
const PduR_ConfigType PduR_Config = {0};

static _Noreturn void unexpected_dependency(const char *name)
{
    fprintf(stderr, "UNEXPECTED_ECUM_DEPENDENCY:%s\n", name);
    exit(86);
}

void Mcu_Init(const Mcu_ConfigType *config)
{
    (void)config; unexpected_dependency(__func__);
}
void Mcu_InitSysTick(void) { unexpected_dependency(__func__); }
void SchM_Init(void) { unexpected_dependency(__func__); }
void Dio_Init(const void *config)
{
    (void)config; unexpected_dependency(__func__);
}
void Uart_Init(const Uart_ConfigType *config)
{
    (void)config; unexpected_dependency(__func__);
}
void Det_Init(void) { unexpected_dependency(__func__); }
void Det_Start(void) { unexpected_dependency(__func__); }
void I2c_Init(const I2c_ConfigType *config)
{
    (void)config; unexpected_dependency(__func__);
}
void Can_Init(const Can_ConfigType *config)
{
    (void)config; unexpected_dependency(__func__);
}
Std_ReturnType Can_SetControllerMode(uint8 controller, Can_ControllerStateType mode)
{
    (void)controller; (void)mode; unexpected_dependency(__func__);
}
void CanIf_Init(const CanIf_ConfigType *config)
{
    (void)config; unexpected_dependency(__func__);
}
void PduR_Init(const PduR_ConfigType *config)
{
    (void)config; unexpected_dependency(__func__);
}
void ComIf_Init(void) { unexpected_dependency(__func__); }
void BswM_Init(void) { unexpected_dependency(__func__); }
void BswM_MainFunction(void) { unexpected_dependency(__func__); }
void CanIf_MainFunction(void) { unexpected_dependency(__func__); }
void PduR_MainFunction(void) { unexpected_dependency(__func__); }
