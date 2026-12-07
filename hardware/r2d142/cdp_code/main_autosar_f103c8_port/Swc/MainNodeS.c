#include "MainNodeS.h"
#include "MainNodeS_Internal.h"
#include "Rte_Main.h"
#include "Project_Cfg.h"
#include <stdio.h>
#include <string.h>
#include "PeerMonitor.h"
#include "SystemHealth.h"
#include "Project_Protocol.h"
#include "ComIf.h"
#include "Adc.h"
#include "Uart.h"

/* Last characters submitted through the LCD RTE calls. */
static char main_lcd_shadow[2][LCD_ROW_LEN];
static uint8 main_lcd_scan_pos = 0U;
static boolean main_lcd_was_ready;

/* Q8 state keeps fractional speed between display updates. */
static uint32 main_speed_filter_q8 = 0U;

static void MainNodeS_PadLcdRow(char *row)
{
    size_t len = strlen(row);

    while (len < LCD_ROW_LEN)
    {
        row[len++] = ' ';
    }
    row[LCD_ROW_LEN] = '\0';
}

/* Submit at most one changed character per call. */
static void MainNodeS_ServiceLcd(void)
{
    uint8 remaining = (uint8)(2U * LCD_ROW_LEN);

    Rte_Call_MainS_Lcd_Service();
    if (!Rte_Call_MainS_Lcd_IsReady())
    {
        main_lcd_was_ready = FALSE;
        return;
    }
    if (!main_lcd_was_ready)
    {
        (void)memset(main_lcd_shadow, 0, sizeof(main_lcd_shadow));
        main_lcd_scan_pos = 0U;
        main_lcd_was_ready = TRUE;
    }

    while (remaining > 0U)
    {
        uint8 row = (uint8)(main_lcd_scan_pos / LCD_ROW_LEN);
        uint8 col = (uint8)(main_lcd_scan_pos % LCD_ROW_LEN);
        const char *target = (row == 0U) ? lcd_row0 : lcd_row1;
        char value = target[col];

        main_lcd_scan_pos++;
        if (main_lcd_scan_pos >= (2U * LCD_ROW_LEN))
        {
            main_lcd_scan_pos = 0U;
        }
        remaining--;

        if (main_lcd_shadow[row][col] != value)
        {
            char text[2] = {value, '\0'};

            Rte_Call_MainS_Lcd_SetCursor(row, col);
            Rte_Call_MainS_Lcd_SendString(text);
            if (Rte_Call_MainS_Lcd_IsReady())
            {
                main_lcd_shadow[row][col] = value;
            }
            else
            {
                main_lcd_was_ready = FALSE;
            }
            return;
        }
    }
}

static PeerMonitor air_peer, abs_peer;
static uint32 stop_reasons, neutral_tick;
static uint8 sensor_health = SENSOR_INITIALIZING, sample_age = 255U, abs_faults;
static uint8 run_armed, neutral_tracking;
static uint32 command_log_tick, status_log_tick;
static void MainNodeS_UpdateSafety(uint32 now)
{
    uint32 faults = 0U;
    if (!Adc_IsHealthy())
        faults |= MAIN_STOP_ADC;
    if (!Peer_Healthy(&air_peer, now, MAIN_RX_TIMEOUT_MS))
        faults |= MAIN_STOP_AIRBAG_LINK;
    if (!Peer_Healthy(&abs_peer, now, MAIN_RX_TIMEOUT_MS))
        faults |= MAIN_STOP_ABS_LINK;
    if (sensor_health != SENSOR_HEALTHY || sample_age >= PROTOCOL_SAMPLE_MAX_AGE_10MS)
        faults |= MAIN_STOP_SENSOR;
    if (airbag1 != 0U)
        faults |= MAIN_STOP_COLLISION;
    if (abs3 == 4U || abs_faults != 0U)
        faults |= MAIN_STOP_DRIVE_FAULT;
    if ((air_peer.invalid && air_peer.good < 3U) || (abs_peer.invalid && abs_peer.good < 3U))
        faults |= MAIN_STOP_PROTOCOL;
    if (faults || sw1)
    {
        run_armed = 0U;
        neutral_tracking = 0U;
    }
    else if (!run_armed)
    {
        if (adc_val <= MAIN_NEUTRAL_ADC_MAX)
        {
            if (!neutral_tracking)
            {
                neutral_tracking = 1U;
                neutral_tick = now;
            }
            else if ((uint32)(now - neutral_tick) >= MAIN_NEUTRAL_REARM_MS)
                run_armed = 1U;
        }
        else
            neutral_tracking = 0U;
    }
    stop_reasons = faults | (run_armed ? 0U : MAIN_STOP_REARM);
    emergency_stop = (stop_reasons != 0U) ? 1U : 0U;
}
void MainNodeS_GetStatus(MainNodeS_Status *out)
{
    if (out == NULL_PTR)
        return;
    uint32 now = Rte_Call_MainS_OsIf_GetTimeMs();
    out->reasons = stop_reasons;
    out->airAge = Peer_Age(&air_peer, now);
    out->absAge = Peer_Age(&abs_peer, now);
    out->airGaps = air_peer.gaps;
    out->absGaps = abs_peer.gaps;
    out->airRestarts = air_peer.restarts;
    out->absRestarts = abs_peer.restarts;
    out->airDuplicates = air_peer.duplicates;
    out->absDuplicates = abs_peer.duplicates;
    out->armed = run_armed;
}

