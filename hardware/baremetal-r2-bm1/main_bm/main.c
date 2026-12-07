/*
 * MAIN ECU - bare-metal baseline (superloop, no RTE/COM/PduR/CanIf).
 *
 * Behaviour matches main_autosar_f103c8_port (R2D142):
 *   - 1 ms loop, command 0x121 to ABS every 20 ms
 *   - receives 0x122 (ABS) and 0x111 (AIRBAG), CRC/counter/session checks
 *   - interlock: any fault or brake forces ADC=0/BRAKE=1; re-arm needs
 *     throttle <= 80 for 500 ms
 *   - LCD1602 status, CAN diagnostic 0x211 every 1 s, UART log records
 */
#include <stdio.h>
#include <string.h>
#include "bm_reg.h"
#include "bm_sys.h"
#include "bm_uart.h"
#include "bm_can.h"
#include "bm_proto.h"
#include "main_io.h"

#define FW_REV "R2D142-BM1"

#define TX_PERIOD_MS 20U
#define LOG_PERIOD_MS 500U
#define LCD_PERIOD_MS 250U
#define DIAG_PERIOD_MS 1000U
#define RX_TIMEOUT_MS 500U
#define NEUTRAL_ADC_MAX 80U
#define NEUTRAL_REARM_MS 500U
#define LCD_COLS 16U

#define STOP_AIRBAG_LINK 1U
#define STOP_ABS_LINK 2U
#define STOP_SENSOR 4U
#define STOP_COLLISION 8U
#define STOP_DRIVE_FAULT 16U
#define STOP_PROTOCOL 32U
#define STOP_REARM 64U
#define STOP_ADC 128U

/* ---------------- frames handed over by the CAN RX interrupt ---------------- */
typedef struct
{
    uint8_t d[8];
    uint32_t tick;
    uint8_t fresh;
} rx_slot_t;

static volatile rx_slot_t rx_abs;
static volatile rx_slot_t rx_air;
static volatile uint8_t rx_errors; /* bit0 airbag, bit1 abs */

void can_on_rx(uint16_t id, const uint8_t data[8], uint8_t dlc)
{
    volatile rx_slot_t *slot;
    if (id == ID_ABS_TO_MAIN)
    {
        if (!frame_valid(id, data, dlc) || (data[2] > 4U) || ((data[4] & 0xF8U) != 0U))
        {
            rx_errors |= 2U;
            return;
        }
        slot = &rx_abs;
    }
    else if (id == ID_AIRBAG_TO_MAIN)
    {
        if (!frame_valid(id, data, dlc) || (data[0] > 1U) || (data[2] > SENSOR_STALE))
        {
            rx_errors |= 1U;
            return;
        }
        slot = &rx_air;
    }
    else
    {
        return;
    }
    for (uint32_t i = 0U; i < 8U; i++)
    {
        slot->d[i] = data[i];
    }
    slot->tick = millis(); /* ingress timestamp */
    slot->fresh = 1U;
}

static int take_frame(volatile rx_slot_t *slot, uint8_t out[8], uint32_t *tick)
{
    int got = 0;
    __asm volatile("cpsid i" ::: "memory");
    if (slot->fresh)
    {
        for (uint32_t i = 0U; i < 8U; i++)
        {
            out[i] = slot->d[i];
        }
        *tick = slot->tick;
        slot->fresh = 0U;
        got = 1;
    }
    __asm volatile("cpsie i" ::: "memory");
    return got;
}

/* ---------------- application state ---------------- */
static peer_t air_peer, abs_peer;
static uint16_t throttle_adc;
static uint8_t brake_sw, dir_sw;
static uint8_t abs_speed1, abs_speed2, abs_state, abs_faults;
static uint8_t air_deploy, air_health = SENSOR_INITIALIZING, air_age = 255U;
static uint8_t run_armed, neutral_tracking, emergency;
static uint32_t neutral_tick, stop_reasons;
static uint8_t tx_seq;
static uint32_t tx_count;
static uint8_t abs_new, air_new;
static uint32_t tx_log_tick, health_log_tick;
static uint32_t speed_q8;
static uint8_t speed_display;
static char lcd_row[2][LCD_COLS + 1U];
static char lcd_shadow[2][LCD_COLS];
static uint8_t lcd_scan;
static uint8_t lcd_was_ready;

void sys_force_safe_outputs(void)
{
    /* MAIN drives no actuator */
}

