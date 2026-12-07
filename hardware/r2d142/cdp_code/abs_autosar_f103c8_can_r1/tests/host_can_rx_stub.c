/* Host-only fallback. Never add this file to the MCU Makefile. */
#include "Can.h"

Std_ReturnType Can_GetRxCounters(uint8 controller, Can_RxCountersType *stats)
{
    if ((controller != CAN_MAIN_CONTROLLER) || (stats == NULL_PTR)) {
        return E_NOT_OK;
    }
    /* No CAN hardware is accessed by the application host harness. */
    stats->frames = 0U;
    stats->overflowEvents = 0U;
    stats->rejectedFrames = 0U;
    return E_OK;
}