void MainNodeS_ReadLocalInputs(void)
{
    adc_val = Rte_Call_MainS_Adc_ReadThrottleRaw();
    sw1 = (Rte_Call_MainS_Dio_ReadBrakeSwitch() != 0U) ? BUTTON_PRESSED : BUTTON_RELEASED;
    sw2 = (Rte_Call_MainS_Dio_ReadDirectionSwitch() != 0U) ? BUTTON_PRESSED : BUTTON_RELEASED;
    dir_sw = sw2;
}

void MainNodeS_SendCommandToAbs(void)
{
    uint16 adc_to_send;
    uint8 brake_to_send;
    uint8 dir_to_send;
    Std_ReturnType can_ok;
    uint8 seq_to_send;
    uint8 raw0;
    uint8 raw1;

    MainNodeS_ReadLocalInputs();
    MainNodeS_UpdateSafety(Rte_Call_MainS_OsIf_GetTimeMs());

    adc_to_send = (uint16)(adc_val & 0x0FFFU);
    brake_to_send = sw1;
    dir_to_send = sw2;

    if (emergency_stop != 0U)
    {
        adc_to_send = 0U;
        brake_to_send = 1U;
    }

    seq_to_send = main_to_abs_seq;
    raw0 = (uint8)(adc_to_send & 0xFFU);
    raw1 = (uint8)((adc_to_send >> 8U) & 0x0FU);

    can_ok =
        Rte_Call_MainS_Com_SendMainCommand(adc_to_send, brake_to_send, dir_to_send, seq_to_send);

    if (can_ok == E_OK)
    {
        if ((uint32)(Rte_Call_MainS_OsIf_GetTimeMs() - command_log_tick) >= MAIN_TX_LOG_PERIOD_MS)
        {
            command_log_tick = Rte_Call_MainS_OsIf_GetTimeMs();
            uint8 trace[8] = {raw0, raw1, brake_to_send, dir_to_send, seq_to_send, 0U, 0U, 0U};
            Protocol_Seal(0x121U, trace, SystemHealth_GetSession());
            Rte_Call_MainS_Det_Logf(
                "[MAIN TX ABS] ID=0x121 DLC=8 ADC=%lu BRAKE=%u DIR=%u SEQ=%u "
                "TX_ENQUEUE=%lu RAW=%02X %02X %02X %02X %02X %02X %02X %02X",
                (unsigned long)adc_to_send, brake_to_send, dir_to_send, seq_to_send,
                (unsigned long)(main_to_abs_tx_count + 1UL),
                trace[0], trace[1], trace[2], trace[3], trace[4], trace[5], trace[6], trace[7]);
        }
        main_to_abs_tx_count++;
        main_to_abs_seq++;
    }
    else
    {
        /* Do not spam UART when bxCAN mailboxes are locked by retransmission during bus-fault
         * tests. */
    }
}

