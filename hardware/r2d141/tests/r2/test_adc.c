#include <assert.h>
#include <stdio.h>
#include "Reg.h"
#include "Adc.h"
static RCC_t rcc_shadow;
static ADC_t adc_shadow;
#undef RCC
#undef ADC1
#define RCC (&rcc_shadow)
#define ADC1 (&adc_shadow)
static uint32 sample=3000U;static uint8 fail;
void AdcHost_Start(void) { if(!fail) { ADC1->SR|=ADC_SR_EOC;ADC1->DR=sample; } }
void OsIf_DelayMs(uint32 ms) { (void)ms; }
void Det_Print(const char *s) { (void)s; }
void Det_Printf(const char *s,...) { (void)s; }
#include "Adc.c"
int main(void) {
    assert(!Adc_IsHealthy() && Adc_Read()==0U);
    Adc_Init();assert(!Adc_Ready && !Adc_IsHealthy()); /* stuck calibration model */
    Adc_Ready=1U;assert(Adc_Read()==3000U && Adc_IsHealthy());
    fail=1U;assert(Adc_Read()==0U && !Adc_IsHealthy());
    fail=0U;sample=0U;assert(Adc_Read()==0U && Adc_IsHealthy());
    puts("ADC_REGISTER_MODEL_PASS=5");return 0;
}
