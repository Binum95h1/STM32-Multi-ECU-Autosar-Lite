/*
 * abs_motor.c - Register-level PWM, direction pins and encoder for the ABS ECU.
 * Same register values as Pwm_Encoder.c / Dio.c of the AUTOSAR-lite build.
 */
#include "abs_motor.h"
#include "bm_reg.h"

static uint8_t dir_state = 255U;
static uint32_t dir_changes;

void motor_io_init(void)
{
    RCC->APB2ENR |= (1UL << 0) | (1UL << 2) | (1UL << 3) | (1UL << 5) | (1UL << 11); /* AFIO, A, B, D, TIM1 */
    RCC->APB1ENR |= (1UL << 0) | (1UL << 1);                                       /* TIM2, TIM3 */
    AFIO_MAPR = 2UL << 24; /* SWD on, JTAG off */

    /* PA4/PA5: second-motor direction outputs (unused, held low) */
    GPIOA->CRL = (GPIOA->CRL & ~((0xFUL << 16) | (0xFUL << 20))) | (0x2UL << 16) | (0x2UL << 20);
    GPIOA->BRR = (1UL << 4) | (1UL << 5);

    /* PB0/PB1 direct AIN1/AIN2: preload low, then output push-pull */
    GPIOB->BSRR = 3UL << 16;
    GPIOB->CRL = (GPIOB->CRL & ~0xFFUL) | 0x22UL;
    dir_state = 255U;
    dir_changes = 0U;
    motor_set_dir(0U, 0U);

    /* TIM1 PWM: outputs preloaded low before the AF mux */
    GPIOA->BRR = (1UL << 8) | (1UL << 9) | (1UL << 10);
    GPIOA->CRH = (GPIOA->CRH & ~0xFFFUL) | 0x222UL;
    TIM1->CR1 = 0U;
    TIM1->CCER = 0U;
    TIM1->BDTR = 0U;
    TIM1->PSC = 0U;
    TIM1->ARR = PWM_ARR;
    TIM1->CCR1 = 0U;
    TIM1->CCR2 = 0U;
    TIM1->CCR3 = 0U;
    TIM1->CCMR1 = (6UL << 12) | (1UL << 11); /* CH2 PWM1 + preload (spare) */
    TIM1->CCMR2 = (6UL << 4) | (1UL << 3);   /* CH3 PWM1 + preload */
    GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 8)) | (0xAUL << 8); /* PA10 AF PP 2 MHz */
    TIM1->CCER = (1UL << 8) | (1UL << 4);
    GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 4)) | (0xAUL << 4);
    TIM1->EGR = 1U;
    TIM1->BDTR = 1UL << 15; /* MOE */
    TIM1->CR1 = 1U;

    /* Encoders: TIM2 PA0/PA1 (used), TIM3 PA6/PA7 (spare); inputs pull-up */
    GPIOA->BSRR = (1UL << 0) | (1UL << 1) | (1UL << 6) | (1UL << 7);
    GPIOA->CRL &= ~((0xFUL << 0) | (0xFUL << 4) | (0xFUL << 24) | (0xFUL << 28));
    GPIOA->CRL |= (0x8UL << 0) | (0x8UL << 4) | (0x8UL << 24) | (0x8UL << 28);
    TIM2->PSC = 0U;
    TIM2->ARR = 65535U;
    TIM2->CCMR1 = 1UL | (1UL << 8);
    TIM2->SMCR = 3U; /* encoder mode 3 (TI1 and TI2) */
    TIM2->CCER = 1UL | (1UL << 4);
    TIM2->CR1 = 1U;
    TIM3->PSC = 0U;
    TIM3->ARR = 65535U;
    TIM3->CCMR1 = 1UL | (1UL << 8);
    TIM3->SMCR = 3U;
    TIM3->CCER = 1UL | (1UL << 4);
    TIM3->CR1 = 1U;
}

void motor_set_pwm(uint16_t ccr)
{
    if (ccr > PWM_ARR)
    {
        ccr = PWM_ARR;
    }
    TIM1->CCR3 = ccr;
    TIM1->CCR1 = 0U;
    TIM1->CCR2 = 0U;
    if (ccr == 0U)
    {
        TIM1->EGR = 1U; /* latch zero immediately, before direction pins change */
    }
}

void motor_set_dir(uint8_t in1, uint8_t in2)
{
    uint8_t next = (uint8_t)((in1 ? 1U : 0U) | (in2 ? 2U : 0U));
    if (next == 3U)
    {
        next = 0U;
    }
    if (next != dir_state)
    {
        GPIOB->BSRR = (uint32_t)next | ((uint32_t)(3U & ~next) << 16);
        if (dir_state != 255U)
        {
            dir_changes++;
        }
        dir_state = next;
    }
}

uint8_t motor_dir_state(void)
{
    return (dir_state == 255U) ? 0U : dir_state;
}

uint32_t motor_dir_changes(void)
{
    return dir_changes;
}

uint16_t encoder_count(void)
{
    return (uint16_t)TIM2->CNT;
}
