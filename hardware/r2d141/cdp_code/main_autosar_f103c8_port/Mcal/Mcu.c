#include "Mcu.h"
#include "Reg.h"
#include "Project_Cfg.h"

/* Debugger-visible startup stage: 0=OK, 1=Flash, 2=HSE, 3=PLL, 4=switch. */
volatile uint32_t g_mcu_clock_fault = 0U;

static void Mcu_WaitValue(volatile uint32_t *reg, uint32_t mask,
                          uint32_t value, uint32_t fault)
{
    uint32_t remaining = 2000000UL;
    while ((*reg & mask) != value) {
        if (--remaining == 0U) {
            g_mcu_clock_fault = fault;
            /* No silent HSI fallback: peripheral divisors assume 72/36 MHz. */
            __asm volatile ("cpsid i" : : : "memory");
            for (;;) { __asm volatile ("nop"); }
        }
    }
}

void SystemInit(void)
{
    /* Clock is configured explicitly by Mcu_InitClock(). */
}

void nvic_enable(uint32_t irq)
{
    ((volatile uint32_t *)NVIC_ISER_BASE)[irq >> 5U] = (1UL << (irq & 0x1FU));
}

void Mcu_InitClock(void)
{
    /* STM32F103C8 target: HSE 8 MHz -> PLL x9 -> SYSCLK/HCLK 72 MHz.
     * APB1 = 36 MHz, APB2 = 72 MHz, ADC clock = 12 MHz.
     * Assumption: the target board actually has an 8 MHz HSE crystal.
     */

    /* Set Flash latency/prefetch before switching to the 72 MHz clock. */
    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_2WS;
    Mcu_WaitValue(&FLASH->ACR, FLASH_ACR_LATENCY_MASK,
                  FLASH_ACR_LATENCY_2WS, 1U);

    /* Enable and wait for the external high-speed clock. */
    RCC->CR |= RCC_CR_HSEON;
    Mcu_WaitValue(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY, 2U);

    /* Program F1 clock fields. Do not use the F4 PLLCFGR register here. */
    RCC->CFGR = RCC_CFGR_HPRE_DIV1
              | RCC_CFGR_PPRE1_DIV2
              | RCC_CFGR_PPRE2_DIV1
              | RCC_CFGR_ADCPRE_DIV6
              | RCC_CFGR_PLLSRC_HSE
              | RCC_CFGR_PLLMUL9;

    /* Enable PLL and wait until it is ready. */
    RCC->CR |= RCC_CR_PLLON;
    Mcu_WaitValue(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY, 3U);

    /* Switch SYSCLK to PLL and verify the switch status. */
    RCC->CFGR = (RCC->CFGR & ~0x3UL) | RCC_CFGR_SW_PLL;
    Mcu_WaitValue(&RCC->CFGR, (0x3UL << 2U), RCC_CFGR_SWS_PLL, 4U);
}

void Mcu_InitSysTick(void)
{
    /* HCLK = 72 MHz; one SysTick interrupt per 1 ms. */
    SYSTICK->LOAD = (SYSCLK_HZ / 1000UL) - 1UL;
    SYSTICK->VAL  = 0UL;
    SYSTICK->CTRL = SYSTICK_CLKSRC | SYSTICK_TICKINT | SYSTICK_ENABLE;
}
