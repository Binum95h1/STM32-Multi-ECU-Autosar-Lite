#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "Reg.h"
#include "Dio.h"
#include "Project_Cfg.h"
static RCC_t test_rcc;
static GPIO_t test_a,test_b;
static AFIO_t test_afio;
#undef RCC
#undef GPIOA
#undef GPIOB
#undef AFIO
#define RCC (&test_rcc)
#define GPIOA (&test_a)
#define GPIOB (&test_b)
#define AFIO (&test_afio)
#include "Dio.c"
Std_ReturnType Det_ReportError(uint16 module,uint8 instance,uint8 api,uint8 error)
{
    (void)module;(void)instance;(void)api;(void)error;return E_OK;
}
int main(void)
{
    unsigned cases=0;
    test_rcc.APB2ENR=0x80000000U;
    test_a.CRH=0xAAAAAAAAU;test_b.CRL=0x12345678U;
    const uint32 before=test_a.CRH;
    Dio_InitBuzzerSafe();
    assert(test_rcc.APB2ENR==(0x80000000U|(1UL<<2U)));cases++;
    assert(test_a.BRR==(1UL<<10U));cases++;
    assert((test_a.CRH&~(0xFUL<<8U))==(before&~(0xFUL<<8U)));cases++;
#if AIRBAG_BUZZER_OUTPUT_ENABLE
    assert(((test_a.CRH>>8U)&0xFU)==2U);
#else
    assert(((test_a.CRH>>8U)&0xFU)==8U);
#endif
    cases++;
    assert(test_b.CRL==0x12345678U);cases++;
    Dio_Init(NULL_PTR);
    assert(((test_a.CRH>>12U)&15U)==4U && ((test_a.CRH>>16U)&15U)==11U);
#if AIRBAG_BUZZER_OUTPUT_ENABLE
    assert(((test_a.CRH>>8U)&15U)==2U);
#else
    assert(((test_a.CRH>>8U)&15U)==8U);
#endif
    cases++;
    printf("HOST_GPIO_QUIET_PASS=%u OUT=%u\n",cases,AIRBAG_BUZZER_OUTPUT_ENABLE);
    return 0;
}
