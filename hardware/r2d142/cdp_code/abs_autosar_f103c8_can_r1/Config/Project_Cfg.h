#ifndef PROJECT_CFG_H
#define PROJECT_CFG_H

/* Motor 1: PA10/TIM1_CH3. PA8 is selectable ONLY for isolated diagnosis. */
#ifndef ABS_PWM_MOTOR1_PIN
#define ABS_PWM_MOTOR1_PIN 10
#endif
#ifndef ABS_PIN_PROBE
#define ABS_PIN_PROBE 0
#endif
#if (ABS_PWM_MOTOR1_PIN != 8) && (ABS_PWM_MOTOR1_PIN != 10)
#error "Motor PWM supports PA8/CH1 or PA10/CH3 only"
#endif
#if ABS_PIN_PROBE && ABS_MOTOR_OUTPUT_ENABLE
#error "Isolated pin probe must not enable normal motor control"
#endif

#define SYSCLK_HZ                 72000000UL
#define APB1_CLK_HZ               36000000UL

#define CAN_ID_MAIN_TO_ABS        0x121U
#define CAN_ID_ABS_TO_MAIN        0x122U
#define CAN_ID_CAN_DIAG_STATUS    0x212U

#define ABS_MAIN_PERIOD_MS        1U
#define ABS_CAN_DIAG_PERIOD_MS    500U
#define CAN_TIMEOUT_CNT           1000000UL
#define UART_TIMEOUT_CNT          100000UL

/* CAN-only integration default: keep motor pins inactive. */
#ifndef ABS_MOTOR_OUTPUT_ENABLE
#define ABS_MOTOR_OUTPUT_ENABLE    0
#endif
#if (ABS_MOTOR_OUTPUT_ENABLE != 0) && (ABS_MOTOR_OUTPUT_ENABLE != 1)
#error "ABS_MOTOR_OUTPUT_ENABLE must be 0 or 1"
#endif
#define ABS_LOG_PERIOD_MS          200U

/* A/B measurement: mute routine UART text, keep status and error logs. */
#ifndef ABS_VERBOSE_LOG
#define ABS_VERBOSE_LOG            1
#endif
#if (ABS_VERBOSE_LOG != 0) && (ABS_VERBOSE_LOG != 1)
#error "ABS_VERBOSE_LOG must be 0 or 1"
#endif

/* Enable only for the receive-path measurement build. */
#ifndef ABS_RX_DIAGNOSTICS
#define ABS_RX_DIAGNOSTICS         0
#endif
#if (ABS_RX_DIAGNOSTICS != 0) && (ABS_RX_DIAGNOSTICS != 1)
#error "ABS_RX_DIAGNOSTICS must be 0 or 1"
#endif

/* Physical bench configuration; both ECUs must agree. */
#ifndef PHYSICAL_MOTOR_COUNT
#define PHYSICAL_MOTOR_COUNT       1
#endif
#if (PHYSICAL_MOTOR_COUNT != 1) && (PHYSICAL_MOTOR_COUNT != 2)
#error "PHYSICAL_MOTOR_COUNT must be 1 or 2"
#endif

/* Raw encoder logging is independent of routine UART verbosity. */
#ifndef ABS_ENCODER_DIAGNOSTICS
#define ABS_ENCODER_DIAGNOSTICS    1
#endif
#if (ABS_ENCODER_DIAGNOSTICS != 0) && (ABS_ENCODER_DIAGNOSTICS != 1)
#error "ABS_ENCODER_DIAGNOSTICS must be 0 or 1"
#endif

/* Leave speed unavailable until counts/revolution and diameter are measured. */
#ifndef ABS_ENCODER_CALIBRATED
#define ABS_ENCODER_CALIBRATED     0
#endif
#if (ABS_ENCODER_CALIBRATED != 0) && (ABS_ENCODER_CALIBRATED != 1)
#error "ABS_ENCODER_CALIBRATED must be 0 or 1"
#endif
#ifndef ABS_COUNTS_PER_WHEEL_REV
#define ABS_COUNTS_PER_WHEEL_REV   0.0f
#endif
#ifndef ABS_WHEEL_DIAMETER_MM
#define ABS_WHEEL_DIAMETER_MM      0.0f
#endif


/* Initial bench policy. PWM is a percentage of timer full scale, not speed. */
#define ABS_NEUTRAL_ADC_MAX              80U
#define ABS_ARM_NEUTRAL_MS               500U
#define ABS_ARM_MAX_FRAME_GAP_MS         100U
#define ABS_MOTOR_CONTROL_PERIOD_MS     20U
#ifndef ABS_PWM_MAX_PERCENT
#define ABS_PWM_MAX_PERCENT             80U
#endif
#if (ABS_PWM_MAX_PERCENT < 1) || (ABS_PWM_MAX_PERCENT > 80)
#error "Bench duty limit must be 1..80 percent at regulated 12 V"
#endif
#define ABS_THROTTLE_START_ADC           160U
#define ABS_THROTTLE_START_CONFIRM_MS    60U
#define ABS_PWM_RISE_PERCENT_PER_SEC     20U
#define ABS_PWM_FALL_PERCENT_PER_SEC     40U
#define ABS_REVERSE_WAIT_MS             500U
/* Direct XY160D inputs: PWM stays zero for this software setup guard.
 * This is a conservative bench setting, not a measured optocoupler delay. */
#define ABS_DIRECTION_SETUP_MS           5U
#define ABS_ENCODER_QUIET_MS             200U
#define ABS_STALL_GRACE_MS               1500U
/* R2D142 (PCB-R2, VM = 2S Li-ion 7.0-8.4 V instead of the 12 V bench supply):
 * the stall monitor may only judge "no encoder motion" at a duty that surely moves a
 * free wheel. 15 % was validated at VM 12 V (about 1.8 V effective); the same 1.8 V
 * needs about 26 % at 7.0 V, so 35 % keeps a margin for gearbox stiction and cell sag.
 * Below this duty a not-yet-turning wheel is "starting", not "stalled".
 * Profiles with ABS_PWM_MAX_PERCENT below this value (run20) therefore have no stall
 * monitoring.  Re-check this value if VM, motor or gearbox change. */
#define ABS_STALL_MIN_PERCENT            35U

/* Periodic safety trace; RXD and encoder remain at 1 Hz. */
#define ABS_SAFE_LOG_PERIOD_MS          200U


#define PROJECT_ROLE 2
#ifndef PROJECT_TEST_HOOKS
#define PROJECT_TEST_HOOKS 0
#endif 
#ifndef ABS_STANDALONE_TEST
#define ABS_STANDALONE_TEST 0
#endif

#ifndef ABS_STANDALONE_MOTOR_TEST
#define ABS_STANDALONE_MOTOR_TEST 0
#endif

#if ABS_STANDALONE_TEST && ABS_PIN_PROBE
#error "Standalone test must not use pin probe"
#endif

#if ABS_STANDALONE_TEST && ABS_MOTOR_OUTPUT_ENABLE && !ABS_STANDALONE_MOTOR_TEST
#error "Logic-only test must keep motor output disabled"
#endif

#if ABS_STANDALONE_MOTOR_TEST && (!ABS_STANDALONE_TEST || !ABS_MOTOR_OUTPUT_ENABLE || PHYSICAL_MOTOR_COUNT != 1 || ABS_PWM_MAX_PERCENT != 20)
#error "Motor pulse requires standalone=1, output=1, one motor, cap=20"
#endif
#endif /* PROJECT_CFG_H */