static void read_inputs(void)
{
    throttle_adc = adc_read();
    brake_sw = brake_pressed();
    dir_sw = direction_reverse();
}

static void update_safety(uint32_t now)
{
    uint32_t f = 0U;
    if (!adc_healthy())
        f |= STOP_ADC;
    if (!peer_healthy(&air_peer, now, RX_TIMEOUT_MS))
        f |= STOP_AIRBAG_LINK;
    if (!peer_healthy(&abs_peer, now, RX_TIMEOUT_MS))
        f |= STOP_ABS_LINK;
    if ((air_health != SENSOR_HEALTHY) || (air_age >= SAMPLE_MAX_AGE_10MS))
        f |= STOP_SENSOR;
    if (air_deploy)
        f |= STOP_COLLISION;
    if ((abs_state == 4U) || (abs_faults != 0U))
        f |= STOP_DRIVE_FAULT;
    if ((air_peer.invalid && (air_peer.good < 3U)) || (abs_peer.invalid && (abs_peer.good < 3U)))
        f |= STOP_PROTOCOL;

    if (f || brake_sw)
    {
        run_armed = 0U;
        neutral_tracking = 0U;
    }
    else if (!run_armed)
    {
        if (throttle_adc <= NEUTRAL_ADC_MAX)
        {
            if (!neutral_tracking)
            {
                neutral_tracking = 1U;
                neutral_tick = now;
            }
            else if ((uint32_t)(now - neutral_tick) >= NEUTRAL_REARM_MS)
            {
                run_armed = 1U;
            }
        }
        else
        {
            neutral_tracking = 0U;
        }
    }
    stop_reasons = f | (run_armed ? 0U : STOP_REARM);
    emergency = (stop_reasons != 0U) ? 1U : 0U;
}

/* 0x121: B0 ADC low, B1 ADC high nibble, B2 brake, B3 dir, B4 seq, B5 session, B6 ver, B7 CRC */
static void send_command(void)
{
    uint8_t d[8];
    uint16_t adc;
    uint8_t brake;

    read_inputs();
    update_safety(millis());
    adc = (uint16_t)(throttle_adc & 0x0FFFU);
    brake = brake_sw;
    if (emergency)
    {
        adc = 0U;
        brake = 1U;
    }
    d[0] = (uint8_t)adc;
    d[1] = (uint8_t)((adc >> 8) & 0x0FU);
    d[2] = brake;
    d[3] = dir_sw;
    d[4] = tx_seq;
    frame_seal(ID_MAIN_TO_ABS, d, sys_session());
    if (can_send(ID_MAIN_TO_ABS, d) == 0)
    {
        if ((uint32_t)(millis() - tx_log_tick) >= LOG_PERIOD_MS)
        {
            tx_log_tick = millis();
            log_printf("[MAIN TX ABS] ID=0x121 DLC=8 ADC=%u BRAKE=%u DIR=%u SEQ=%u TX_ENQUEUE=%lu "
                       "RAW=%02X %02X %02X %02X %02X %02X %02X %02X",
                       adc, brake, dir_sw, tx_seq, (unsigned long)(tx_count + 1U), d[0], d[1],
                       d[2], d[3], d[4], d[5], d[6], d[7]);
        }
        tx_count++;
        tx_seq++;
    }
}

static void poll_rx(void)
{
    uint8_t d[8];
    uint32_t tick;
    uint8_t err;

    __asm volatile("cpsid i" ::: "memory");
    err = rx_errors;
    rx_errors = 0U;
    __asm volatile("cpsie i" ::: "memory");
    if (err & 1U)
        peer_invalidate(&air_peer);
    if (err & 2U)
        peer_invalidate(&abs_peer);

    if (take_frame(&rx_abs, d, &tick))
    {
        uint8_t r = peer_receive(&abs_peer, d[3], d[5], tick, RX_TIMEOUT_MS);
        if ((r != PEER_REJECT) && (r != PEER_DUPLICATE))
        {
            abs_speed1 = d[0];
            abs_speed2 = d[1];
            abs_state = d[2];
            abs_faults = d[4];
            abs_new = 1U;
            if ((r == PEER_RESTART) || (r == PEER_RESYNC))
                run_armed = 0U;
        }
    }
    if (take_frame(&rx_air, d, &tick))
    {
        uint8_t r = peer_receive(&air_peer, d[1], d[5], tick, RX_TIMEOUT_MS);
        if ((r != PEER_REJECT) && (r != PEER_DUPLICATE))
        {
            air_deploy = d[0];
            air_health = d[2];
            air_age = d[4];
            air_new = 1U;
            if ((r == PEER_RESTART) || (r == PEER_RESYNC))
                run_armed = 0U;
        }
    }
}

