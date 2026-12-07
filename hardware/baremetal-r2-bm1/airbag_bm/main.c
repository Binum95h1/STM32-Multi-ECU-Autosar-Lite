/*
 * AIRBAG ECU - bare-metal baseline (superloop, no RTE/COM/PduR/CanIf).
 *
 * Behaviour matches airbag_mpu6050_beep_r2 (R2D142):
 *   - 50 ms loop: one MPU init step or one sample
 *   - collision latch when x^2+y^2+z^2 > 2500^2 mg^2 (cleared only by reset)
 *   - health 0..5, sample age, 0x111 status every loop, 0x213 diag every 1 s
 *   - buzzer PA10: 100 ms on / 100 ms off while the latch is set
 */
#include <stdint.h>
#include "bm_reg.h"
#include "bm_sys.h"
#include "bm_uart.h"
#include "bm_can.h"
#include "bm_proto.h"
#include "airbag_mpu.h"

#define FW_REV "R2D142-BM1"
#define LOOP_PERIOD_MS 50U
#define FORCE_SQ (2500LL * 2500LL)
#define STALE_MS 150U
#define BUZZER_ON_MS 100U
#define BUZZER_OFF_MS 100U

static uint8_t deploy;
static uint8_t health = SENSOR_INITIALIZING;
static uint8_t good_samples;
static int16_t ax, ay, az;
static uint8_t tx_seq;
static uint32_t tx_ok, tx_fail;
static uint32_t print_tick, diag_tick;
static uint8_t alarm_on;
static uint32_t alarm_tick;

void can_on_rx(uint16_t id, const uint8_t data[8], uint8_t dlc)
{
    (void)id;
    (void)data;
    (void)dlc; /* transmit-only node */
}

static void buzzer_safe_init(void)
{
    RCC->APB2ENR |= 1UL << 2;
    (void)RCC->APB2ENR;
    GPIOA->BRR = 1UL << 10; /* preload low before output mode */
    GPIOA->CRH = (GPIOA->CRH & ~(0xFUL << 8)) | (0x2UL << 8);
}

void sys_force_safe_outputs(void)
{
    GPIOA->BRR = 1UL << 10;
}

static void buzzer_alarm(uint8_t active)
{
    uint32_t now;
    uint32_t ph;
    if (!active)
    {
        alarm_on = 0U;
        GPIOA->BRR = 1UL << 10;
        return;
    }
    now = millis();
    if (!alarm_on)
    {
        alarm_on = 1U;
        alarm_tick = now;
    }
    ph = (uint32_t)(now - alarm_tick) % (BUZZER_ON_MS + BUZZER_OFF_MS);
    alarm_tick = now - ph;
    if (ph < BUZZER_ON_MS)
        GPIOA->BSRR = 1UL << 10;
    else
        GPIOA->BRR = 1UL << 10;
}

static void io_init(void)
{
    RCC->APB2ENR |= (1UL << 0) | (1UL << 2) | (1UL << 3);
    buzzer_safe_init();
    GPIOA->CRL = (GPIOA->CRL & ~((0xFUL << 8) | (0xFUL << 12))) | (0xBUL << 8) | (0x4UL << 12);
    AFIO_MAPR &= ~(3UL << 13);
    GPIOB->CRL = (GPIOB->CRL & ~(0xFFUL << 24)) | (0xFFUL << 24); /* PB6/PB7 AF open-drain */
}

/* 0x111: B0 collision, B1 seq, B2 health, B3 init step, B4 age/10ms, B5 session, B6 ver, B7 CRC */
static int send_status(uint8_t age10)
{
    uint8_t d[8] = {deploy, tx_seq, health, mpu_status()->init_step, age10, 0U, 0U, 0U};
    frame_seal(ID_AIRBAG_TO_MAIN, d, sys_session());
    if (can_send(ID_AIRBAG_TO_MAIN, d) == 0)
    {
        tx_ok++;
        tx_seq++;
        return 0;
    }
    tx_fail++;
    return -1;
}

