#include "AbsNodeS.h"
#include "Project_Cfg.h"
#include "Rte_Abs.h"
#include "ComIf_Cfg.h"
#include "ComIf_Types.h"

#include <stdint.h>
#include "PeerMonitor.h"
#include "ComIf.h"
#include "Uart.h"
#include "SystemHealth.h"
#include "Throttle.h"
#include "Project_Protocol.h"
static PeerMonitor main_peer;
static uint32 uart_health_tick;

/* ============================================================
 *  Wheel / Encoder configuration
 * ============================================================ */

/* Geometry is configured only after the raw-count calibration. */
#define WHEEL_CIRCUM_MM (3.1415926f * ABS_WHEEL_DIAMETER_MM)
#define COUNTS_PER_WHEEL_REV ABS_COUNTS_PER_WHEEL_REV

/* ============================================================
 *  Timing configuration
 * ============================================================ */

#define SPEED_SAMPLE_TIME_MS 100U

#define CAN_TX_PERIOD_MS 100U
#define CAN_DIAG_PERIOD_MS 500U
#define CAN_STAT_PERIOD_MS 1000U

#define CAN_RX_TIMEOUT_MS 300U
#define MOTOR_MONITOR_PERIOD_MS 100U

/* ============================================================
 *  Motor / PWM configuration
 * ============================================================ */

#define PWM_DEAD_ADC ABS_NEUTRAL_ADC_MAX
#define PWM_MIN_PERCENT 0U
#define PWM_MAX_PERCENT ABS_PWM_MAX_PERCENT
#define ADC_FULL_SCALE 4095U

#define MOTOR_NO_RESPONSE_LIMIT 5U

/* ============================================================
 *  Motor state
 * ============================================================ */

#define MOTOR_STATE_STOP 0U
#define MOTOR_STATE_FORWARD 1U
#define MOTOR_STATE_REVERSE 2U
#define MOTOR_STATE_BRAKE 3U
#define MOTOR_STATE_FAULT 4U

/* ============================================================
 *  Diagnostic Trouble Code
 * ============================================================ */

#define DTC_NONE 0x00000000UL
#define DTC_CAN_TIMEOUT 0x00000001UL
#define DTC_MOTOR_NO_RESPONSE 0x00000002UL
#define DTC_INVALID_COMMAND 0x00000004UL

/* ============================================================
 *  Static variables
 * ============================================================ */

static uint8_t main_cmd1;
static uint8_t main_cmd2;
static uint8_t main_sw1;
static uint8_t main_sw2;

static uint8_t abs_rx_new_data;
static uint8_t abs_to_main_cnt;

static uint8_t main_rx_seq;
volatile uint8_t main_rx_last_seq;
volatile uint8_t main_rx_seq_valid;

volatile uint32_t abs_rx_main_count;
volatile uint32_t abs_rx_main_lost;
volatile uint32_t abs_tx_main_ok;
volatile uint32_t abs_tx_main_fail;

volatile uint16_t adc_raw_from_main;
volatile uint16_t pwm_motor1;
volatile uint16_t pwm_motor2;

volatile uint8_t motor_state;
volatile uint8_t wheel1_speed;
volatile uint8_t wheel2_speed;
volatile uint8_t abs_motor_armed;
/* 0=disarmed, 1=ready, 2=running, 3=ramp-down, 4=direction wait,
 * 5=direct direction setup with PWM held at zero. */
volatile uint8_t abs_motor_phase;
volatile uint16_t abs_motor_target_pwm;
/* ADC snapshot used to calculate the currently logged target. */
volatile uint16_t abs_motor_control_adc;
static uint8_t motor_no_response_cnt;
static uint8_t motor_no_response_cnt2;
static uint8_t neutral_tracking;
static uint8_t fault_neutral_tracking;
static uint32_t fault_neutral_tick;
static uint8_t main_command_seen;
static uint8_t drive_direction;
static uint8_t drive_direction_valid;
static uint8_t drive_direction_history;
static uint32_t neutral_start_tick;
static uint32_t motor_control_last_tick;
static uint32_t reverse_wait_tick;
static uint32_t direction_setup_tick;
static uint32_t encoder_quiet_tick;
static uint32_t motor_run_start_tick;
static uint32_t ramp_remainder;
static Throttle_State throttle;
static uint16_t wait_encoder1, wait_encoder2;
#if ABS_MOTOR_OUTPUT_ENABLE
static uint16_t monitor_encoder1, monitor_encoder2;
#endif

/* Unsigned accumulation intentionally wraps modulo 2^32. */
volatile uint32_t encoder1_total_counts;
volatile int32_t encoder1_last_delta;
volatile uint32_t encoder_sample_elapsed_ms;
static int32_t enc1_prev;
static int32_t enc2_prev;

static uint32_t speed_last_tick;
static uint32_t can_tx_last_tick;
static uint32_t can_diag_last_tick;
static uint32_t can_stat_last_tick;
static uint32_t safe_log_last_tick;
static uint32_t encoder_log_last_tick;
static uint8_t status_log_cursor;
static uint8_t status_log_profile_pending;
static uint32_t abs_rx_last_tick;
static uint32_t motor_monitor_last_tick;

volatile uint32_t abs_dtc_flags;
static uint32_t abs_last_log_tick;
static uint8_t abs_log_due;

