/*
 * abs_motor.h - TB6612FNG drive (PWMA = PA10/TIM1_CH3 2 kHz, AIN1/AIN2 = PB0/PB1)
 * and quadrature encoder on TIM2 (PA0/PA1).
 */
#ifndef ABS_MOTOR_H
#define ABS_MOTOR_H

#include <stdint.h>

#define PWM_ARR 35995U /* 72 MHz / (35995 + 1) = 2 kHz */

void motor_io_init(void);
void motor_set_pwm(uint16_t ccr);
void motor_set_dir(uint8_t in1, uint8_t in2);
uint8_t motor_dir_state(void);   /* 1 = 10, 2 = 01, 0 = 00 */
uint32_t motor_dir_changes(void);
uint16_t encoder_count(void);

#endif
