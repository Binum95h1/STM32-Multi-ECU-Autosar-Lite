#include "SchM.h"

/* Single-core bare-metal lock shared across nested BSW calls.
 * NMI/HardFault are outside this exclusion mechanism. */
static volatile uint32 SchM_Depth = 0U;
static uint32 SchM_SavedPrimask = 0U;

void SchM_Init(void)
{
    SchM_Depth = 0U;
    SchM_SavedPrimask = 0U;
}

static void SchM_Enter(void)
{
    uint32 previous = 0U;
#if defined(__arm__) || defined(__thumb__)
    __asm volatile ("mrs %0, primask\n\tcpsid i" : "=r" (previous) : : "memory");
#endif
    if (SchM_Depth == 0U) { SchM_SavedPrimask = previous; }
    SchM_Depth++;
}

static void SchM_Exit(void)
{
    if (SchM_Depth == 0U) { return; }
    SchM_Depth--;
    if (SchM_Depth == 0U) {
#if defined(__arm__) || defined(__thumb__)
        __asm volatile ("msr primask, %0" : : "r" (SchM_SavedPrimask) : "memory");
#endif
    }
}

void SchM_Enter_Can_EXCLUSIVE_AREA_0(void) { SchM_Enter(); }
void SchM_Exit_Can_EXCLUSIVE_AREA_0(void) { SchM_Exit(); }
void SchM_Enter_CanIf_EXCLUSIVE_AREA_0(void) { SchM_Enter(); }
void SchM_Exit_CanIf_EXCLUSIVE_AREA_0(void) { SchM_Exit(); }
void SchM_Enter_ComIf_EXCLUSIVE_AREA_0(void) { SchM_Enter(); }
void SchM_Exit_ComIf_EXCLUSIVE_AREA_0(void) { SchM_Exit(); }