/* ============================================================
 *  Local functions
 * ============================================================ */

static void Motor_Disarm(void);

static uint16_t Map_ADC_To_PWM(uint16_t adc)
{
    uint32_t arr;
    uint32_t min;
    uint32_t max;
    uint32_t ccr;

    arr = Rte_Call_AbsS_Motor_GetPwmPeriod();
    min = (arr * PWM_MIN_PERCENT) / 100U;
    max = (arr * PWM_MAX_PERCENT) / 100U;

    if (adc <= PWM_DEAD_ADC)
    {
        return 0U;
    }

    ccr = min + ((uint32_t)(adc - PWM_DEAD_ADC) * (max - min)) / (ADC_FULL_SCALE - PWM_DEAD_ADC);

    if (ccr > max)
    {
        ccr = max;
    }

    return (uint16_t)ccr;
}

static void Motor_Stop(void)
{
    Rte_Call_AbsS_Motor_SetPwm(0U, 0U);
    Rte_Call_AbsS_Motor_SetDirection1(0U, 0U);
    Rte_Call_AbsS_Motor_SetDirection2(0U, 0U);

    pwm_motor1 = 0U;
    pwm_motor2 = 0U;
    motor_state = MOTOR_STATE_STOP;
}

static void Motor_Forward(uint16_t pwm)
{
    Rte_Call_AbsS_Motor_SetDirection1(1U, 0U);
#if PHYSICAL_MOTOR_COUNT == 2
    Rte_Call_AbsS_Motor_SetDirection2(1U, 0U);
#else
    Rte_Call_AbsS_Motor_SetDirection2(0U, 0U);
#endif
#if PHYSICAL_MOTOR_COUNT == 2
    Rte_Call_AbsS_Motor_SetPwm(pwm, pwm);
#else
    Rte_Call_AbsS_Motor_SetPwm(pwm, 0U);
#endif

    motor_state = MOTOR_STATE_FORWARD;
}

static void Motor_Reverse(uint16_t pwm)
{
    Rte_Call_AbsS_Motor_SetDirection1(0U, 1U);
#if PHYSICAL_MOTOR_COUNT == 2
    Rte_Call_AbsS_Motor_SetDirection2(0U, 1U);
#else
    Rte_Call_AbsS_Motor_SetDirection2(0U, 0U);
#endif
#if PHYSICAL_MOTOR_COUNT == 2
    Rte_Call_AbsS_Motor_SetPwm(pwm, pwm);
#else
    Rte_Call_AbsS_Motor_SetPwm(pwm, 0U);
#endif

    motor_state = MOTOR_STATE_REVERSE;
}

/* Apply direct IN1/IN2 only after forcing ENA PWM off. */
static void Motor_PrepareDirection(uint8_t direction)
{
    drive_direction_history = 1U;
    Rte_Call_AbsS_Motor_SetPwm(0U, 0U);
    pwm_motor1 = 0U;
    pwm_motor2 = 0U;
    if (direction == 0U)
    {
        Rte_Call_AbsS_Motor_SetDirection1(1U, 0U);
#if PHYSICAL_MOTOR_COUNT == 2
        Rte_Call_AbsS_Motor_SetDirection2(1U, 0U);
#else
        Rte_Call_AbsS_Motor_SetDirection2(0U, 0U);
#endif
    }
    else
    {
        Rte_Call_AbsS_Motor_SetDirection1(0U, 1U);
#if PHYSICAL_MOTOR_COUNT == 2
        Rte_Call_AbsS_Motor_SetDirection2(0U, 1U);
#else
        Rte_Call_AbsS_Motor_SetDirection2(0U, 0U);
#endif
    }
    motor_state = MOTOR_STATE_STOP;
}

static void ABS_EnterSafeState(uint32_t dtc)
{
    abs_dtc_flags |= dtc;

    Motor_Disarm();
    motor_state = MOTOR_STATE_FAULT;
}

/* ============================================================
 *  Debug log functions
 * ============================================================ */

#if ABS_VERBOSE_LOG
static void Print_MAIN_RX(void)
{
    Rte_Call_AbsS_Det_Logf("[ABS RX MAIN] ID=0x121 | ADC=%u | BRAKE=%u | DIR=%u | "
                           "SEQ=%u | RX=%lu | LOST=%lu\r\n",
                           adc_raw_from_main, main_sw1, main_sw2, main_rx_seq, abs_rx_main_count,
                           abs_rx_main_lost);
}

#endif

static void Print_ABS_TX(const uint8_t *data)
{
    uint8 trace[8] = {data[0], data[1], data[2], data[3], (uint8)abs_dtc_flags, 0U, 0U, 0U};
    Protocol_Seal(0x122U, trace, SystemHealth_GetSession());
    Rte_Call_AbsS_Det_Logf(
        "[ABS TX MAIN] ID=0x122 DLC=8 W1=%u W2=%u STATE=%u SEQ=%u "
        "TX_ENQUEUE=%lu TX_FAIL=%lu RAW=%02X %02X %02X %02X %02X %02X %02X %02X",
        data[0], data[1], data[2], data[3], (unsigned long)abs_tx_main_ok, (unsigned long)abs_tx_main_fail,
        trace[0], trace[1], trace[2], trace[3], trace[4], trace[5], trace[6], trace[7]);
}


