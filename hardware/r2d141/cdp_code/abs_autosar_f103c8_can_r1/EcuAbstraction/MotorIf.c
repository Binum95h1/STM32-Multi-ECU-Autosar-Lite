#include "MotorIf.h"
#include "Pwm_Encoder.h"
#include "Dio.h"
#include "Project_Cfg.h"

void MotorIf_Init(void)
{
    PwmEncoder_Init();
    MotorIf_SetPwm(0U, 0U);
    MotorIf_SetDirection1(0U, 0U);
    MotorIf_SetDirection2(0U, 0U);
}

void MotorIf_SetPwm(uint16 ccr1, uint16 ccr2){
#if ABS_MOTOR_OUTPUT_ENABLE
#if PHYSICAL_MOTOR_COUNT == 1
    (void)ccr2;
    Pwm_SetMotor(ccr1, 0U);
#else
    Pwm_SetMotor(ccr1, ccr2);
#endif
#else
    (void)ccr1; (void)ccr2;
    Pwm_SetMotor(0U, 0U);
#endif
}

uint16 MotorIf_GetPwmPeriod(void){
    return Pwm_GetPeriod();
}

uint16 MotorIf_GetEncoderCount1(void){
    return Encoder_GetCount1();
}

uint16 MotorIf_GetEncoderCount2(void){
#if PHYSICAL_MOTOR_COUNT == 1
    return 0U;
#else
    return Encoder_GetCount2();
#endif
}

void MotorIf_SetDirection1(uint8 in1, uint8 in2){
#if ABS_MOTOR_OUTPUT_ENABLE
    Dio_WriteMotor1(in1, in2);
#else
    (void)in1; (void)in2;
    Dio_WriteMotor1(0U, 0U);
#endif
}

void MotorIf_SetDirection2(uint8 in1, uint8 in2){
#if ABS_MOTOR_OUTPUT_ENABLE && (PHYSICAL_MOTOR_COUNT == 2)
    Dio_WriteMotor2(in1, in2);
#else
    (void)in1; (void)in2;
    Dio_WriteMotor2(0U, 0U);
#endif
}

uint8 MotorIf_GetDirectionState(void) { return Dio_GetMotor1State(); }
uint32 MotorIf_GetDirectionChanges(void) { return Dio_GetMotor1Changes(); }
