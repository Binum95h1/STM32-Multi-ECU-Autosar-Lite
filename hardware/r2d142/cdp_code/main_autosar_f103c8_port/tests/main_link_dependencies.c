/* Host-only dependencies for complete Main test linkage without section GC. */
#include <stdio.h>
#include <stdlib.h>
#include "Can.h"
static _Noreturn void unexpected(const char *name)
{
    fprintf(stderr,"UNEXPECTED_MAIN_DEPENDENCY:%s\n",name);
    exit(86);
}
Std_ReturnType Can_SetControllerMode(uint8 controller, Can_ControllerStateType mode)
{ (void)controller; (void)mode; unexpected(__func__); }
Std_ReturnType Can_GetControllerMode(uint8 controller, Can_ControllerStateType *mode)
{ (void)controller; (void)mode; unexpected(__func__); }
Std_ReturnType Can_GetControllerErrorState(uint8 controller, Can_ErrorStateType *state)
{ (void)controller; (void)state; unexpected(__func__); }
void Can_MainFunction_BusOff(void) { unexpected(__func__); }
void Can_MainFunction_Mode(void) { unexpected(__func__); }
void Can_MainFunction_Write(void) { unexpected(__func__); }
void Can_MainFunction_Read(void) { unexpected(__func__); }