static void Print_ABS_STAT(void)
{
#if ABS_RX_DIAGNOSTICS
    ComIf_RxDiagnosticsType stats;
    if (Rte_Call_AbsS_Com_GetRxDiagnostics(&stats) == E_OK)
    {
        /* One aggregate record per second. */
        Rte_Call_AbsS_Det_Logf(
            "[ABS RXD] HW=%lu IN=%lu OUT=%lu OVW=%lu FIFO=%lu REJ=%lu P=%u LOST=%lu "
            "ID=0x121 DLC=8 ADC=%u BRAKE=%u DIR=%u SEQ=%u\r\n",
            (unsigned long)stats.driver.frames, (unsigned long)stats.received,
            (unsigned long)stats.consumed, (unsigned long)stats.overwritten,
            (unsigned long)stats.driver.overflowEvents, (unsigned long)stats.driver.rejectedFrames,
            (unsigned int)stats.pending, (unsigned long)abs_rx_main_lost,
            (unsigned int)adc_raw_from_main, (unsigned int)main_sw1,
            (unsigned int)main_sw2, (unsigned int)main_rx_seq);
    }
#else
    Rte_Call_AbsS_Det_Logf("[ABS STAT] RX_MAIN=%lu | LOST_MAIN=%lu | "
                           "TX_MAIN_ENQUEUE=%lu | TX_MAIN_FAIL=%lu\r\n",
                           abs_rx_main_count, abs_rx_main_lost, abs_tx_main_ok, abs_tx_main_fail);
#endif
}

/* ============================================================
 *  Motor control
 * ============================================================ */

static void Motor_Disarm(void)
{
    Throttle_Reset(&throttle);
    abs_motor_armed = 0U;
    abs_motor_target_pwm = 0U;
    abs_motor_control_adc = 0U;
    abs_motor_phase = 0U;
    neutral_tracking = 0U;
    neutral_start_tick = 0U;
    drive_direction_valid = 0U;
    ramp_remainder = 0U;
    motor_no_response_cnt = 0U;
    motor_no_response_cnt2 = 0U;
    Motor_Stop();
}

static uint16_t Motor_RampToward(uint16_t actual, uint16_t target, uint32_t elapsed)
{
    uint32_t rate =
        (target >= actual) ? ABS_PWM_RISE_PERCENT_PER_SEC : ABS_PWM_FALL_PERCENT_PER_SEC;
    uint32_t budget =
        ramp_remainder + (uint32_t)Rte_Call_AbsS_Motor_GetPwmPeriod() * rate * elapsed;
    uint32_t step = budget / 100000U;
    ramp_remainder = budget % 100000U;
    if (target > actual)
    {
        uint32_t difference = (uint32_t)target - actual;
        return (uint16_t)(actual + ((step < difference) ? step : difference));
    }
    if (target < actual)
    {
        uint32_t difference = (uint32_t)actual - target;
        return (uint16_t)(actual - ((step < difference) ? step : difference));
    }
    ramp_remainder = 0U;
    return actual;
}

static void Motor_WriteRunningPwm(uint16_t pwm)
{
    pwm_motor1 = pwm;
#if PHYSICAL_MOTOR_COUNT == 2
    pwm_motor2 = pwm;
#else
    pwm_motor2 = 0U;
#endif
    if (drive_direction == 0U)
    {
        Motor_Forward(pwm);
    }
    else
    {
        Motor_Reverse(pwm);
    }
}

/* Direct inputs need no relay hold: neutral cuts PWM and brakes with 00.
 * Keep drive_direction_history so a later opposite start still waits for stop. */
static void Motor_Idle(void)
{
    Motor_Stop();
    drive_direction_valid = 0U;
    abs_motor_target_pwm = 0U;
    abs_motor_control_adc = 0U;
    abs_motor_phase = 1U;
    ramp_remainder = 0U;
}

