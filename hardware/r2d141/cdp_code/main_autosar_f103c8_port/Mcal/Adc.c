#include "Adc.h"
#include "Reg.h"
#include "OsIf.h"
#include "Det.h"

static uint32 Adc_LastValue = 0U;
static uint8 Adc_Ready = 0U;
static boolean Adc_Healthy = FALSE;
boolean Adc_IsHealthy(void)
{
    return Adc_Healthy;
}

void Adc_Init(void)
{
    uint32 timeout;
    Adc_Ready = 0U;
    Adc_Healthy = FALSE;

    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

    /* F103 ADC clock is selected in RCC_CFGR (PCLK2 / 6 = 12 MHz).
     * This target has no ADC_CMN/CCR common register as found on F4.
     */
    RCC->CFGR = (RCC->CFGR & ~(0x3UL << 14U)) | RCC_CFGR_ADCPRE_DIV6;

    ADC1->CR1 = 0U;
    ADC1->CR2 = 0U;

    /* ADC1_IN4 = PA4. Choose a 55.5-cycle sample time for stability with
     * moderate/high source impedance, then convert one regular channel.
     */
    ADC1->SMPR2 = (ADC1->SMPR2 & ~(0x7UL << 12U)) | (0x5UL << 12U);
    ADC1->SQR1 &= ~(0xFUL << 20U); /* L = 0: one conversion */
    ADC1->SQR3 = (ADC1->SQR3 & ~0x1FUL) | 4UL;

    /* Power up ADC and perform calibration as required by STM32F1. */
    ADC1->CR2 = ADC_CR2_ADON;
    OsIf_DelayMs(1U);

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    timeout = ADC_TIMEOUT;
    while ((ADC1->CR2 & ADC_CR2_RSTCAL) != 0U)
    {
        if (--timeout == 0U)
        {
            Det_Print("ADC reset-calibration timeout\r\n");
            return;
        }
    }

    ADC1->CR2 |= ADC_CR2_CAL;
    timeout = ADC_TIMEOUT;
    while ((ADC1->CR2 & ADC_CR2_CAL) != 0U)
    {
        if (--timeout == 0U)
        {
            Det_Print("ADC calibration timeout\r\n");
            return;
        }
    }

    /* F1 software-start requires EXTTRIG enabled. EOC is cleared by reading DR. */
    ADC1->CR2 = ADC_CR2_EXTTRIG | ADC_CR2_EXTSEL_SWSTART | ADC_CR2_ADON;
    Adc_Ready = 1U;
}

uint32 Adc_Read(void)
{
    uint32 cnt = ADC_TIMEOUT;
    uint32 val;

    if (Adc_Ready == 0U)
    {
        Adc_Healthy = FALSE;
        return 0U;
    }
    /* A second write of ADON=1 can itself trigger a conversion on F1. */
    if ((ADC1->CR2 & ADC_CR2_ADON) == 0U)
    {
        ADC1->CR2 |= ADC_CR2_ADON;
        OsIf_DelayMs(1U);
    }

    (void)ADC1->DR;
    ADC1->SR = 0U;
    ADC1->CR2 |= ADC_CR2_SWSTART;
#ifdef ADC_HOST_TEST
    AdcHost_Start();
#endif

    while ((ADC1->SR & ADC_SR_EOC) == 0U)
    {
        if (--cnt == 0U)
        {
            if (Adc_Healthy)
                Det_Printf("ADC TIMEOUT | SR=0x%08lX CR2=0x%08lX DR=0x%08lX\r\n",
                           (unsigned long)ADC1->SR, (unsigned long)ADC1->CR2,
                           (unsigned long)ADC1->DR);
            Adc_Healthy = FALSE;
            return 0U;
        }
    }

    val = ADC1->DR & 0x0FFFUL;
    /* Keep calibrated ADC powered between foreground samples. */
    Adc_Healthy = TRUE;
    Adc_LastValue = val;
    return val;
}