static void airbag_task(void)
{
    const mpu_status_t *s;
    uint32_t now;
    uint32_t age = 2550U;
    int got;
    uint8_t age10;
    uint8_t seq_sent;
    int tx;

    mpu_service();
    got = mpu_read_mg(&ax, &ay, &az);
    s = mpu_status();
    now = millis();
    if (got)
    {
        int64_t x = ax, y = ay, z = az;
        if (good_samples < 3U)
            good_samples++;
        if ((x * x + y * y + z * z) > FORCE_SQ)
            deploy = 1U; /* latched until reset */
    }
    else if ((s->last_result == 2U) || !s->ready)
    {
        good_samples = 0U;
    }
    if (s->sample_seen)
        age = (uint32_t)(now - s->last_sample_tick);
    if (!got && (age >= STALE_MS))
        good_samples = 0U;

    if (!s->ready)
        health = (s->last_fault == 2U)   ? SENSOR_READ_FAULT
                 : (s->last_fault == 1U) ? SENSOR_INIT_FAULT
                                         : SENSOR_INITIALIZING;
    else if (!s->sample_seen || (age >= STALE_MS))
        health = SENSOR_STALE;
    else if (good_samples < 3U)
        health = SENSOR_RECOVERING;
    else
        health = SENSOR_HEALTHY;

    buzzer_alarm(deploy);
    age10 = (uint8_t)((age >= 2550U) ? 255U : age / 10U);
    seq_sent = tx_seq;
    tx = send_status(age10);

    if ((uint32_t)(now - print_tick) >= 1000U)
    {
        uint8_t t[8] = {deploy, seq_sent, health, s->init_step, age10, 0U, 0U, 0U};
        print_tick = now;
        frame_seal(ID_AIRBAG_TO_MAIN, t, sys_session());
        log_printf("[AIR TX MAIN] ID=0x111 DLC=8 DEPLOY=%u SEQ=%u HEALTH=%u AGE10=%u RESULT=%s "
                   "RAW=%02X %02X %02X %02X %02X %02X %02X %02X",
                   deploy, seq_sent, health, age10, (tx == 0) ? "ENQUEUE" : "REJECTED", t[0],
                   t[1], t[2], t[3], t[4], t[5], t[6], t[7]);
        log_printf("[AIR HEALTH] DEPLOY=%u HEALTH=%u AGE=%lu STEP=%u GOOD=%u SAMPLE=%lu ERR=%lu "
                   "MG=%d,%d,%d DROP=%lu LOOP=%lu SEQ_NEXT=%u TX_ENQUEUE=%lu TX_FAIL=%lu",
                   deploy, health, (unsigned long)age, s->init_step, good_samples,
                   (unsigned long)s->sample_count, (unsigned long)s->read_errors, ax, ay, az,
                   (unsigned long)uart_dropped_records(), (unsigned long)sys_loop_max_ms(), tx_seq,
                   (unsigned long)tx_ok, (unsigned long)tx_fail);
    }
    if ((uint32_t)(now - diag_tick) >= 1000U)
    {
        can_status_t c;
        uint8_t d[8];
        diag_tick = now;
        can_get_status(&c);
        d[0] = c.lec;
        d[1] = c.tec;
        d[2] = c.rec;
        d[3] = c.ewgf;
        d[4] = c.epvf;
        d[5] = c.boff;
        d[6] = c.state;
        d[7] = c.mode;
        (void)can_send(ID_DIAG_AIRBAG, d);
        log_printf("[AIR CAN] NODE=AIRBAG ID=0x213 LEC=%u TEC=%u REC=%u EWGF=%u EPVF=%u BOFF=%u "
                   "STATE=%u MODE=%u",
                   c.lec, c.tec, c.rec, c.ewgf, c.epvf, c.boff, c.state, c.mode);
    }
}

int main(void)
{
    buzzer_safe_init();
    sys_init_clock();
    sys_init_tick();
    io_init();
    uart_init();
    i2c1_init();
    int can_ok = can_init(0U, 0U);
    sys_init_session();

    log_printf("[BOOT] FW=" FW_REV " PROTOCOL=2 ROLE=3 SESSION=%u RESET=0x%08lX ARCH=BAREMETAL",
               sys_session(), (unsigned long)sys_reset_flags());
    log_print(can_ok == 0 ? "CAN STARTED (TX only)" : "CAN START FAILED");
    buzzer_alarm(0U);
    mpu_reset_state();
    log_print("[SENSOR INIT] COOPERATIVE RETRY; HEALTH=INITIALIZING");
    print_tick = millis();
    diag_tick = print_tick;
    log_print("[READY] PROTOCOL=2 DLC=8 CRC=APP UART=TX_IRQ");

    for (;;)
    {
        sys_loop_begin();
        can_poll();
        airbag_task();
        sys_loop_end();
        delay_ms(LOOP_PERIOD_MS);
    }
}