static void Motor_Control_From_MAIN(void)
{
    uint32_t now = Rte_Call_AbsS_OsIf_GetTimeMs();
    uint32_t elapsed = (uint32_t)(now - motor_control_last_tick);
    uint16_t next_pwm;
    uint16_t count1;
    uint16_t count2;

    if (abs_dtc_flags == DTC_INVALID_COMMAND)
    {
        Motor_Stop();
        motor_state = MOTOR_STATE_FAULT;
        motor_control_last_tick = now;
        return;
    }
    if ((abs_dtc_flags != DTC_NONE) || (main_command_seen == 0U))
    {
        Motor_Disarm();
        if (abs_dtc_flags != DTC_NONE)
        {
            motor_state = MOTOR_STATE_FAULT;
        }
        motor_control_last_tick = now;
        return;
    }
    if (main_sw1 != 0U)
    {
        Motor_Disarm();
        motor_state = MOTOR_STATE_BRAKE;
        motor_control_last_tick = now;
        return;
    }
    if (abs_motor_armed == 0U)
    {
        Motor_Stop();
        motor_control_last_tick = now;
        return;
    }
    if (adc_raw_from_main <= ABS_NEUTRAL_ADC_MAX)
    {
        Throttle_Reset(&throttle);
        Motor_Idle();
        motor_control_last_tick = now;
        return;
    }
    if (elapsed < ABS_MOTOR_CONTROL_PERIOD_MS)
    {
        return;
    }
    motor_control_last_tick = now;
    /* Do not credit a delayed task with a large instantaneous PWM step. */
    if (elapsed > ABS_MOTOR_CONTROL_PERIOD_MS)
    {
        elapsed = ABS_MOTOR_CONTROL_PERIOD_MS;
    }
    if (!Throttle_Update(&throttle, adc_raw_from_main, (uint16_t)elapsed)) {
        Motor_Idle();
        return;
    }
    abs_motor_control_adc = Throttle_Filtered(&throttle);
    abs_motor_target_pwm = Map_ADC_To_PWM(abs_motor_control_adc);

    if ((drive_direction_history != 0U) && (main_sw2 != drive_direction) && (abs_motor_phase != 4U) &&
        (abs_motor_phase != 5U))
    {
        abs_motor_phase = 3U;
    }
    if (abs_motor_phase == 3U)
    {
        next_pwm = Motor_RampToward(pwm_motor1, 0U, elapsed);
        if (next_pwm != 0U)
        {
            Motor_WriteRunningPwm(next_pwm);
            return;
        }
        Motor_Stop();
        abs_motor_phase = 4U;
        reverse_wait_tick = now;
        encoder_quiet_tick = now;
        wait_encoder1 = Rte_Call_AbsS_Motor_GetEncoderCount1();
        wait_encoder2 = Rte_Call_AbsS_Motor_GetEncoderCount2();
        return;
    }
    if (abs_motor_phase == 4U)
    {
        count1 = Rte_Call_AbsS_Motor_GetEncoderCount1();
        count2 = Rte_Call_AbsS_Motor_GetEncoderCount2();
        if ((count1 != wait_encoder1) || (count2 != wait_encoder2))
        {
            encoder_quiet_tick = now;
        }
        wait_encoder1 = count1;
        wait_encoder2 = count2;
        Motor_Stop();
        if (((uint32_t)(now - reverse_wait_tick) < ABS_REVERSE_WAIT_MS) ||
            ((uint32_t)(now - encoder_quiet_tick) < ABS_ENCODER_QUIET_MS))
        {
            return;
        }
        drive_direction = main_sw2;
        drive_direction_valid = 1U;
        ramp_remainder = 0U;
        Motor_PrepareDirection(drive_direction);
        direction_setup_tick = now;
        abs_motor_phase = 5U;
        return;
    }
    if (abs_motor_phase == 5U)
    {
        if (main_sw2 != drive_direction)
        {
            /* A changed request must pass through the zero-output wait. */
            Motor_Stop();
            reverse_wait_tick = now;
            encoder_quiet_tick = now;
            wait_encoder1 = Rte_Call_AbsS_Motor_GetEncoderCount1();
            wait_encoder2 = Rte_Call_AbsS_Motor_GetEncoderCount2();
            abs_motor_phase = 4U;
            return;
        }
        if ((uint32_t)(now - direction_setup_tick) < ABS_DIRECTION_SETUP_MS)
        {
            return;
        }
        ramp_remainder = 0U;
        abs_motor_phase = 1U;
        motor_run_start_tick = now;
    }
    if (drive_direction_valid == 0U)
    {
        drive_direction = main_sw2;
        drive_direction_valid = 1U;
        Motor_PrepareDirection(drive_direction);
        direction_setup_tick = now;
        abs_motor_phase = 5U;
        return;
    }
    if (pwm_motor1 == 0U)
    {
        drive_direction = main_sw2;
        drive_direction_valid = 1U;
        motor_run_start_tick = now;
    }
    next_pwm = Motor_RampToward(pwm_motor1, abs_motor_target_pwm, elapsed);
    abs_motor_phase = 2U;
    Motor_WriteRunningPwm(next_pwm);
}

/* ============================================================
 *  Encoder speed calculation
 * ============================================================ */

static void Encoder_Update(void)
{
    uint32_t now;
    uint32_t elapsed_ms;
    int32_t enc1_now;
    int32_t enc2_now;
    int32_t delta1;
    int32_t delta2;
    float speed1_mps;
    float speed2_mps;
    float speed1_cmps;
    float speed2_cmps;

    now = Rte_Call_AbsS_OsIf_GetTimeMs();

    elapsed_ms = (uint32_t)(now - speed_last_tick);
    if (elapsed_ms < SPEED_SAMPLE_TIME_MS)
    {
        return;
    }

    speed_last_tick = now;
    encoder_sample_elapsed_ms = elapsed_ms;

    enc1_now = Rte_Call_AbsS_Motor_GetEncoderCount1();
    enc2_now = Rte_Call_AbsS_Motor_GetEncoderCount2();

    delta1 = enc1_now - enc1_prev;
    delta2 = enc2_now - enc2_prev;

    if (delta1 > 32767L)
    {
        delta1 -= 65536L;
    }
    else if (delta1 < -32768L)
    {
        delta1 += 65536L;
    }

    if (delta2 > 32767L)
    {
        delta2 -= 65536L;
    }
    else if (delta2 < -32768L)
    {
        delta2 += 65536L;
    }

    enc1_prev = enc1_now;
    enc2_prev = enc2_now;
    encoder1_last_delta = delta1;

    if (delta1 < 0L)
    {
        delta1 = -delta1;
    }

    if (delta2 < 0L)
    {
        delta2 = -delta2;
    }

    encoder1_total_counts += (uint32_t)delta1;
    speed1_mps = 0.0f;
    speed2_mps = 0.0f;
#if ABS_ENCODER_CALIBRATED
    {
        const float counts_per_rev = COUNTS_PER_WHEEL_REV;
        const float circumference_mm = WHEEL_CIRCUM_MM;
        if ((counts_per_rev > 0.0f) && (circumference_mm > 0.0f))
        {
            /* mm divided by ms is numerically m/s. */
            speed1_mps = ((float)delta1 * circumference_mm) / (counts_per_rev * (float)elapsed_ms);
#if PHYSICAL_MOTOR_COUNT == 2
            speed2_mps = ((float)delta2 * circumference_mm) / (counts_per_rev * (float)elapsed_ms);
#endif
        }
    }
#endif
    speed1_cmps = speed1_mps * 100.0f;
    speed2_cmps = speed2_mps * 100.0f;

    if (speed1_cmps > 255.0f)
    {
        speed1_cmps = 255.0f;
    }

    if (speed2_cmps > 255.0f)
    {
        speed2_cmps = 255.0f;
    }

    wheel1_speed = (uint8_t)(speed1_cmps + 0.5f);
    wheel2_speed = (uint8_t)(speed2_cmps + 0.5f);

#if ABS_VERBOSE_LOG
    Rte_Call_AbsS_Det_Logf("[ENC] d1=%ld d2=%ld | V1=%u cm/s | V2=%u cm/s\r\n", delta1, delta2,
                           wheel1_speed, wheel2_speed);
#endif
}

