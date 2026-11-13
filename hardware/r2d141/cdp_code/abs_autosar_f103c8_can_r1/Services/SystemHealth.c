#include "SystemHealth.h"
#include "Project_Cfg.h"
#include "OsIf.h"
static uint8 boot_session = 1U;
static uint32 reset_flags, cycle_start, cycle_max;
#if defined(__arm__) || defined(__thumb__) || defined(HEALTH_HOST_MODEL)
#ifdef HEALTH_HOST_MODEL
extern volatile uint32 *HealthHost_Reg(uint32 address);
#define REG32(a) (*HealthHost_Reg(a))
#define REG16(a) (*(volatile uint16 *)HealthHost_Reg(a))
#else
#define REG32(a) (*(volatile uint32 *)(a))
#define REG16(a) (*(volatile uint16 *)(a))
#endif
#endif
void SystemHealth_Init(void)
{
#if defined(__arm__) || defined(__thumb__) || defined(HEALTH_HOST_MODEL)
    reset_flags = REG32(0x40021024UL);
    REG32(0x4002101CUL) |= (1UL << 27U) | (1UL << 28U);
    REG32(0x40007000UL) |= 1UL << 8U;
    if (REG16(0x40006C04UL) == 0xA5B2U)
        boot_session = (uint8)(REG16(0x40006C08UL) + 1U);
    REG16(0x40006C04UL) = 0xA5B2U;
    REG16(0x40006C08UL) = boot_session;
    REG32(0x40021024UL) |= 1UL << 24U;
#if PROJECT_IWDG_ENABLE
    REG32(0x40021024UL) |= 1UL;
    {
        uint32 wait = 1000000UL;
        while (!(REG32(0x40021024UL) & 2UL))
            if (--wait == 0U)
                SystemHealth_Trap();
    }
    REG32(0x40003000UL) = 0x5555U;
    {
        uint32 wait = 1000000UL;
        while (REG32(0x4000300CUL))
            if (--wait == 0U)
                SystemHealth_Trap();
    }
    REG32(0x40003004UL) = 5U; /* /128; nominal 4 s at 40 kHz LSI. */
    REG32(0x40003008UL) = 1249U;
    {
        uint32 wait = 1000000UL;
        while (REG32(0x4000300CUL))
            if (--wait == 0U)
                SystemHealth_Trap();
    }
    REG32(0x40003000UL) = 0xAAAAU;
    REG32(0x40003000UL) = 0xCCCCU;
#endif
#endif
    cycle_start = OsIf_GetTimeMs();
    cycle_max = 0U;
}
uint8 SystemHealth_GetSession(void)
{
    return boot_session;
}
uint32 SystemHealth_GetResetFlags(void)
{
    return reset_flags;
}
uint32 SystemHealth_GetCycleMaxMs(void)
{
    return cycle_max;
}
void SystemHealth_CycleBegin(void)
{
    cycle_start = OsIf_GetTimeMs();
}
void SystemHealth_CycleEnd(void)
{
    uint32 elapsed = (uint32)(OsIf_GetTimeMs() - cycle_start);
    if (elapsed > cycle_max)
        cycle_max = elapsed;
#if (defined(__arm__) || defined(__thumb__) || defined(HEALTH_HOST_MODEL)) && PROJECT_IWDG_ENABLE
    /* Only the completed foreground cycle refreshes IWDG. Never SysTick. */
    if (elapsed < 1000U)
        REG32(0x40003000UL) = 0xAAAAU;
#endif
}
void SystemHealth_ForceSafeOutputs(void)
{
#if (defined(__arm__) || defined(__thumb__) || defined(HEALTH_HOST_MODEL)) && PROJECT_ROLE == 2
    REG32(0x40021018UL) |= (1UL << 2U) | (1UL << 3U);
    REG32(0x40010C10UL) = 3UL << 16U; /* PB0/PB1 preloaded LOW. */
    REG32(0x40010C00UL) = (REG32(0x40010C00UL) & ~0xFFUL) | 0x22UL;
    REG32(0x40010814UL) = (1UL << 8U) | (1UL << 9U) | (1UL << 10U);
    REG32(0x40010804UL) = (REG32(0x40010804UL) & ~0xFFFUL) | 0x222UL;
#endif
}
void SystemHealth_Trap(void)
{
    SystemHealth_ForceSafeOutputs();
    for (;;)
    {
    }
}
