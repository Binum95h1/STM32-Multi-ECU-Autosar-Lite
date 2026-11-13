#ifndef MCAL_ADC_H
#define MCAL_ADC_H

#include "Std_Types.h"

void Adc_Init(void);
uint32 Adc_Read(void);
boolean Adc_IsHealthy(void);

#endif /* MCAL_ADC_H */