void MainNodeS_PrintAbsRx(void)
{
    Rte_Call_MainS_Det_Logf("[MAIN RX ABS] ID=0x122 | V1=%u cm/s | V2=%u cm/s | STATE=%u | RX=%lu "
                            "| LOST=%lu | SEQ=%u\r\n",
                            abs1, abs2, abs3, (unsigned long)main_abs_rx_count,
                            (unsigned long)main_abs_lost_count, main_abs_last_seq);
}

void MainNodeS_PrintAirbagRx(void)
{
    Rte_Call_MainS_Det_Logf(
        "[MAIN RX AIRBAG] ID=0x111 | DEPLOY=%u | SEQ=%u | RX=%lu | LOST=%lu\r\n", airbag1, airbag2,
        (unsigned long)main_airbag_rx_count, (unsigned long)main_airbag_lost_count);
}

static void MainNodeS_PollComRx(void)
{
    ComIf_AbsFeedbackType a;
    ComIf_AirbagStatusType b;
    uint8 errors = ComIf_TakeRxErrors();
    if (errors & 1U)
        Peer_Invalidate(&air_peer);
    if (errors & 2U)
        Peer_Invalidate(&abs_peer);
    if (Rte_Read_MainS_AbsFeedback(&a) == E_OK)
    {
        uint8 accepted =
            Peer_Receive(&abs_peer, a.sequence, a.session, a.receivedTick, MAIN_RX_TIMEOUT_MS);
        if (accepted != PEER_REJECT && accepted != PEER_DUPLICATE)
        {
            abs1 = a.wheel1Speed;
            abs2 = a.wheel2Speed;
            abs3 = a.motorState;
            abs_faults = a.faultFlags;
            main_abs_rx_count = abs_peer.accepted;
            main_abs_lost_count = abs_peer.gaps;
            main_abs_last_seq = a.sequence;
            main_abs_seq_valid = 1U;
            abs_new_data = 1U;
            if (accepted == PEER_RESTART || accepted == PEER_RESYNC)
                run_armed = 0U;
        }
    }
    if (Rte_Read_MainS_AirbagStatus(&b) == E_OK)
    {
        uint8 accepted =
            Peer_Receive(&air_peer, b.sequence, b.session, b.receivedTick, MAIN_RX_TIMEOUT_MS);
        if (accepted != PEER_REJECT && accepted != PEER_DUPLICATE)
        {
            airbag1 = b.deploy;
            airbag2 = b.sequence;
            airbag3 = b.health;
            sensor_health = b.health;
            sample_age = b.sampleAge;
            main_airbag_rx_count = air_peer.accepted;
            main_airbag_lost_count = air_peer.gaps;
            main_airbag_last_seq = b.sequence;
            main_airbag_seq_valid = 1U;
            airbag_new_data = 1U;
            if (accepted == PEER_RESTART || accepted == PEER_RESYNC)
                run_armed = 0U;
        }
    }
}

void MainNodeS_UpdateDisplaySpeed(void)
{
#if PHYSICAL_MOTOR_COUNT == 2
    uint16 avg_temp;
#endif
    uint32 input_q8;

    if (!Peer_Healthy(&abs_peer, Rte_Call_MainS_OsIf_GetTimeMs(), MAIN_RX_TIMEOUT_MS))
    {
        speed_display = 0U;
        main_speed_filter_q8 = 0U;
        speed_avg_cmps = 0U;
        return;
    }
    speed_left_cmps = abs1;
    speed_right_cmps = abs2;

#if PHYSICAL_MOTOR_COUNT == 1
    /* The absent second encoder is not a stationary measured wheel. */
    speed_avg_cmps = speed_left_cmps;
#else
    avg_temp = (uint16)speed_left_cmps + (uint16)speed_right_cmps;
    speed_avg_cmps = (uint8)(avg_temp / 2U);
#endif

    if (speed_avg_cmps < DISPLAY_ZERO_THRESHOLD)
    {
        speed_avg_cmps = 0U;
    }

    input_q8 = (uint32)speed_avg_cmps * 256U;
    main_speed_filter_q8 =
        ((main_speed_filter_q8 * MOVAVG_OLD_WEIGHT) + input_q8 + (MOVAVG_DIVISOR / 2U)) /
        MOVAVG_DIVISOR;

    speed_display = (uint8)((main_speed_filter_q8 + 128U) / 256U);
    if (speed_display < DISPLAY_ZERO_THRESHOLD)
    {
        speed_display = 0U;
    }
}