static void update_speed(void)
{
    uint8_t avg;
    if (!peer_healthy(&abs_peer, millis(), RX_TIMEOUT_MS))
    {
        speed_display = 0U;
        speed_q8 = 0U;
        return;
    }
    avg = abs_speed1; /* one physical motor: speed2 is not a measured wheel */
    if (avg < 2U)
        avg = 0U;
    speed_q8 = (speed_q8 * 3U + (uint32_t)avg * 256U + 2U) / 4U;
    speed_display = (uint8_t)((speed_q8 + 128U) / 256U);
    if (speed_display < 2U)
        speed_display = 0U;
}

static void pad_row(char *row)
{
    size_t n = strlen(row);
    while (n < LCD_COLS)
        row[n++] = ' ';
    row[LCD_COLS] = '\0';
}

static void update_lcd_text(void)
{
    const char *s = "AIRBAG: SAFE   ";
    update_speed();
    if (stop_reasons & STOP_COLLISION)
        s = "AIRBAG: DANGER";
    else if (stop_reasons & STOP_PROTOCOL)
        s = "PROTOCOL FAULT";
    else if (stop_reasons & (STOP_AIRBAG_LINK | STOP_ABS_LINK))
        s = "ECU COMM FAULT";
    else if (stop_reasons & STOP_SENSOR)
        s = "SENSOR FAULT";
    else if (stop_reasons & STOP_DRIVE_FAULT)
        s = "DRIVE FAULT";
    else if (stop_reasons & STOP_ADC)
        s = "THROTTLE FAULT";
    else if (stop_reasons & STOP_REARM)
        s = "NEUTRAL TO ARM";
    (void)snprintf(lcd_row[0], sizeof(lcd_row[0]), "%s", s);
    pad_row(lcd_row[0]);

    if (stop_reasons & STOP_ABS_LINK)
        (void)snprintf(lcd_row[1], sizeof(lcd_row[1]), "V:--- COMM LOST");
    else if (emergency)
        (void)snprintf(lcd_row[1], sizeof(lcd_row[1]), "BRAKE REQUESTED");
    else
        (void)snprintf(lcd_row[1], sizeof(lcd_row[1]), "D:%-3s V:%3u cm/s",
                       dir_sw ? "REV" : "FWD", speed_display);
    pad_row(lcd_row[1]);
}

/* Write at most one changed character per loop so I2C never blocks long. */
static void service_lcd(void)
{
    lcd_service();
    if (!lcd_ready())
    {
        lcd_was_ready = 0U;
        return;
    }
    if (!lcd_was_ready)
    {
        (void)memset(lcd_shadow, 0, sizeof(lcd_shadow));
        lcd_scan = 0U;
        lcd_was_ready = 1U;
    }
    for (uint8_t left = 2U * LCD_COLS; left > 0U; left--)
    {
        uint8_t row = (uint8_t)(lcd_scan / LCD_COLS);
        uint8_t col = (uint8_t)(lcd_scan % LCD_COLS);
        char c = lcd_row[row][col];
        lcd_scan = (uint8_t)((lcd_scan + 1U) % (2U * LCD_COLS));
        if (lcd_shadow[row][col] != c)
        {
            lcd_set_cursor(row, col);
            lcd_putc(c);
            if (lcd_ready())
                lcd_shadow[row][col] = c;
            else
                lcd_was_ready = 0U;
            return;
        }
    }
}

