#include "Pwm_Encoder.h"
#include "Reg.h"
#include "Project_Cfg.h"
#define TIM1_ARR_VALUE 35995U
void PwmEncoder_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_TIM1EN | RCC_APB2ENR_AFIOEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN | RCC_APB1ENR_TIM3EN;
    /* Preload LOW before AF mux. PA8 is retired and stays GPIO LOW in PA10 builds.
     * Configure the timer while its outputs are disabled; CAN PA11/PA12 untouched. */
    GPIOA->BRR = (1UL << 8U) | (1UL << 9U) | (1UL << 10U);
    GPIOA->CRH = (GPIOA->CRH & ~0xFFFUL) | 0x222UL;
    TIM1->CR1 = 0U;
    TIM1->CCER = 0U;
    TIM1->BDTR = 0U;
    TIM1->PSC = 0U;
    TIM1->ARR = TIM1_ARR_VALUE;
    TIM1->CCR1 = 0U;
    TIM1->CCR2 = 0U;
    TIM1->CCR3 = 0U;
    TIM1->CCMR1 = TIM_CCMR_OC2M_PWM1 | TIM_CCMR_OC2PE;
    TIM1->CCMR2 = 0U;
#if ABS_PWM_MOTOR1_PIN == 10
    /* CH3 uses CCMR2 low byte and CCER bit 8, not CH1 registers. */
    TIM1->CCMR2 = TIM_CCMR_OC1M_PWM1 | TIM_CCMR_OC1PE;
    GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 8U)) | (0xAUL << 8U);
    TIM1->CCER = (1UL << 8U) | TIM_CCER_CC2E;
#else
    TIM1->CCMR1 |= TIM_CCMR_OC1M_PWM1 | TIM_CCMR_OC1PE;
    GPIOA->CRH = (GPIOA->CRH & ~0xFUL) | 0xAUL;
    TIM1->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E;
#endif
    GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 4U)) | (0xAUL << 4U);
    TIM1->EGR = 1U;
    TIM1->BDTR = TIM_BDTR_MOE;
    TIM1->CR1 = TIM_CR1_CEN;
    /* Encoder inputs: TIM2 PA0/PA1, TIM3 PA6/PA7; pull up when disconnected. */
    GPIOA->BSRR = (1UL << 0U) | (1UL << 1U) | (1UL << 6U) | (1UL << 7U);
    GPIOA->CRL &= ~((0xFUL<<0) | (0xFUL<<4) | (0xFUL<<24) | (0xFUL<<28));
    GPIOA->CRL |=  ((0x8UL<<0) | (0x8UL<<4) | (0x8UL<<24) | (0x8UL<<28));
    TIM2->PSC=0; 
    TIM2->ARR=65535U; 
    TIM2->CCMR1 = TIM_CCMR1_CC1S_TI1 | TIM_CCMR1_CC2S_TI2; 
    TIM2->SMCR = TIM_SMCR_SMS_ENCODER_TI12; 
    TIM2->CCER=TIM_CCER_CC1E|TIM_CCER_CC2E; 
    TIM2->CR1=TIM_CR1_CEN;
    TIM3->PSC=0; 
    TIM3->ARR=65535U; 
    TIM3->CCMR1 = TIM_CCMR1_CC1S_TI1 | TIM_CCMR1_CC2S_TI2; 
    TIM3->SMCR = TIM_SMCR_SMS_ENCODER_TI12; 
    TIM3->CCER=TIM_CCER_CC1E|TIM_CCER_CC2E; 
    TIM3->CR1=TIM_CR1_CEN;
}
void Pwm_SetMotor(uint16_t ccr1, uint16_t ccr2){ 
    /* Saturate invalid callers instead of producing a full-on compare > ARR. */
    if (ccr1 > TIM1_ARR_VALUE) ccr1 = TIM1_ARR_VALUE;
    if (ccr2 > TIM1_ARR_VALUE) ccr2 = TIM1_ARR_VALUE;
#if ABS_PWM_MOTOR1_PIN == 10
    TIM1->CCR3=ccr1;
    TIM1->CCR1=0U;
#else
    TIM1->CCR1=ccr1;
    TIM1->CCR3=0U;
#endif 
    TIM1->CCR2=ccr2;
    /* CCR preloads normally latch at the next period. A complete stop must
     * latch zero before changing direct direction pins, not 0.5 ms later. */
    if (ccr1 == 0U && ccr2 == 0U) TIM1->EGR = 1U;
}
uint16_t Pwm_GetPeriod(void){ 
    return (uint16_t)TIM1->ARR; 
}
uint16_t Encoder_GetCount1(void){ 
    return (uint16_t)TIM2->CNT; 
}
uint16_t Encoder_GetCount2(void){ 
    return (uint16_t)TIM3->CNT; 
}


#if ABS_PIN_PROBE
/* Isolated, one-shot diagnostic only: no load/driver wire may be attached. */
void PwmProbe_SetStage(uint8_t stage)
{
    const uint32_t shift = (ABS_PWM_MOTOR1_PIN - 8U) * 4U;
    Pwm_SetMotor(0U, 0U);
    GPIOA->BRR = 1UL << ABS_PWM_MOTOR1_PIN;
    GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << shift)) | (0x2UL << shift);
    if (stage == 1U) {
        GPIOA->BSRR = 1UL << ABS_PWM_MOTOR1_PIN;
    } else if (stage == 2U) {
        Pwm_SetMotor((uint16_t)((TIM1_ARR_VALUE + 1UL) / 5UL), 0U);
        TIM1->EGR = 1U; /* Latch test compare before selecting AF. */
        GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << shift)) | (0xAUL << shift);
    }
}
#endif
