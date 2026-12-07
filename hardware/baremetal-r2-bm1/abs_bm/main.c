/*
 * ABS ECU - bare-metal baseline (superloop, no RTE/COM/PduR/CanIf).
 *
 * Behaviour matches abs_autosar_f103c8_can_r1 (R2D142, build profile "run"):
 *   - receives 0x121 from MAIN (CRC/counter/session/freshness)
 *   - neutral-arm 500 ms, start confirm 60 ms, ramp 20 %/s up, 40 %/s down,
 *     cap 80 %, reverse = ramp down + 500 ms wait + encoder quiet 200 ms
 *   - DTC: bit0 CAN timeout (>300 ms), bit1 motor no response (latched),
 *     bit2 invalid command (cleared after 500 ms neutral)
 *   - feedback 0x122 every 100 ms, CAN diagnostic 0x212 every 500 ms
 */
#include <stdint.h>
#include "bm_reg.h"
#include "bm_sys.h"
#include "bm_uart.h"
#include "bm_can.h"
#include "bm_proto.h"
#include "abs_motor.h"

#define FW_REV "R2D142-BM1"

/* ---- configuration (same values as R2D142 profile "run") ---- */
#define NEUTRAL_ADC_MAX 80U
#define ARM_NEUTRAL_MS 500U
#define ARM_MAX_FRAME_GAP_MS 100U
#define CONTROL_PERIOD_MS 20U
#define PWM_MAX_PERCENT 80U
#define START_ADC 160U
#define START_CONFIRM_MS 60U
#define RISE_PERCENT_PER_S 20U
#define FALL_PERCENT_PER_S 40U
#define REVERSE_WAIT_MS 500U
#define DIRECTION_SETUP_MS 5U
#define ENCODER_QUIET_MS 200U
#define STALL_GRACE_MS 1500U
#define STALL_MIN_PERCENT 35U
#define NO_RESPONSE_LIMIT 5U
#define SAFE_LOG_PERIOD_MS 200U
#define SPEED_SAMPLE_MS 100U
#define TX_PERIOD_MS 100U
#define DIAG_PERIOD_MS 500U
#define STAT_PERIOD_MS 1000U
#define RX_TIMEOUT_MS 300U
#define MONITOR_PERIOD_MS 100U
#define ADC_FULL_SCALE 4095U
#define COUNTS_PER_REV 1976.15f
#define WHEEL_DIAMETER_MM 67.0f

#define STATE_STOP 0U
#define STATE_FORWARD 1U
#define STATE_REVERSE 2U
#define STATE_BRAKE 3U
#define STATE_FAULT 4U

#define DTC_CAN_TIMEOUT 0x1UL
#define DTC_NO_RESPONSE 0x2UL
#define DTC_INVALID_CMD 0x4UL

/* phase: 0 disarmed, 1 ready, 2 running, 3 ramp-down, 4 direction wait, 5 direction setup */

/* ---------------- frame handed over by the CAN RX interrupt ---------------- */
static volatile uint8_t rx_d[8];
static volatile uint32_t rx_tick;
static volatile uint8_t rx_pending;
static volatile uint8_t rx_error;
static volatile uint32_t rx_received, rx_consumed, rx_overwritten;

void can_on_rx(uint16_t id, const uint8_t data[8], uint8_t dlc)
{
    if (id != ID_MAIN_TO_ABS)
    {
        return;
    }
    if (!frame_valid(id, data, dlc) || (data[1] > 15U) || (data[2] > 1U) || (data[3] > 1U))
    {
        rx_error = 1U;
        return;
    }
    rx_received++;
    if (rx_pending)
    {
        rx_overwritten++;
    }
    for (uint32_t i = 0U; i < 8U; i++)
    {
        rx_d[i] = data[i];
    }
    rx_tick = millis();
    rx_pending = 1U;
}

/* ---------------- throttle filter ---------------- */
typedef struct
{
    uint32_t q8;
    uint16_t start_ms;
    uint8_t init, active;
} throttle_t;

static throttle_t thr;