static void send_diag(void)
{
    can_status_t s;
    uint8_t d[8];
    static const char *const lec_txt[8] = {"NO ERROR",  "STUFF ERROR", "FORM ERROR",
                                           "ACK ERROR", "BIT ERROR - RECESSIVE",
                                           "BIT ERROR - DOMINANT", "CRC ERROR", "NO CHANGE"};
    static const char *const state_txt[3] = {"ACTIVE", "PASSIVE", "BUS-OFF"};
    static const char *const mode_txt[4] = {"STOPPED", "STARTED", "SLEEP", "UNINIT"};

    can_get_status(&s);
    d[0] = s.lec;
    d[1] = s.tec;
    d[2] = s.rec;
    d[3] = s.ewgf;
    d[4] = s.epvf;
    d[5] = s.boff;
    d[6] = s.state;
    d[7] = s.mode;
    (void)can_send(ID_DIAG_MAIN, d);
    log_printf("[CAN DIAG] NODE=MAIN | ID=0x211 | LEC=%u (%s) | TEC=%u | REC=%u | EWGF=%u | "
               "EPVF=%u | BOFF=%u | STATE=%s | MODE=%s",
               s.lec, lec_txt[s.lec & 7U], s.tec, s.rec, s.ewgf, s.epvf, s.boff,
               state_txt[s.state], mode_txt[s.mode & 3U]);
}

static void main_task(void)
{
    static uint32_t last_tx, last_log, last_lcd, last_diag;
    uint32_t now;

    poll_rx();
    read_inputs();
    now = millis();
    update_safety(now);

    if ((uint32_t)(now - health_log_tick) >= 1000U)
    {
        health_log_tick = now;
        log_printf("[MAIN HEALTH] STOP=%lu ARM=%u AIR_AGE=%lu ABS_AGE=%lu SENSOR=%u RESTART=%lu,%lu "
                   "DUP=%lu,%lu DROP=%lu LOOP=%lu",
                   (unsigned long)stop_reasons, run_armed,
                   (unsigned long)peer_age(&air_peer, now), (unsigned long)peer_age(&abs_peer, now),
                   air_health, (unsigned long)air_peer.restarts, (unsigned long)abs_peer.restarts,
                   (unsigned long)air_peer.duplicates, (unsigned long)abs_peer.duplicates,
                   (unsigned long)uart_dropped_records(), (unsigned long)sys_loop_max_ms());
    }
    if ((uint32_t)(now - last_tx) >= TX_PERIOD_MS)
    {
        last_tx = now;
        send_command();
    }
    if ((uint32_t)(now - last_diag) >= DIAG_PERIOD_MS)
    {
        last_diag = now;
        send_diag();
    }
    if ((uint32_t)(now - last_log) >= LOG_PERIOD_MS)
    {
        last_log = now;
        if (abs_new)
        {
            abs_new = 0U;
            log_printf("[MAIN RX ABS] ID=0x122 | V1=%u cm/s | V2=%u cm/s | STATE=%u | RX=%lu | "
                       "LOST=%lu | SEQ=%u",
                       abs_speed1, abs_speed2, abs_state, (unsigned long)abs_peer.accepted,
                       (unsigned long)abs_peer.gaps, abs_peer.last_seq);
        }
        if (air_new)
        {
            air_new = 0U;
            log_printf("[MAIN RX AIRBAG] ID=0x111 | DEPLOY=%u | SEQ=%u | RX=%lu | LOST=%lu",
                       air_deploy, air_peer.last_seq, (unsigned long)air_peer.accepted,
                       (unsigned long)air_peer.gaps);
        }
    }
    if ((uint32_t)(now - last_lcd) >= LCD_PERIOD_MS)
    {
        last_lcd = now;
        update_lcd_text();
    }
    service_lcd();
}

int main(void)
{
    sys_init_clock();
    sys_init_tick();
    io_init_gpio();
    uart_init();
    adc_init();
    lcd_init();
    int can_ok = can_init(ID_ABS_TO_MAIN, ID_AIRBAG_TO_MAIN);
    sys_init_session();

    log_printf("[BOOT] FW=" FW_REV " PROTOCOL=2 ROLE=1 SESSION=%u RESET=0x%08lX ARCH=BAREMETAL",
               sys_session(), (unsigned long)sys_reset_flags());
    log_printf("[MAIN] CAN IDs: TX_ABS=0x121 RX_AIRBAG=0x111 RX_ABS=0x122 DIAG=0x211");
    log_print(can_ok == 0 ? "CAN STARTED" : "CAN START FAILED");

    peer_init(&air_peer);
    peer_init(&abs_peer);
    update_safety(millis());
    update_lcd_text();
    log_print("[READY] PROTOCOL=2 DLC=8 CRC=APP UART=TX_IRQ");

    for (;;)
    {
        sys_loop_begin();
        can_poll();
        main_task();
        sys_loop_end();
        delay_ms(1U);
    }
}