/* ============================================================
 *  Safety monitor
 * ============================================================ */

static void ABS_SafetyMonitor(void)
{
    uint32_t now = Rte_Call_AbsS_OsIf_GetTimeMs();
    if ((uint32_t)(now - abs_rx_last_tick) > CAN_RX_TIMEOUT_MS)
    {
        ABS_EnterSafeState(DTC_CAN_TIMEOUT);
    }
#if ABS_MOTOR_OUTPUT_ENABLE
    if ((uint32_t)(now - motor_monitor_last_tick) >= MOTOR_MONITOR_PERIOD_MS)
    {
        uint16_t count1 = Rte_Call_AbsS_Motor_GetEncoderCount1();
        uint16_t count2 = Rte_Call_AbsS_Motor_GetEncoderCount2();
        uint8_t eligible = ((abs_motor_phase == 2U) &&
                            ((uint32_t)(now - motor_run_start_tick) >= ABS_STALL_GRACE_MS) &&
                            ((uint32_t)pwm_motor1 * 100U >=
                             (uint32_t)Rte_Call_AbsS_Motor_GetPwmPeriod() * ABS_STALL_MIN_PERCENT))
                               ? 1U
                               : 0U;
        motor_monitor_last_tick = now;
        if ((eligible != 0U) && (count1 == monitor_encoder1))
        {
            if (motor_no_response_cnt < MOTOR_NO_RESPONSE_LIMIT)
            {
                motor_no_response_cnt++;
            }
        }
        else
        {
            motor_no_response_cnt = 0U;
        }
#if PHYSICAL_MOTOR_COUNT == 2
        if ((eligible != 0U) && (count2 == monitor_encoder2))
        {
            if (motor_no_response_cnt2 < MOTOR_NO_RESPONSE_LIMIT)
            {
                motor_no_response_cnt2++;
            }
        }
        else
        {
            motor_no_response_cnt2 = 0U;
        }
#endif
        monitor_encoder1 = count1;
        monitor_encoder2 = count2;
        if ((motor_no_response_cnt >= MOTOR_NO_RESPONSE_LIMIT) ||
            (motor_no_response_cnt2 >= MOTOR_NO_RESPONSE_LIMIT))
        {
            ABS_EnterSafeState(DTC_MOTOR_NO_RESPONSE);
        }
    }
#else
    (void)motor_monitor_last_tick;
#endif
}

/* ============================================================
 *  CAN transmit functions
 * ============================================================ */

static void Send_Data_To_MAIN(void)
{
    uint8_t data[8];
#if !ABS_VERBOSE_LOG
    static uint32_t last_feedback_log;
#endif

    data[0] = wheel1_speed;
    data[1] = wheel2_speed;
    data[2] = motor_state;
    data[3] = abs_to_main_cnt;
    data[4] = 0U;
    data[5] = 0U;
    data[6] = 0U;
    data[7] = 0U;

    if (Rte_Call_AbsS_Com_SendAbsFeedback(data[0], data[1], data[2], data[3],
                                          (uint8)abs_dtc_flags) == E_OK)
    {
        abs_tx_main_ok++;

#if ABS_VERBOSE_LOG
        Print_ABS_TX(data);
#else
        if ((uint32_t)(Rte_Call_AbsS_OsIf_GetTimeMs() - last_feedback_log) >= 1000U)
        {
            last_feedback_log = Rte_Call_AbsS_OsIf_GetTimeMs();
            Print_ABS_TX(data);
        }
#endif

        abs_to_main_cnt++;
    }
    else
    {
        abs_tx_main_fail++;
    }
}

