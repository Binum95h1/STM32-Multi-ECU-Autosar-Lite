#ifndef PWM_ENCODER_H
#define PWM_ENCODER_H
#include <stdint.h>
#include "Project_Cfg.h"
void PwmEncoder_Init(void);
void Pwm_SetMotor(uint16_t ccr1, uint16_t ccr2);
uint16_t Pwm_GetPeriod(void);
uint16_t Encoder_GetCount1(void);
uint16_t Encoder_GetCount2(void);
#if ABS_PIN_PROBE
void PwmProbe_SetStage(uint8_t stage);
#endif
#endif
