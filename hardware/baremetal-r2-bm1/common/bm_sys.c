/*
 * bm_sys.c - Clock tree, SysTick, boot session counter and loop timing.
 * Register sequence is identical to the AUTOSAR-lite Mcu/SystemHealth code so
 * that both builds run on the same clock configuration.
 */
#include "bm_sys.h"
#include "bm_reg.h"

static volatile uint32_t tick_ms;
static uint8_t boot_session = 1U;
static uint32_t reset_flags;
static uint32_t loop_start;
static uint32_t loop_max;

void SystemInit(void)
{
    /* clock is set explicitly in sys_init_clock() */
}

void SysTick_Handler(void)
{
    tick_ms++;
}

uint32_t millis(void)
{
    return tick_ms;
}

void delay_ms(uint32_t ms)
{
    uint32_t start = tick_ms;
    while ((uint32_t)(tick_ms - start) < ms)
    {
        __asm volatile("nop");
    }
}

static void wait_bits(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    uint32_t left = 2000000UL;
    while ((*reg & mask) != value)
    {
        if (--left == 0U)
        {
            /* No HSI fallback: every divider below assumes 72/36 MHz. */
            __asm volatile("cpsid i" ::: "memory");
            for (;;)
            {
            }
        }
    }
}

void sys_init_clock(void)
{
    FLASH_ACR = (1UL << 4) | 2UL; /* prefetch on, 2 wait states */
    wait_bits(&FLASH_ACR, 7UL, 2UL);
    RCC->CR |= 1UL << 16; /* HSEON */
    wait_bits(&RCC->CR, 1UL << 17, 1UL << 17);
    /* AHB/1, APB1/2, APB2/1, ADC/6, PLL source HSE, PLL x9 */
    RCC->CFGR = (4UL << 8) | (2UL << 14) | (1UL << 16) | (7UL << 18);
    RCC->CR |= 1UL << 24; /* PLLON */
    wait_bits(&RCC->CR, 1UL << 25, 1UL << 25);
    RCC->CFGR = (RCC->CFGR & ~3UL) | 2UL; /* SYSCLK = PLL */
    wait_bits(&RCC->CFGR, 3UL << 2, 2UL << 2);
}

void sys_init_tick(void)
{
    SYSTICK->LOAD = 72000UL - 1UL;
    SYSTICK->VAL = 0U;
    SYSTICK->CTRL = 7U; /* HCLK, interrupt, enable */
}

void sys_init_session(void)
{
    reset_flags = RCC->CSR;
    RCC->APB1ENR |= (1UL << 27) | (1UL << 28); /* BKP + PWR clocks */
    REG32(0x40007000UL) |= 1UL << 8;           /* PWR_CR.DBP */
    if (REG16(0x40006C04UL) == 0xA5B2U)
    {
        boot_session = (uint8_t)(REG16(0x40006C08UL) + 1U);
    }
    REG16(0x40006C04UL) = 0xA5B2U;
    REG16(0x40006C08UL) = boot_session;
    RCC->CSR |= 1UL << 24; /* clear reset flags */
    loop_start = tick_ms;
    loop_max = 0U;
}

uint8_t sys_session(void)
{
    return boot_session;
}

uint32_t sys_reset_flags(void)
{
    return reset_flags;
}

void sys_loop_begin(void)
{
    loop_start = tick_ms;
}

void sys_loop_end(void)
{
    uint32_t elapsed = (uint32_t)(tick_ms - loop_start);
    if (elapsed > loop_max)
    {
        loop_max = elapsed;
    }
}

uint32_t sys_loop_max_ms(void)
{
    return loop_max;
}

void sys_trap(void)
{
    sys_force_safe_outputs();
    for (;;)
    {
    }
}

void NMI_Handler(void)
{
    sys_trap();
}
void HardFault_Handler(void)
{
    sys_trap();
}
void MemManage_Handler(void)
{
    sys_trap();
}
void BusFault_Handler(void)
{
    sys_trap();
}
void UsageFault_Handler(void)
{
    sys_trap();
}