static void Send_CanDiag(void)
{
    Can_DebugStatusType status;

    if (Rte_Call_AbsS_CanIf_GetDebugStatus(&status) == E_OK)
    {
        (void)Rte_Call_AbsS_Com_SendCanDiagStatus(&status);

        Rte_Call_AbsS_Det_Logf(
            "[CAN DIAG] NODE=ABS ID=0x212 LEC=%u TEC=%u REC=%u EWGF=%u EPVF=%u BOFF=%u",
            status.lec, status.tec, status.rec, status.ewgf, status.epvf, status.boff);
    }
}

/* ============================================================
 *  ABS initialization
 * ============================================================ */

void AbsNodeS_Init(void)
{
    Rte_Call_AbsS_Det_Logf("ABS NODE SAN SANG | RX:0x%03X | TX:0x%03X | DIAG:0x%03X\r\n"
                           "=============================\r\n\r\n",
                           CAN_ID_MAIN_TO_ABS, CAN_ID_ABS_TO_MAIN, CAN_ID_CAN_DIAG_STATUS);

    Peer_Init(&main_peer);
    fault_neutral_tracking = 0U;
    fault_neutral_tick = 0U;
    uart_health_tick = 0U;
    main_command_seen = 0U;
    main_sw1 = 0U;
    main_sw2 = 0U;
    adc_raw_from_main = 0U;
    abs_rx_new_data = 0U;
    main_rx_seq_valid = 0U;
    abs_dtc_flags = DTC_NONE;
    abs_rx_main_count = 0U;
    abs_rx_main_lost = 0U;
    abs_tx_main_ok = 0U;
    abs_tx_main_fail = 0U;
    abs_to_main_cnt = 0U;
    drive_direction = 0U;
    drive_direction_valid = 0U;
    drive_direction_history = 0U;
    Motor_Disarm();

    abs_rx_last_tick = Rte_Call_AbsS_OsIf_GetTimeMs();
    motor_monitor_last_tick = abs_rx_last_tick;
    motor_control_last_tick = abs_rx_last_tick;
    can_tx_last_tick = abs_rx_last_tick;
    can_diag_last_tick = abs_rx_last_tick;
    can_stat_last_tick = abs_rx_last_tick;
    safe_log_last_tick = abs_rx_last_tick;
    encoder_log_last_tick = abs_rx_last_tick;
    status_log_cursor = 0U;
    status_log_profile_pending = 1U;
    abs_last_log_tick = abs_rx_last_tick;
#if ABS_MOTOR_OUTPUT_ENABLE
    monitor_encoder1 = Rte_Call_AbsS_Motor_GetEncoderCount1();
    monitor_encoder2 = Rte_Call_AbsS_Motor_GetEncoderCount2();
#endif
    speed_last_tick = abs_rx_last_tick;
    enc1_prev = (int32_t)Rte_Call_AbsS_Motor_GetEncoderCount1();
    enc2_prev = (int32_t)Rte_Call_AbsS_Motor_GetEncoderCount2();
    encoder1_total_counts = 0U;
    encoder1_last_delta = 0;
    encoder_sample_elapsed_ms = 0U;
    wheel1_speed = 0U;
    wheel2_speed = 0U;
    Rte_Call_AbsS_Det_Logf(
        "[ABS PROFILE] MOTORS=%u MOTOR_OUT=%u CAL=%u\r\n", (unsigned int)PHYSICAL_MOTOR_COUNT,
        (unsigned int)ABS_MOTOR_OUTPUT_ENABLE, (unsigned int)ABS_ENCODER_CALIBRATED);
    Rte_Call_AbsS_Det_Logf(
        "[ABS SAFETY] REV=R2D142 ARM_ADC=%u ARM_MS=%u LIMIT=%u RISE=%u REVERSE_MS=%u\r\n",
        (unsigned int)ABS_NEUTRAL_ADC_MAX, (unsigned int)ABS_ARM_NEUTRAL_MS,
        (unsigned int)ABS_PWM_MAX_PERCENT, (unsigned int)ABS_PWM_RISE_PERCENT_PER_SEC,
        (unsigned int)ABS_REVERSE_WAIT_MS);
    Rte_Call_AbsS_Det_Logf("[ABS IO] MODE=DIRECT IN1=PB0 IN2=PB1 ENA=PA10 SETUP_MS=%u\r\n",
                           (unsigned int)ABS_DIRECTION_SETUP_MS);
    Rte_Call_AbsS_Det_Logf("[ABS CONTROL] REV=R2D142 START=%u STOP=%u CONFIRM_MS=%u NEUTRAL=00 CAP=%u",
                           ABS_THROTTLE_START_ADC, ABS_NEUTRAL_ADC_MAX,
                           ABS_THROTTLE_START_CONFIRM_MS,
                           ABS_PWM_MAX_PERCENT);
    Rte_Call_AbsS_Det_Logf("[ABS PROTOCOL] VERSION=2 DLC=8 CRC=APP SESSION=%u",
                           SystemHealth_GetSession());
}

/* ============================================================
 *  CAN receive processing
 * ============================================================ */

