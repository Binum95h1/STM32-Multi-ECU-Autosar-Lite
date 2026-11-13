/* Real SystemHealth with a register shadow; NOT a physical watchdog/reset test. */
#include <assert.h>
#include <stdio.h>
#include "SystemHealth.h"
static uint32 tick;static volatile uint32 regs[20];
uint32 OsIf_GetTimeMs(void) { return tick; }
volatile uint32 *HealthHost_Reg(uint32 a)
{
    switch(a) {
    case 0x40021024UL:return &regs[0];case 0x4002101CUL:return &regs[1];case 0x40007000UL:return &regs[2];
    case 0x40006C04UL:return &regs[3];case 0x40006C08UL:return &regs[4];case 0x40003000UL:return &regs[5];
    case 0x40003004UL:return &regs[6];case 0x40003008UL:return &regs[7];case 0x4000300CUL:return &regs[8];
    case 0x40021018UL:return &regs[9];case 0x40010814UL:return &regs[10];case 0x40010804UL:return &regs[11];
    case 0x40010C10UL:return &regs[12];case 0x40010C00UL:return &regs[13];
    default:assert(0);return &regs[19];
    }
}
int main(void)
{
    regs[0]=(1UL<<29U)|2U;SystemHealth_Init();assert(SystemHealth_GetResetFlags()&(1UL<<29U));assert(regs[6]==5U && regs[7]==1249U && regs[5]==0xCCCCU);assert(SystemHealth_GetSession()==1U);
    SystemHealth_Init();assert(SystemHealth_GetSession()==2U);
    regs[5]=0U;tick=100U;SystemHealth_CycleBegin();tick=120U;SystemHealth_CycleEnd();assert(regs[5]==0xAAAAU && SystemHealth_GetCycleMaxMs()==20U);
    regs[5]=0U;SystemHealth_CycleBegin();tick+=1000U;SystemHealth_CycleEnd();assert(regs[5]==0U && SystemHealth_GetCycleMaxMs()==1000U);
    regs[11]=0xABCDEFFFU;regs[13]=0xA5FFFFFFU;
    SystemHealth_ForceSafeOutputs();assert(regs[10]==((1UL<<8U)|(1UL<<9U)|(1UL<<10U)) && (regs[11]&0xFFFU)==0x222U && (regs[11]&~0xFFFU)==0xABCDE000U);
    assert(regs[12]==0x30000U && regs[13]==0xA5FFFF22U);
    puts("WATCHDOG_REGISTER_MODEL_PASS=5; PHYSICAL_RESET=PENDING");return 0;
}