void MainNodeS_UpdateLcd(void)
{
    int ret0;
    int ret1;
    const char *dir_text;

    MainNodeS_UpdateDisplaySpeed();

    const char *state_text = LCD_SAFE_LINE;
    if (stop_reasons & MAIN_STOP_COLLISION)
        state_text = "AIRBAG: DANGER";
    else if (stop_reasons & MAIN_STOP_PROTOCOL)
        state_text = "PROTOCOL FAULT";
    else if (stop_reasons & (MAIN_STOP_AIRBAG_LINK | MAIN_STOP_ABS_LINK))
        state_text = "ECU COMM FAULT";
    else if (stop_reasons & MAIN_STOP_SENSOR)
        state_text = "SENSOR FAULT";
    else if (stop_reasons & MAIN_STOP_DRIVE_FAULT)
        state_text = "DRIVE FAULT";
    else if (stop_reasons & MAIN_STOP_ADC)
        state_text = "THROTTLE FAULT";
    else if (stop_reasons & MAIN_STOP_REARM)
        state_text = "NEUTRAL TO ARM";
    ret0 = snprintf(lcd_row0, sizeof(lcd_row0), "%s", state_text);
    if (ret0 < 0)
    {
        (void)strncpy(lcd_row0, LCD_BLANK_LINE, sizeof(lcd_row0));
        lcd_row0[LCD_BUF_LEN - 1U] = '\0';
    }

    MainNodeS_PadLcdRow(lcd_row0);

    if (stop_reasons & MAIN_STOP_ABS_LINK)
    {
        ret1 = snprintf(lcd_row1, sizeof(lcd_row1), "V:--- COMM LOST");
    }
    else if (emergency_stop != 0U)
    {
        ret1 = snprintf(lcd_row1, sizeof(lcd_row1), "BRAKE REQUESTED");
    }
    else
    {
        dir_text = (dir_sw == 0U) ? "FWD" : "REV";
        ret1 = snprintf(lcd_row1, sizeof(lcd_row1), "D:%-3s V:%3u cm/s", dir_text, speed_display);
    }

    if (ret1 < 0)
    {
        (void)strncpy(lcd_row1, LCD_BLANK_LINE, sizeof(lcd_row1));
        lcd_row1[LCD_BUF_LEN - 1U] = '\0';
    }

    MainNodeS_PadLcdRow(lcd_row1);
}

static const char *MainNodeS_CanLecToString(uint8 lec)
{
    switch (lec)
    {
    case 0U:
        return "NO ERROR";
    case 1U:
        return "STUFF ERROR";
    case 2U:
        return "FORM ERROR";
    case 3U:
        return "ACK ERROR";
    case 4U:
        return "BIT ERROR - RECESSIVE";
    case 5U:
        return "BIT ERROR - DOMINANT";
    case 6U:
        return "CRC ERROR";
    case 7U:
        return "NO CHANGE";
    default:
        return "UNKNOWN";
    }
}

static const char *MainNodeS_CanStateToString(Can_ErrorStateType state)
{
    switch (state)
    {
    case CAN_ERRORSTATE_ACTIVE:
        return "ACTIVE";
    case CAN_ERRORSTATE_PASSIVE:
        return "PASSIVE";
    case CAN_ERRORSTATE_BUSOFF:
        return "BUS-OFF";
    default:
        return "UNKNOWN";
    }
}

static const char *MainNodeS_CanModeToString(Can_ControllerStateType mode)
{
    switch (mode)
    {
    case CAN_CS_STOPPED:
        return "STOPPED";
    case CAN_CS_STARTED:
        return "STARTED";
    case CAN_CS_SLEEP:
        return "SLEEP";
    case CAN_CS_UNINIT:
        return "UNINIT";
    default:
        return "UNKNOWN";
    }
}