static void AbsNodeS_ProcessMainCommand(const ComIf_MainCommandType *cmd)
{
    uint8_t accepted;
    uint32_t now;
    uint32_t gap;

    if (cmd == NULL_PTR)
    {
        return;
    }

    if ((cmd->adcRaw > ADC_FULL_SCALE) || (cmd->brake > 1U) || (cmd->direction > 1U) ||
        (cmd->dlc != PROTOCOL_DLC))
    {
        ABS_EnterSafeState(DTC_INVALID_COMMAND);
        return;
    }
    accepted =
        Peer_Receive(&main_peer, cmd->sequence, cmd->session, cmd->receivedTick, CAN_RX_TIMEOUT_MS);
    if (accepted == PEER_REJECT || accepted == PEER_DUPLICATE)
        return;
    if (accepted == PEER_RESTART || accepted == PEER_RESYNC)
    {
        Motor_Disarm();
        fault_neutral_tracking = 0U;
    }
    now = Rte_Call_AbsS_OsIf_GetTimeMs();
    gap = (uint32_t)(now - abs_rx_last_tick);
    /* Detect a stale link even if its first new frame precedes the monitor. */
    if ((main_command_seen != 0U) && (gap > CAN_RX_TIMEOUT_MS))
    {
        ABS_EnterSafeState(DTC_CAN_TIMEOUT);
    }
    if (gap > ABS_ARM_MAX_FRAME_GAP_MS)
    {
        neutral_tracking = 0U;
    }

    main_cmd1 = (uint8_t)(cmd->adcRaw & 0xFFU);
    main_cmd2 = (uint8_t)((cmd->adcRaw >> 8U) & 0x0FU);

    main_sw1 = cmd->brake;
    main_sw2 = cmd->direction;

    main_rx_seq = cmd->sequence;

    abs_rx_main_lost = main_peer.gaps;
    main_rx_last_seq = cmd->sequence;
    main_rx_seq_valid = 1U;
    abs_rx_main_count = main_peer.accepted;

    adc_raw_from_main = cmd->adcRaw;
    abs_rx_last_tick = cmd->receivedTick;
    main_command_seen = 1U;
    abs_rx_new_data = 1U;

    abs_dtc_flags &= ~DTC_CAN_TIMEOUT;
    /* Main holds brake while ABS reports a fault. Recover the protocol DTC
     * at neutral even with brake held, without granting motor permission. */
    if ((abs_dtc_flags & DTC_INVALID_COMMAND) != 0U)
    {
        if (adc_raw_from_main <= ABS_NEUTRAL_ADC_MAX && gap <= ABS_ARM_MAX_FRAME_GAP_MS &&
            Peer_Healthy(&main_peer, now, CAN_RX_TIMEOUT_MS))
        {
            if (!fault_neutral_tracking)
            {
                fault_neutral_tracking = 1U;
                fault_neutral_tick = now;
            }
            else if ((uint32_t)(now - fault_neutral_tick) >= ABS_ARM_NEUTRAL_MS)
            {
                abs_dtc_flags &= ~DTC_INVALID_COMMAND;
                fault_neutral_tracking = 0U;
            }
        }
        else
            fault_neutral_tracking = 0U;
    }
    else
        fault_neutral_tracking = 0U;
    if (((abs_dtc_flags & ~DTC_INVALID_COMMAND) != DTC_NONE) || (main_sw1 != 0U))
    {
        Motor_Disarm();
        return;
    }
#if ABS_ENCODER_CALIBRATED
    if (abs_motor_armed == 0U)
    {
        if (adc_raw_from_main <= ABS_NEUTRAL_ADC_MAX)
        {
            if (neutral_tracking == 0U)
            {
                neutral_start_tick = now;
                neutral_tracking = 1U;
            }
            else if ((uint32_t)(now - neutral_start_tick) >= ABS_ARM_NEUTRAL_MS)
            {
                abs_dtc_flags &= ~DTC_INVALID_COMMAND;
                abs_motor_armed = 1U;
                abs_motor_phase = 1U;
            }
        }
        else
        {
            neutral_tracking = 0U;
        }
    }
#endif
}

void AbsNodeS_CanRxIndication(uint32_t id, const uint8_t *data, uint8_t dlc)
{
    if (id == CAN_ID_MAIN_TO_ABS)
        ComIf_RxIndication(PDUR_PDU_MAIN_TO_ABS, data, dlc);
}

/* ============================================================
 *  ABS cyclic task
 * ============================================================ */

/* Service one aggregate category per call. UART TX uses IRQ.
 * TX feedback and CAN diagnostic snapshots have their own bounded periods.
 * Round-robin selection staggers RXD/SAFE/ENC/HEALTH categories. */
