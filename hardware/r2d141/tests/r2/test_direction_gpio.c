#include <assert.h>
#include <stdio.h>
#include "Reg.h"
static RCC_TypeDef rcc;static GPIO_TypeDef ga,gb;static AFIO_TypeDef afio;
#undef RCC
#undef GPIOA
#undef GPIOB
#undef AFIO
#define RCC (&rcc)
#define GPIOA (&ga)
#define GPIOB (&gb)
#define AFIO (&afio)
#include "Dio.c"
int main(void)
{
    Dio_Init();assert(gb.BSRR==0x30000UL && Dio_GetMotor1State()==0 && Dio_GetMotor1Changes()==0);
    Dio_WriteMotor1(1,0);assert(gb.BSRR==0x20001UL && Dio_GetMotor1State()==1 && Dio_GetMotor1Changes()==1);
    gb.BSRR=0xDEADU;for(unsigned i=0;i<100;i++)Dio_WriteMotor1(1,0);
    assert(gb.BSRR==0xDEADU && Dio_GetMotor1Changes()==1);
    Dio_WriteMotor1(0,1);assert(gb.BSRR==0x10002UL && Dio_GetMotor1State()==2 && Dio_GetMotor1Changes()==2);
    Dio_WriteMotor1(1,1);assert(gb.BSRR==0x30000UL && Dio_GetMotor1State()==0 && Dio_GetMotor1Changes()==3);
    puts("DIRECT_GPIO_MODEL_PASS; atomic pair/state/cache/transition-counter");return 0;
}
