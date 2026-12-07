#include "Mcu.h"
#include "Reg.h"
#include "Project_Cfg.h"

static volatile uint32_t g_tick;
/* 0=OK, 1=Flash latency, 2=HSE, 3=PLL, 4=clock switch. */
volatile uint32_t g_mcu_clock_fault = 0U;

void SystemInit(void) { }
void SysTick_Handler(void) { g_tick++; }
uint32_t Mcu_GetTick(void) { return g_tick; }
void Mcu_Delay(uint32_t ms)
{
    uint32_t start = g_tick;
    while ((uint32_t)(g_tick - start) < ms) { __asm volatile ("nop"); }
}

static void Mcu_Wait(volatile uint32_t *reg, uint32_t mask,
                     uint32_t value, uint32_t fault)
{
    uint32_t remaining = 2000000UL;
    while ((*reg & mask) != value) {
        if (--remaining == 0U) {
            g_mcu_clock_fault = fault;
            __asm volatile ("cpsid i" : : : "memory");
            for (;;) { __asm volatile ("nop"); }
        }
    }
}

void Mcu_Init(void)
{
    /* Requires an 8 MHz HSE crystal: HCLK72, PCLK1=36, PCLK2=72 MHz. */
    FLASH->ACR = (1UL << 4U) | 2UL;
    Mcu_Wait(&FLASH->ACR, 7UL, 2UL, 1U);
    RCC->CR |= (1UL << 16U);
    Mcu_Wait(&RCC->CR, 1UL << 17U, 1UL << 17U, 2U);
    RCC->CFGR = (4UL << 8U) | (2UL << 14U) | (1UL << 16U) | (7UL << 18U);
    RCC->CR |= (1UL << 24U);
    Mcu_Wait(&RCC->CR, 1UL << 25U, 1UL << 25U, 3U);
    RCC->CFGR = (RCC->CFGR & ~3UL) | 2UL;
    Mcu_Wait(&RCC->CFGR, 3UL << 2U, 2UL << 2U, 4U);
    SYSTICK->LOAD = SYSCLK_HZ / 1000UL - 1UL;
    SYSTICK->VAL = 0U;
    SYSTICK->CTRL = 7U;
}