static void MainNodeS_SendCanDiagnosticIfDue(void)
{
    static uint32 last_can_diag = 0U;
    uint32 now;
    Can_DebugStatusType status;

    now = Rte_Call_MainS_OsIf_GetTimeMs();

    if ((now - last_can_diag) < MAIN_CAN_DIAG_PERIOD_MS)
    {
        return;
    }

    last_can_diag = now;

    if (Rte_Call_MainS_CanIf_GetDebugStatus(&status) == E_OK)
    {
        (void)Rte_Call_MainS_Com_SendCanDiagStatus(&status);

        Rte_Call_MainS_Det_Logf("[CAN DIAG] NODE=MAIN | ID=0x211 | LEC=%u (%s) | TEC=%u | REC=%u | "
                                "EWGF=%u | EPVF=%u | BOFF=%u | STATE=%s | MODE=%s\r\n",
                                status.lec, MainNodeS_CanLecToString(status.lec), status.tec,
                                status.rec, status.ewgf, status.epvf, status.boff,
                                MainNodeS_CanStateToString(status.errorState),
                                MainNodeS_CanModeToString(status.controllerMode));
    }
    else
    {
        Rte_Call_MainS_Det_Log("[CAN DIAG] NODE=MAIN | GetDebugStatus FAIL\r\n");
    }
}

void MainNodeS_Init(void)
{
    Peer_Init(&air_peer);
    Peer_Init(&abs_peer);
    sensor_health = SENSOR_INITIALIZING;
    sample_age = 255U;
    abs_faults = 0U;
    run_armed = 0U;
    neutral_tracking = 0U;
    command_log_tick = 0U;
    status_log_tick = 0U;
    main_abs_rx_count = 0U;
    main_airbag_rx_count = 0U;
    main_abs_lost_count = 0U;
    main_airbag_lost_count = 0U;
    airbag1 = 0U;
    abs1 = 0U;
    abs2 = 0U;
    abs3 = 0U;
    MainNodeS_UpdateSafety(Rte_Call_MainS_OsIf_GetTimeMs());
    main_lcd_was_ready = FALSE;
    main_speed_filter_q8 = 0U;
    speed_display = 0U;
    Rte_Call_MainS_Det_Logf("[MAIN PROFILE] MOTORS=%u DISPLAY_FILTER=Q8_R1\r\n",
                            (unsigned int)PHYSICAL_MOTOR_COUNT);

    Rte_Call_MainS_Lcd_Init();
    MainNodeS_UpdateLcd();
}

void MainNodeS_MainFunction(void)
{
    static uint32 last_lcd = 0U;
    static uint32 last_log = 0U;
    static uint32 last_abs_tx = 0U;
    uint32 now;

    now = Rte_Call_MainS_OsIf_GetTimeMs();

    MainNodeS_PollComRx();
    MainNodeS_ReadLocalInputs();
    now = Rte_Call_MainS_OsIf_GetTimeMs();
    MainNodeS_UpdateSafety(now);
    if ((uint32)(now - status_log_tick) >= 1000U)
    {
        Uart_Stats u;
        Uart_GetStats(&u);
        status_log_tick = now;
        Rte_Call_MainS_Det_Logf(
            "[MAIN HEALTH] STOP=%lu ARM=%u AIR_AGE=%lu ABS_AGE=%lu SENSOR=%u RESTART=%lu,%lu "
            "DUP=%lu,%lu DROP=%lu LOOP=%lu",
            (unsigned long)stop_reasons, run_armed, (unsigned long)Peer_Age(&air_peer, now),
            (unsigned long)Peer_Age(&abs_peer, now), sensor_health,
            (unsigned long)air_peer.restarts, (unsigned long)abs_peer.restarts,
            (unsigned long)air_peer.duplicates, (unsigned long)abs_peer.duplicates,
            (unsigned long)u.droppedRecords, (unsigned long)SystemHealth_GetCycleMaxMs());
    }

    if ((now - last_abs_tx) >= MAIN_ABS_TX_PERIOD_MS)
    {
        last_abs_tx = now;
        MainNodeS_SendCommandToAbs();
    }

    MainNodeS_SendCanDiagnosticIfDue();

    if ((now - last_log) >= MAIN_LOG_PERIOD_MS)
    {
        last_log = now;

        if (abs_new_data != 0U)
        {
            abs_new_data = 0U;
            MainNodeS_PrintAbsRx();
        }

        if (airbag_new_data != 0U)
        {
            airbag_new_data = 0U;
            MainNodeS_PrintAirbagRx();
        }
    }

    if ((now - last_lcd) >= MAIN_LCD_PERIOD_MS)
    {
        last_lcd = now;
        MainNodeS_UpdateLcd();
    }

    MainNodeS_ServiceLcd();
}