static void AbsNodeS_LogStep(uint32_t now)
{
    uint8_t checked;
    if (status_log_profile_pending != 0U)
    {
        status_log_profile_pending = 0U;
        Rte_Call_AbsS_Det_Logf("[ABS LOG] REV=STAGGER_R2 SAFE_MS=%u UART=TX_IRQ\r\n",
                               (unsigned int)ABS_SAFE_LOG_PERIOD_MS);
        return;
    }
    for (checked = 0U; checked < 4U; checked++)
    {
        uint8_t selected = status_log_cursor;
        status_log_cursor = (uint8_t)((status_log_cursor + 1U) % 4U);
        if ((selected == 0U) && ((uint32_t)(now - can_stat_last_tick) >= CAN_STAT_PERIOD_MS))
        {
            can_stat_last_tick = now;
            Print_ABS_STAT();
            return;
        }
        if ((selected == 1U) && ((uint32_t)(now - safe_log_last_tick) >= ABS_SAFE_LOG_PERIOD_MS))
        {
            safe_log_last_tick = now;
            Rte_Call_AbsS_Det_Logf(
                "[ABS SAFE] T=%lu ARM=%u PHASE=%u ADC=%u CTRL=%u TARGET=%u PWM=%u BRK=%u DIR=%u "
                "DRIVE=%u OUT=%u DTC=0x%08lX\r\n",
                (unsigned long)now, (unsigned int)abs_motor_armed, (unsigned int)abs_motor_phase,
                (unsigned int)adc_raw_from_main, (unsigned int)abs_motor_control_adc,
                (unsigned int)abs_motor_target_pwm, (unsigned int)pwm_motor1,
                (unsigned int)main_sw1, (unsigned int)main_sw2, (unsigned int)drive_direction,
                (unsigned int)ABS_MOTOR_OUTPUT_ENABLE, (unsigned long)abs_dtc_flags);
            /* REQ_PM is commanded duty in per-mille. PINS is the cached
             * direct GPIO pair (1=10, 2=01, 0=00), not a voltage measurement. */
            Rte_Call_AbsS_Det_Logf(
                "[DRIVE] ADC=%u FILT=%u ACT=%u REQ_PM=%u CAP=%u OUT=%u PINS=%u DCH=%lu ARM=%u BRK=%u DIR=%u DTC=%lu V1=%u",
                (unsigned int)adc_raw_from_main, (unsigned int)Throttle_Filtered(&throttle),
                (unsigned int)throttle.active,
                (unsigned int)(((uint32_t)pwm_motor1 * 1000U) /
                               ((uint32_t)Rte_Call_AbsS_Motor_GetPwmPeriod() + 1U)),
                (unsigned int)ABS_PWM_MAX_PERCENT, (unsigned int)ABS_MOTOR_OUTPUT_ENABLE,
                (unsigned int)Rte_Call_AbsS_Motor_GetDirectionState(),
                (unsigned long)Rte_Call_AbsS_Motor_GetDirectionChanges(),
                (unsigned int)abs_motor_armed, (unsigned int)main_sw1,
                (unsigned int)main_sw2, (unsigned long)abs_dtc_flags, (unsigned int)wheel1_speed);
            return;
        }
#if ABS_ENCODER_DIAGNOSTICS
        if ((selected == 2U) && ((uint32_t)(now - encoder_log_last_tick) >= CAN_STAT_PERIOD_MS))
        {
            encoder_log_last_tick = now;
            Rte_Call_AbsS_Det_Logf("[ENC CAL] C1=%u N1=%lu D1=%ld DT=%lu V1=%u V2=%u CAL=%u\r\n",
                                   (unsigned int)Rte_Call_AbsS_Motor_GetEncoderCount1(),
                                   (unsigned long)encoder1_total_counts, (long)encoder1_last_delta,
                                   (unsigned long)encoder_sample_elapsed_ms,
                                   (unsigned int)wheel1_speed, (unsigned int)wheel2_speed,
                                   (unsigned int)ABS_ENCODER_CALIBRATED);
            return;
        }
#endif
        if (selected == 3U && (uint32)(now - uart_health_tick) >= 1000U)
        {
            Uart_Stats u;
            Uart_GetStats(&u);
            uart_health_tick = now;
            Rte_Call_AbsS_Det_Logf(
                "[ABS HEALTH] AGE=%lu RESTART=%lu DUP=%lu INVALID=%lu DROP=%lu LOOP=%lu",
                (unsigned long)Peer_Age(&main_peer, now), (unsigned long)main_peer.restarts,
                (unsigned long)main_peer.duplicates, (unsigned long)main_peer.invalid,
                (unsigned long)u.droppedRecords, (unsigned long)SystemHealth_GetCycleMaxMs());
            return;
        }
    }
}

void AbsNodeS_MainFunction(void)
{
    ComIf_MainCommandType cmd;
    uint32_t now;

    if (ComIf_TakeRxErrors())
    {
        Peer_Invalidate(&main_peer);
        fault_neutral_tracking = 0U;
        ABS_EnterSafeState(DTC_INVALID_COMMAND);
    }
    if (Rte_Read_AbsS_MainCommand(&cmd) == E_OK)
    {
        AbsNodeS_ProcessMainCommand(&cmd);
    }

    if (abs_rx_new_data != 0U)
    {
        abs_rx_new_data = 0U;

        now = Rte_Call_AbsS_OsIf_GetTimeMs();
        abs_log_due = ((abs_rx_main_count == 1U) ||
                       ((uint32_t)(now - abs_last_log_tick) >= ABS_LOG_PERIOD_MS))
                          ? 1U
                          : 0U;
        if (abs_log_due != 0U)
        {
            abs_last_log_tick = now;
#if ABS_VERBOSE_LOG
            Print_MAIN_RX();
#endif
        }
    }

    Encoder_Update();
    ABS_SafetyMonitor();
    Motor_Control_From_MAIN();

    now = Rte_Call_AbsS_OsIf_GetTimeMs();

    if ((now - can_tx_last_tick) >= CAN_TX_PERIOD_MS)
    {
        can_tx_last_tick = now;
        Send_Data_To_MAIN();
    }

    if ((now - can_diag_last_tick) >= CAN_DIAG_PERIOD_MS)
    {
        can_diag_last_tick = now;
        Send_CanDiag();
    }

    AbsNodeS_LogStep(now);

    Rte_Call_AbsS_OsIf_DelayMs(5U);
}