static void throttle_reset(void)
{
    thr.q8 = 0U;
    thr.start_ms = 0U;
    thr.init = 0U;
    thr.active = 0U;
}

static uint16_t throttle_filtered(void)
{
    return (uint16_t)(thr.q8 >> 8);
}

static uint8_t throttle_update(uint16_t raw, uint16_t elapsed)
{
    uint32_t target;
    if (raw > 4095U)
        raw = 4095U;
    if (raw <= NEUTRAL_ADC_MAX)
    {
        throttle_reset();
        return 0U;
    }
    target = (uint32_t)raw << 8;
    if (!thr.init)
    {
        thr.q8 = target;
        thr.init = 1U;
    }
    else if (target >= thr.q8)
    {
        thr.q8 += (target - thr.q8) / 4U;
    }
    else
    {
        thr.q8 -= (thr.q8 - target) / 4U;
    }
    if (!thr.active)
    {
        if ((raw >= START_ADC) && (throttle_filtered() >= START_ADC))
        {
            if (elapsed > CONTROL_PERIOD_MS)
                elapsed = CONTROL_PERIOD_MS;
            thr.start_ms = (uint16_t)(thr.start_ms + elapsed);
            if (thr.start_ms >= START_CONFIRM_MS)
                thr.active = 1U;
        }
        else
        {
            thr.start_ms = 0U;
        }
    }
    return thr.active;
}

/* ---------------- application state ---------------- */
static peer_t main_peer;
static uint8_t cmd_brake, cmd_dir, cmd_seq;
static uint16_t cmd_adc;
static uint8_t cmd_seen, new_cmd_logged;
static uint32_t last_rx_tick;
static uint32_t dtc;

static uint8_t motor_state;
static uint8_t armed, phase;
static uint16_t pwm, target_pwm, control_adc;
static uint8_t drive_dir, drive_dir_valid, drive_dir_history;
static uint8_t neutral_tracking, fault_neutral_tracking;
static uint32_t neutral_tick, fault_neutral_tick;
static uint32_t control_tick, reverse_wait_tick, dir_setup_tick, quiet_tick, run_start_tick;
static uint32_t ramp_rem;
static uint16_t wait_enc, monitor_enc;
static uint8_t no_resp_cnt;

static int32_t enc_prev;
static uint32_t enc_total;
static int32_t enc_last_delta;
static uint32_t enc_dt;
static uint8_t wheel_speed;

static uint8_t fb_seq;
static uint32_t tx_ok, tx_fail;
static uint32_t speed_tick, tx_tick, diag_tick, stat_tick, safe_tick, enc_log_tick, health_tick;
static uint32_t monitor_tick, fb_log_tick;
static uint8_t log_cursor, log_profile_pending;

void sys_force_safe_outputs(void)
{
    RCC->APB2ENR |= (1UL << 2) | (1UL << 3);
    GPIOB->BSRR = 3UL << 16;
    GPIOB->CRL = (GPIOB->CRL & ~0xFFUL) | 0x22UL;
    GPIOA->BRR = (1UL << 8) | (1UL << 9) | (1UL << 10);
    GPIOA->CRH = (GPIOA->CRH & ~0xFFFUL) | 0x222UL;
}

static void motor_stop(void)
{
    motor_set_pwm(0U);
    motor_set_dir(0U, 0U);
    pwm = 0U;
    motor_state = STATE_STOP;
}

static void motor_disarm(void)
{
    throttle_reset();
    armed = 0U;
    target_pwm = 0U;
    control_adc = 0U;
    phase = 0U;
    neutral_tracking = 0U;
    neutral_tick = 0U;
    drive_dir_valid = 0U;
    ramp_rem = 0U;
    no_resp_cnt = 0U;
    motor_stop();
}

static void enter_safe_state(uint32_t code)
{
    dtc |= code;
    motor_disarm();
    motor_state = STATE_FAULT;
}

