/* Execute real PWM MCAL against register shadows; waveform/load remain untested. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "Reg.h"
static RCC_TypeDef rcc;
static GPIO_TypeDef gpio;
static TIM1_TypeDef tim1;
static TIM_TypeDef tim2, tim3;
#undef RCC
#undef GPIOA
#undef TIM1
#undef TIM2
#undef TIM3
#define RCC (&rcc)
#define GPIOA (&gpio)
#define TIM1 (&tim1)
#define TIM2 (&tim2)
#define TIM3 (&tim3)
#include "Pwm_Encoder.c"
int main(void)
{
    gpio.CRH=0x76543210UL;
    memset(&tim1,0xFF,sizeof(tim1));
    PwmEncoder_Init();
    assert((gpio.CRH & ~0xFFFUL)==(0x76543210UL & ~0xFFFUL));
    assert(gpio.BRR==((1UL<<8)|(1UL<<9)|(1UL<<10)));
    assert(tim1.ARR==35995 && tim1.PSC==0 && tim1.CR1==1 && tim1.BDTR==(1UL<<15));
    assert(tim1.CCR1==0 && tim1.CCR2==0 && tim1.CCR3==0);
#if ABS_PWM_MOTOR1_PIN == 10
    assert((gpio.CRH&0xFFFU)==0xAA2U);
    assert(tim1.CCMR2==0x68U && tim1.CCMR1==0x6800U && tim1.CCER==0x110U);
#else
    assert((gpio.CRH&0xFFFU)==0x2AAU);
    assert(tim1.CCMR2==0 && tim1.CCMR1==0x6868U && tim1.CCER==0x11U);
#endif
    Pwm_SetMotor(7199U,1234U);
#if ABS_PWM_MOTOR1_PIN == 10
    assert(tim1.CCR3==7199 && tim1.CCR1==0);
#else
    assert(tim1.CCR1==7199 && tim1.CCR3==0);
#endif
    assert(tim1.CCR2==1234 && Pwm_GetPeriod()==35995);
    Pwm_SetMotor(65535U,65535U);
    assert(tim1.CCR2==35995 && tim1.CCR1+tim1.CCR3==35995);
    tim1.EGR=0U;Pwm_SetMotor(0,0);assert(tim1.EGR==1U);assert(tim1.CCR1==0 && tim1.CCR2==0 && tim1.CCR3==0);
    tim2.CNT=0x1234;tim3.CNT=0x5678;
    assert(Encoder_GetCount1()==0x1234 && Encoder_GetCount2()==0x5678);
#if ABS_PIN_PROBE
    for (unsigned stage=0;stage<4;stage++) {
        PwmProbe_SetStage(stage);
        assert(((gpio.CRH>>((ABS_PWM_MOTOR1_PIN-8)*4))&15U)==(stage==2?10U:2U));
        assert(tim1.CCR2==0 && tim1.CCR1+tim1.CCR3==(stage==2?7199U:0U));
        if(stage==1)assert(gpio.BSRR==(1UL<<ABS_PWM_MOTOR1_PIN));
    }
#endif
    printf("PWM_REGISTER_MODEL_PASS PIN=PA%u PROBE=%u; PHYSICAL_WAVEFORM=PENDING\n",ABS_PWM_MOTOR1_PIN,ABS_PIN_PROBE);
    return 0;
}