static void motor_prepare_direction(uint8_t dir)
{
    drive_dir_history = 1U;
    motor_set_pwm(0U);
    pwm = 0U;
    if (dir == 0U)
        motor_set_dir(1U, 0U);
    else
        motor_set_dir(0U, 1U);
    motor_state = STATE_STOP;
}

static void motor_write_running(uint16_t value)
{
    pwm = value;
    if (drive_dir == 0U)
    {
        motor_set_dir(1U, 0U);
        motor_set_pwm(value);
        motor_state = STATE_FORWARD;
    }
    else
    {
        motor_set_dir(0U, 1U);
        motor_set_pwm(value);
        motor_state = STATE_REVERSE;
    }
}

static void motor_idle(void)
{
    motor_stop();
    drive_dir_valid = 0U;
    target_pwm = 0U;
    control_adc = 0U;
    phase = 1U;
    ramp_rem = 0U;
}

static uint16_t map_adc_to_pwm(uint16_t adc)
{
    uint32_t max = ((uint32_t)PWM_ARR * PWM_MAX_PERCENT) / 100U;
    uint32_t ccr;
    if (adc <= NEUTRAL_ADC_MAX)
        return 0U;
    ccr = ((uint32_t)(adc - NEUTRAL_ADC_MAX) * max) / (ADC_FULL_SCALE - NEUTRAL_ADC_MAX);
    return (uint16_t)((ccr > max) ? max : ccr);
}

static uint16_t ramp_toward(uint16_t actual, uint16_t target, uint32_t elapsed)
{
    uint32_t rate = (target >= actual) ? RISE_PERCENT_PER_S : FALL_PERCENT_PER_S;
    uint32_t budget = ramp_rem + (uint32_t)PWM_ARR * rate * elapsed;
    uint32_t step = budget / 100000U;
    ramp_rem = budget % 100000U;
    if (target > actual)
    {
        uint32_t diff = (uint32_t)target - actual;
        return (uint16_t)(actual + ((step < diff) ? step : diff));
    }
    if (target < actual)
    {
        uint32_t diff = (uint32_t)actual - target;
        return (uint16_t)(actual - ((step < diff) ? step : diff));
    }
    ramp_rem = 0U;
    return actual;
}

static void motor_control(void)
{
    uint32_t now = millis();
    uint32_t elapsed = (uint32_t)(now - control_tick);
    uint16_t next;

    if (dtc == DTC_INVALID_CMD)
    {
        motor_stop();
        motor_state = STATE_FAULT;
        control_tick = now;
        return;
    }
    if ((dtc != 0U) || !cmd_seen)
    {
        motor_disarm();
        if (dtc != 0U)
            motor_state = STATE_FAULT;
        control_tick = now;
        return;
    }
    if (cmd_brake)
    {
        motor_disarm();
        motor_state = STATE_BRAKE;
        control_tick = now;
        return;
    }
    if (!armed)
    {
        motor_stop();
        control_tick = now;
        return;
    }
    if (cmd_adc <= NEUTRAL_ADC_MAX)
    {
        throttle_reset();
        motor_idle();
        control_tick = now;
        return;
    }
    if (elapsed < CONTROL_PERIOD_MS)
        return;
    control_tick = now;
    if (elapsed > CONTROL_PERIOD_MS)
        elapsed = CONTROL_PERIOD_MS; /* no large step after a late cycle */
    if (!throttle_update(cmd_adc, (uint16_t)elapsed))
    {
        motor_idle();
        return;
    }
    control_adc = throttle_filtered();
    target_pwm = map_adc_to_pwm(control_adc);

    if (drive_dir_history && (cmd_dir != drive_dir) && (phase != 4U) && (phase != 5U))
        phase = 3U;
    if (phase == 3U)
    {
        next = ramp_toward(pwm, 0U, elapsed);
        if (next != 0U)
        {
            motor_write_running(next);
            return;
        }
        motor_stop();
        phase = 4U;
        reverse_wait_tick = now;
        quiet_tick = now;
        wait_enc = encoder_count();
        return;
    }
    if (phase == 4U)
    {
        uint16_t c = encoder_count();
        if (c != wait_enc)
            quiet_tick = now;
        wait_enc = c;
        motor_stop();
        if (((uint32_t)(now - reverse_wait_tick) < REVERSE_WAIT_MS) ||
            ((uint32_t)(now - quiet_tick) < ENCODER_QUIET_MS))
            return;
        drive_dir = cmd_dir;
        drive_dir_valid = 1U;
        ramp_rem = 0U;
        motor_prepare_direction(drive_dir);
        dir_setup_tick = now;
        phase = 5U;
        return;
    }
    if (phase == 5U)
    {
        if (cmd_dir != drive_dir)
        {
            motor_stop();
            reverse_wait_tick = now;
            quiet_tick = now;
            wait_enc = encoder_count();
            phase = 4U;
            return;
        }
        if ((uint32_t)(now - dir_setup_tick) < DIRECTION_SETUP_MS)
            return;
        ramp_rem = 0U;
        phase = 1U;
        run_start_tick = now;
    }
    if (!drive_dir_valid)
    {
        drive_dir = cmd_dir;
        drive_dir_valid = 1U;
        motor_prepare_direction(drive_dir);
        dir_setup_tick = now;
        phase = 5U;
        return;
    }
    if (pwm == 0U)
    {
        drive_dir = cmd_dir;
        drive_dir_valid = 1U;
        run_start_tick = now;
    }
    next = ramp_toward(pwm, target_pwm, elapsed);
    phase = 2U;
    motor_write_running(next);
}

static void encoder_update(void)
{
    uint32_t now = millis();
    uint32_t dt = (uint32_t)(now - speed_tick);
    int32_t c;
    int32_t delta;
    float cmps;

    if (dt < SPEED_SAMPLE_MS)
        return;
    speed_tick = now;
    enc_dt = dt;
    c = (int32_t)encoder_count();
    delta = c - enc_prev;
    if (delta > 32767L)
        delta -= 65536L;
    else if (delta < -32768L)
        delta += 65536L;
    enc_prev = c;
    enc_last_delta = delta;
    if (delta < 0L)
        delta = -delta;
    enc_total += (uint32_t)delta;
    /* mm per ms is numerically m/s; x100 -> cm/s */
    cmps = (((float)delta * (3.1415926f * WHEEL_DIAMETER_MM)) / (COUNTS_PER_REV * (float)dt)) *
           100.0f;
    if (cmps > 255.0f)
        cmps = 255.0f;
    wheel_speed = (uint8_t)(cmps + 0.5f);
}

static void safety_monitor(void)
{
    uint32_t now = millis();
    if ((uint32_t)(now - last_rx_tick) > RX_TIMEOUT_MS)
        enter_safe_state(DTC_CAN_TIMEOUT);
    if ((uint32_t)(now - monitor_tick) >= MONITOR_PERIOD_MS)
    {
        uint16_t c = encoder_count();
        uint8_t eligible = (phase == 2U) && ((uint32_t)(now - run_start_tick) >= STALL_GRACE_MS) &&
                           ((uint32_t)pwm * 100U >= (uint32_t)PWM_ARR * STALL_MIN_PERCENT);
        monitor_tick = now;
        if (eligible && (c == monitor_enc))
        {
            if (no_resp_cnt < NO_RESPONSE_LIMIT)
                no_resp_cnt++;
        }
        else
        {
            no_resp_cnt = 0U;
        }
        monitor_enc = c;
        if (no_resp_cnt >= NO_RESPONSE_LIMIT)
            enter_safe_state(DTC_NO_RESPONSE);
    }
}

static void process_command(const uint8_t d[8], uint32_t ingress)
{
    uint8_t r;
    uint32_t now;
    uint32_t gap;
    uint16_t adc = (uint16_t)((uint16_t)d[0] | (((uint16_t)d[1] & 0x0FU) << 8));

    r = peer_receive(&main_peer, d[4], d[5], ingress, RX_TIMEOUT_MS);
    if ((r == PEER_REJECT) || (r == PEER_DUPLICATE))
        return;
    if ((r == PEER_RESTART) || (r == PEER_RESYNC))
    {
        motor_disarm();
        fault_neutral_tracking = 0U;
    }
    now = millis();
    gap = (uint32_t)(now - last_rx_tick);
    if (cmd_seen && (gap > RX_TIMEOUT_MS))
        enter_safe_state(DTC_CAN_TIMEOUT);
    if (gap > ARM_MAX_FRAME_GAP_MS)
        neutral_tracking = 0U;

    cmd_brake = d[2];
    cmd_dir = d[3];
    cmd_seq = d[4];
    cmd_adc = adc;
    last_rx_tick = ingress;
    cmd_seen = 1U;
    new_cmd_logged = 1U;

    dtc &= ~DTC_CAN_TIMEOUT;
    /* protocol DTC recovers after 500 ms neutral even with brake held */
    if ((dtc & DTC_INVALID_CMD) != 0U)
    {
        if ((cmd_adc <= NEUTRAL_ADC_MAX) && (gap <= ARM_MAX_FRAME_GAP_MS) &&
            peer_healthy(&main_peer, now, RX_TIMEOUT_MS))
        {
            if (!fault_neutral_tracking)
            {
                fault_neutral_tracking = 1U;
                fault_neutral_tick = now;
            }
            else if ((uint32_t)(now - fault_neutral_tick) >= ARM_NEUTRAL_MS)
            {
                dtc &= ~DTC_INVALID_CMD;
                fault_neutral_tracking = 0U;
            }
        }
        else
        {
            fault_neutral_tracking = 0U;
        }
    }
    else
    {
        fault_neutral_tracking = 0U;
    }
    if (((dtc & ~DTC_INVALID_CMD) != 0U) || cmd_brake)
    {
        motor_disarm();
        return;
    }
    if (!armed)
    {
        if (cmd_adc <= NEUTRAL_ADC_MAX)
        {
            if (!neutral_tracking)
            {
                neutral_tick = now;
                neutral_tracking = 1U;
            }
            else if ((uint32_t)(now - neutral_tick) >= ARM_NEUTRAL_MS)
            {
                dtc &= ~DTC_INVALID_CMD;
                armed = 1U;
                phase = 1U;
            }
        }
        else
        {
            neutral_tracking = 0U;
        }
    }
}

static void poll_rx(void)
{
    uint8_t d[8];
    uint32_t ingress = 0U;
    uint8_t got = 0U;
    uint8_t err;

    __asm volatile("cpsid i" ::: "memory");
    err = rx_error;
    rx_error = 0U;
    if (rx_pending)
    {
        for (uint32_t i = 0U; i < 8U; i++)
            d[i] = rx_d[i];
        ingress = rx_tick;
        rx_pending = 0U;
        rx_consumed++;
        got = 1U;
    }
    __asm volatile("cpsie i" ::: "memory");

    if (err)
    {
        peer_invalidate(&main_peer);
        fault_neutral_tracking = 0U;
        enter_safe_state(DTC_INVALID_CMD);
    }
    if (got)
        process_command(d, ingress);
}

/* 0x122: B0 speed1, B1 speed2, B2 state, B3 seq, B4 DTC, B5 session, B6 ver, B7 CRC */
static void send_feedback(void)
{
    uint8_t d[8] = {wheel_speed, 0U, motor_state, fb_seq, (uint8_t)dtc, 0U, 0U, 0U};
    frame_seal(ID_ABS_TO_MAIN, d, sys_session());
    if (can_send(ID_ABS_TO_MAIN, d) == 0)
    {
        tx_ok++;
        if ((uint32_t)(millis() - fb_log_tick) >= 1000U)
        {
            fb_log_tick = millis();
            log_printf("[ABS TX MAIN] ID=0x122 DLC=8 W1=%u W2=%u STATE=%u SEQ=%u TX_ENQUEUE=%lu "
                       "TX_FAIL=%lu RAW=%02X %02X %02X %02X %02X %02X %02X %02X",
                       d[0], d[1], d[2], d[3], (unsigned long)tx_ok, (unsigned long)tx_fail, d[0],
                       d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
        }
        fb_seq++;
    }
    else
    {
        tx_fail++;
    }
}

static void send_diag(void)
{
    can_status_t s;
    uint8_t d[8];
    can_get_status(&s);
    d[0] = s.lec;
    d[1] = s.tec;
    d[2] = s.rec;
    d[3] = s.ewgf;
    d[4] = s.epvf;
    d[5] = s.boff;
    d[6] = s.state;
    d[7] = s.mode;
    (void)can_send(ID_DIAG_ABS, d);
    log_printf("[CAN DIAG] NODE=ABS ID=0x212 LEC=%u TEC=%u REC=%u EWGF=%u EPVF=%u BOFF=%u", s.lec,
               s.tec, s.rec, s.ewgf, s.epvf, s.boff);
}

/* One log category per call, round robin (RXD / SAFE+DRIVE / ENC / HEALTH). */
static void log_step(uint32_t now)
{
    if (log_profile_pending)
    {
        log_profile_pending = 0U;
        log_printf("[ABS LOG] REV=STAGGER_R2 SAFE_MS=%u UART=TX_IRQ", SAFE_LOG_PERIOD_MS);
        return;
    }
    for (uint8_t k = 0U; k < 4U; k++)
    {
        uint8_t sel = log_cursor;
        log_cursor = (uint8_t)((log_cursor + 1U) % 4U);
        if ((sel == 0U) && ((uint32_t)(now - stat_tick) >= STAT_PERIOD_MS))
        {
            can_counters_t c;
            stat_tick = now;
            can_get_counters(&c);
            log_printf("[ABS RXD] HW=%lu IN=%lu OUT=%lu OVW=%lu FIFO=%lu REJ=%lu P=%u LOST=%lu "
                       "ID=0x121 DLC=8 ADC=%u BRAKE=%u DIR=%u SEQ=%u",
                       (unsigned long)c.rx_frames, (unsigned long)rx_received,
                       (unsigned long)rx_consumed, (unsigned long)rx_overwritten,
                       (unsigned long)c.rx_overflow, (unsigned long)c.rx_rejected,
                       (unsigned int)rx_pending, (unsigned long)main_peer.gaps, cmd_adc,
                       cmd_brake, cmd_dir, cmd_seq);
            return;
        }
        if ((sel == 1U) && ((uint32_t)(now - safe_tick) >= SAFE_LOG_PERIOD_MS))
        {
            safe_tick = now;
            log_printf("[ABS SAFE] T=%lu ARM=%u PHASE=%u ADC=%u CTRL=%u TARGET=%u PWM=%u BRK=%u "
                       "DIR=%u DRIVE=%u OUT=1 DTC=0x%08lX",
                       (unsigned long)now, armed, phase, cmd_adc, control_adc, target_pwm, pwm,
                       cmd_brake, cmd_dir, drive_dir, (unsigned long)dtc);
            log_printf("[DRIVE] ADC=%u FILT=%u ACT=%u REQ_PM=%u CAP=%u OUT=1 PINS=%u DCH=%lu ARM=%u "
                       "BRK=%u DIR=%u DTC=%lu V1=%u",
                       cmd_adc, throttle_filtered(), thr.active,
                       (unsigned int)(((uint32_t)pwm * 1000U) / ((uint32_t)PWM_ARR + 1U)),
                       PWM_MAX_PERCENT, motor_dir_state(), (unsigned long)motor_dir_changes(),
                       armed, cmd_brake, cmd_dir, (unsigned long)dtc, wheel_speed);
            return;
        }
        if ((sel == 2U) && ((uint32_t)(now - enc_log_tick) >= STAT_PERIOD_MS))
        {
            enc_log_tick = now;
            log_printf("[ENC CAL] C1=%u N1=%lu D1=%ld DT=%lu V1=%u V2=0 CAL=1", encoder_count(),
                       (unsigned long)enc_total, (long)enc_last_delta, (unsigned long)enc_dt,
                       wheel_speed);
            return;
        }
        if ((sel == 3U) && ((uint32_t)(now - health_tick) >= 1000U))
        {
            health_tick = now;
            log_printf("[ABS HEALTH] AGE=%lu RESTART=%lu DUP=%lu INVALID=%lu DROP=%lu LOOP=%lu",
                       (unsigned long)peer_age(&main_peer, now), (unsigned long)main_peer.restarts,
                       (unsigned long)main_peer.duplicates, (unsigned long)main_peer.invalid,
                       (unsigned long)uart_dropped_records(), (unsigned long)sys_loop_max_ms());
            return;
        }
    }
}

static void abs_task(void)
{
    uint32_t now;

    poll_rx();
    if (new_cmd_logged)
        new_cmd_logged = 0U; /* routine RX text muted, as in profile "run" */
    encoder_update();
    safety_monitor();
    motor_control();

    now = millis();
    if ((uint32_t)(now - tx_tick) >= TX_PERIOD_MS)
    {
        tx_tick = now;
        send_feedback();
    }
    if ((uint32_t)(now - diag_tick) >= DIAG_PERIOD_MS)
    {
        diag_tick = now;
        send_diag();
    }
    log_step(now);
    delay_ms(5U);
}

static void abs_init(void)
{
    uint32_t now;
    peer_init(&main_peer);
    dtc = 0U;
    drive_dir = 0U;
    drive_dir_valid = 0U;
    drive_dir_history = 0U;
    motor_disarm();
    now = millis();
    last_rx_tick = now;
    monitor_tick = now;
    control_tick = now;
    tx_tick = now;
    diag_tick = now;
    stat_tick = now;
    safe_tick = now;
    enc_log_tick = now;
    speed_tick = now;
    log_cursor = 0U;
    log_profile_pending = 1U;
    monitor_enc = encoder_count();
    enc_prev = (int32_t)encoder_count();
    log_printf("[ABS PROFILE] MOTORS=1 MOTOR_OUT=1 CAL=1");
    log_printf("[ABS SAFETY] REV=R2D142 ARM_ADC=%u ARM_MS=%u LIMIT=%u RISE=%u REVERSE_MS=%u",
               NEUTRAL_ADC_MAX, ARM_NEUTRAL_MS, PWM_MAX_PERCENT, RISE_PERCENT_PER_S,
               REVERSE_WAIT_MS);
    log_printf("[ABS IO] MODE=DIRECT IN1=PB0 IN2=PB1 ENA=PA10 SETUP_MS=%u", DIRECTION_SETUP_MS);
    log_printf("[ABS CONTROL] REV=R2D142 START=%u STOP=%u CONFIRM_MS=%u NEUTRAL=00 CAP=%u",
               START_ADC, NEUTRAL_ADC_MAX, START_CONFIRM_MS, PWM_MAX_PERCENT);
    log_printf("[ABS PROTOCOL] VERSION=2 DLC=8 CRC=APP SESSION=%u", sys_session());
}

int main(void)
{
    sys_init_clock();
    sys_init_tick();
    uart_init();
    motor_io_init();
    int can_ok = can_init(ID_MAIN_TO_ABS, ID_MAIN_TO_ABS);
    sys_init_session();

    log_printf("[BOOT] FW=" FW_REV " PROTOCOL=2 ROLE=2 SESSION=%u RESET=0x%08lX ARCH=BAREMETAL",
               sys_session(), (unsigned long)sys_reset_flags());
    log_printf("[PWM_MAP] MOTOR1=PA10 TIM1_CH3 OUT=1 FREQ_HZ=2000 CAP_PERCENT=%u", PWM_MAX_PERCENT);
    log_print(can_ok == 0 ? "CAN STARTED | NORMAL 500 kbit/s" : "CAN START FAILED");
    abs_init();
    log_print("[READY] PROTOCOL=2 DLC=8 CRC=APP UART=TX_IRQ");

    for (;;)
    {
        sys_loop_begin();
        can_poll();
        abs_task();
        sys_loop_end();
        delay_ms(1U);
    }
}
