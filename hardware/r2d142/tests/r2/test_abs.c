/* Host model tests: real SWC/RTE/ComIf/MotorIf, mocked time/CAN/PWM/GPIO. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "AbsNodeS.h"
#include "ComIf.h"
#include "CanIf.h"
#include "PduR.h"
#include "MotorIf.h"
#include "SchM.h"
#include "Project_Cfg.h"
#include "Project_Protocol.h"
#include <stdarg.h>
#include "Uart.h"
void Uart_GetStats(Uart_Stats *s) { (void)memset(s,0,sizeof(*s)); }
uint32 SystemHealth_GetCycleMaxMs(void) { return 0U; }
void Det_VPrintf(const char *s, va_list a);
uint8 SystemHealth_GetSession(void) { return 1U; }

extern volatile uint32_t abs_rx_main_count, abs_rx_main_lost;
extern volatile uint32_t abs_tx_main_ok, abs_dtc_flags;
extern volatile uint16_t adc_raw_from_main, pwm_motor1, pwm_motor2;
extern volatile uint8_t motor_state, main_rx_last_seq, main_rx_seq_valid;
extern volatile uint8_t abs_motor_armed, abs_motor_phase;
extern volatile uint8_t wheel1_speed, wheel2_speed;
static uint32_t tick;
static uint32_t direction_change_tick;
static uint16_t actual_pwm1, actual_pwm2, enc1, enc2;
static uint8_t actual_dir[4], feedback[8], feedback_len;
static unsigned feedback_count;
static uint32_t direction_changes;

static unsigned diag_logs;
static boolean diagnostic_available;
void Det_VPrintf(const char *format, va_list args)
{
    char message[1024];
    const int length = vsnprintf(message, sizeof(message), format, args);
    assert(length >= 0 && length <= 224);
    if (strstr(message, "[CAN DIAG]") != NULL && strstr(message, "GetDebugStatus FAIL") == NULL) {
        assert(strstr(message, "NODE=ABS") && strstr(message, "ID=0x212"));
        assert(strstr(message, "LEC=0") && strstr(message, "TEC=0") && strstr(message, "REC=0"));
        assert(strstr(message, "EWGF=0") && strstr(message, "EPVF=0") && strstr(message, "BOFF=0"));
        diag_logs++;
    }
    if (strstr(message, "[ABS TX MAIN]") != NULL) {
        unsigned raw[8];
        const char *start = strstr(message, "RAW=");
        assert(strstr(message, "DLC=8") && strstr(message, "TX_ENQUEUE="));
        assert(start != NULL);
        assert(sscanf(start + 4, "%x %x %x %x %x %x %x %x",
                      &raw[0], &raw[1], &raw[2], &raw[3],
                      &raw[4], &raw[5], &raw[6], &raw[7]) == 8);
        for (unsigned i = 0U; i < 8U; i++) assert(raw[i] == feedback[i]);
    }
}


uint32 OsIf_GetTimeMs(void) { return tick; }
void OsIf_DelayMs(uint32 ms) { tick += ms; }
void Det_Print(const char *s) { (void)s; }
Std_ReturnType CanIf_GetDebugStatus(uint8 controller, Can_DebugStatusType *status)
{ (void)controller;if(!diagnostic_available)return E_NOT_OK;(void)memset(status,0,sizeof(*status));status->controllerMode=CAN_CS_STARTED;return E_OK; }
Std_ReturnType PduR_ComTransmit(PduIdType id, const PduInfoType *pdu)
{
    if (id == PDUR_PDU_ABS_TO_MAIN) {
        assert(pdu->SduLength == 8U);
        assert(Protocol_Valid(0x122U,pdu->SduDataPtr,8U));
        feedback_len = (uint8_t)pdu->SduLength;
        memcpy(feedback, pdu->SduDataPtr, pdu->SduLength);
        feedback_count++;
    }
    return E_OK;
}
void PwmEncoder_Init(void) { }
void Pwm_SetMotor(uint16_t a, uint16_t b)
{
    /* Every nonzero PWM command must follow stable direct inputs. */
    if (a != 0U) {
        assert(actual_dir[0] != actual_dir[1]);
        assert((uint32_t)(tick - direction_change_tick) >= ABS_DIRECTION_SETUP_MS);
    }
    actual_pwm1 = a;
    actual_pwm2 = b;
}
uint16_t Pwm_GetPeriod(void) { return 35995U; }
uint16_t Encoder_GetCount1(void) { return enc1; }
uint16_t Encoder_GetCount2(void) { return enc2; }
void Dio_WriteMotor1(uint8_t a, uint8_t b)
{
    if ((a != actual_dir[0]) || (b != actual_dir[1])) {
        assert(actual_pwm1 == 0U);
        direction_change_tick = tick; direction_changes++;
    }
    actual_dir[0] = a;
    actual_dir[1] = b;
}
uint8_t Dio_GetMotor1State(void) { return actual_dir[0] | (actual_dir[1]<<1U); }
uint32_t Dio_GetMotor1Changes(void) { return direction_changes; }
void Dio_WriteMotor2(uint8_t a, uint8_t b) { actual_dir[2] = a; actual_dir[3] = b; }

static void command(uint16_t adc, uint8_t brake, uint8_t dir, uint8_t seq)
{
    uint8_t d[8] = { (uint8_t)adc, (uint8_t)(adc >> 8), brake, dir, seq,0U,0U,0U };
    Protocol_Seal(0x121U,d,1U);
    ComIf_RxIndication(PDUR_PDU_MAIN_TO_ABS, d, 8U);
    AbsNodeS_MainFunction();
}
/* Keep the CAN command stream alive while advancing simulated time. */
static void advance_commands(uint32_t duration_ms, uint16_t adc,
                             uint8_t brake, uint8_t dir)
{
    static uint8_t sequence = 64U;
    const uint32_t start_tick = tick;
    assert((duration_ms % ABS_MOTOR_CONTROL_PERIOD_MS) == 0U);
    for (uint32_t ms = ABS_MOTOR_CONTROL_PERIOD_MS; ms <= duration_ms;
         ms += ABS_MOTOR_CONTROL_PERIOD_MS) {
        /* The SWC itself calls DelayMs(5); model fixed-period scheduling. */
        tick = start_tick + ms;
        command(adc, brake, dir, sequence++);
    }
}
static void check_gate(uint16_t expected)
{
#if ABS_MOTOR_OUTPUT_ENABLE
    assert(actual_pwm1 == expected && actual_pwm2 == 0U);
#else
    (void)expected;
    assert(actual_pwm1 == 0U && actual_pwm2 == 0U);
    for (unsigned i = 0; i < 4; i++) { assert(actual_dir[i] == 0U); }
#endif
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    unsigned test = (unsigned)strtoul(argv[1], NULL, 10);
    SchM_Init(); ComIf_Init(); MotorIf_Init(); AbsNodeS_Init();
    switch (test) {
    case 1: /* Known on-wire bytes decode to full-scale/reverse/brake. */
        command(4095U, 1U, 1U, 149U);
        assert(adc_raw_from_main == 4095U && motor_state == 3U);
        assert(abs_rx_main_count == 1U && abs_rx_main_lost == 0U);
        check_gate(0U);
        break;
    case 2: /* Sequential, skipped, duplicate, and continued sequences. */
        command(0U, 0U, 0U, 17U); command(0U, 0U, 0U, 18U);
        command(0U, 0U, 0U, 20U); command(0U, 0U, 0U, 20U);
        command(0U, 0U, 0U, 21U);
        assert(abs_rx_main_lost == 1U && abs_rx_main_count == 4U);
        break;
    case 3: /* Sequence wraps without false loss. */
        command(0U, 0U, 0U, 254U); command(0U, 0U, 0U, 255U);
        command(0U, 0U, 0U, 0U); command(0U, 0U, 0U, 1U);
        assert(abs_rx_main_lost == 0U && main_rx_last_seq == 1U);
        break;
    case 4: /* Neutral arm, direct input setup, limited ramp, brake/re-arm. */
        command(10U, 0U, 0U, 0U);
        advance_commands(600U, 10U, 0U, 0U);
        assert(abs_motor_armed == 1U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(60U, 4095U, 0U, 0U);
        assert(abs_motor_phase == 5U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(20U, 4095U, 0U, 0U);
        assert(abs_motor_phase == 2U && pwm_motor1 > 0U);
        assert(pwm_motor1 <= (35995U * ABS_PWM_MAX_PERCENT) / 100U);
        check_gate(pwm_motor1);
        advance_commands(20U, 4095U, 1U, 0U);
        assert(abs_motor_armed == 0U && pwm_motor1 == 0U && motor_state == 3U);
        check_gate(0U);
        advance_commands(200U, 4095U, 0U, 0U);
        assert(abs_motor_armed == 0U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(600U, 0U, 0U, 0U);
        assert(abs_motor_armed == 1U && pwm_motor1 == 0U); check_gate(0U);
        break;
    case 5: /* Timeout boundary and recovery on the next valid command. */
        command(0U, 0U, 0U, 0U);
        tick = 299U; AbsNodeS_MainFunction(); assert(abs_dtc_flags == 0U);
        tick = 300U; AbsNodeS_MainFunction(); assert(abs_dtc_flags == 0U);
        tick = 301U; AbsNodeS_MainFunction(); assert(abs_dtc_flags == 1U && motor_state == 4U); check_gate(0U);
        command(0U, 0U, 0U, 1U); assert(abs_dtc_flags == 0U && motor_state == 0U);
        break;
    case 6: /* Unsigned timeout arithmetic across SysTick wrap. */
        tick = UINT32_MAX - 100U; command(0U, 0U, 0U, 0U);
        tick = 199U; AbsNodeS_MainFunction(); assert(abs_dtc_flags == 0U);
        tick = 200U; AbsNodeS_MainFunction(); assert(abs_dtc_flags == 1U);
        break;
    case 7: /* A feedback PDU contains measured speeds/state/sequence. */
        command(0U, 1U, 0U, 0U);
        tick = 100U; enc1 = 100U; enc2 = 200U; AbsNodeS_MainFunction();
        assert(feedback_count == 1U && feedback_len == 8U);
        /* Synthetic 1976.15 counts/rev, 67 mm diameter: 100 counts/100 ms ~11 cm/s. */
        assert(feedback[0] == 11U && feedback[1] == 0U && feedback[2] == 3U && feedback[3] == 0U);
        tick = 200U; AbsNodeS_MainFunction();
        assert(feedback_count == 2U && feedback[3] == 1U && abs_tx_main_ok == 2U);
        break;
    case 8: /* Reject null/short/oversized/wrong-route input at ComIf. */
    {
        uint8_t d[9] = { 1U };
        ComIf_RxIndication(0U, NULL, 5U); ComIf_RxIndication(0U, d, 3U);
        ComIf_RxIndication(0U, d, 9U); ComIf_RxIndication(99U, d, 5U);
        AbsNodeS_MainFunction(); assert(abs_rx_main_count == 0U);
        break;
    }
    case 9: /* Latest-value handoff intentionally consumes only newest. */
    {
        uint8_t a[8] = { 0U,0U,0U,0U,1U,0U,0U,0U }, b[8] = { 0xFFU,0x0FU,1U,0U,2U,0U,0U,0U };
        Protocol_Seal(0x121U,a,1U);Protocol_Seal(0x121U,b,1U);
        ComIf_RxIndication(0U,a,8U);ComIf_RxIndication(0U,b,8U);
        AbsNodeS_MainFunction(); AbsNodeS_MainFunction();
        assert(abs_rx_main_count == 1U && adc_raw_from_main == 4095U && motor_state == 3U);
        break;
    }
    case 10: /* Legacy frames are rejected by the versioned R2 contract. */
    {
        uint8_t d[4] = { 0U, 0U, 1U, 0U };
        ComIf_RxIndication(0U, d, 4U); AbsNodeS_MainFunction();
        assert(abs_rx_main_count == 0U && main_rx_seq_valid == 0U && motor_state == 4U);
        break;
    }
    case 11: /* A non-neutral startup never arms or triggers a stall fault. */
        for (uint8_t i = 0U; i < 6U; i++) { tick = (uint32_t)i * 100U; command(4095U, 0U, 0U, i); }
        assert(abs_dtc_flags == 0U && abs_motor_armed == 0U);
        assert(pwm_motor1 == 0U); check_gate(0U);
        break;
    case 12: /* Speed saturation and absolute reverse encoder delta. */
        tick = 100U; enc1 = 30000U; enc2 = (uint16_t)-100;
        command(0U, 0U, 0U, 0U);
        assert(wheel1_speed == 255U && wheel2_speed == 0U);
        break;
    case 13: /* Stationary encoder must cause a latched stall with output enabled. */
        command(0U, 0U, 0U, 0U);
        advance_commands(600U, 0U, 0U, 0U);
        assert(abs_motor_armed == 1U);
        advance_commands(6000U, 4095U, 0U, 0U);
#if ABS_MOTOR_OUTPUT_ENABLE
        assert(abs_dtc_flags == 2U && motor_state == 4U); check_gate(0U);
#else
        assert(abs_dtc_flags == 0U && abs_motor_phase == 2U);
        assert(pwm_motor1 > 0U); check_gate(0U);
#endif
        break;
    case 14: { /* Reverse: ramp down before changing direct input polarity. */
        command(0U, 0U, 0U, 0U);
        advance_commands(600U, 0U, 0U, 0U);
        advance_commands(220U, 4095U, 0U, 0U);
        assert(abs_motor_phase == 2U && pwm_motor1 > 0U);
        unsigned steps=0;
        while (abs_motor_phase != 4U && steps++ < 100U) {
            enc1++;advance_commands(20U,4095U,0U,1U);
            if (pwm_motor1) assert(actual_dir[1]==0U);
        }
        assert(abs_motor_phase == 4U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(480U, 4095U, 0U, 1U);
        assert(abs_motor_phase == 4U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(20U, 4095U, 0U, 1U);
        assert(abs_motor_phase == 5U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(20U, 4095U, 0U, 1U);
        assert(abs_motor_phase == 2U && pwm_motor1 > 0U); check_gate(pwm_motor1);
        break;
    }
    case 15: { /* Change direction during direct setup: remain unpowered. */
        command(0U, 0U, 0U, 0U);
        advance_commands(600U, 0U, 0U, 0U);
        advance_commands(60U, 4095U, 0U, 0U);
        assert(abs_motor_phase == 5U && pwm_motor1 == 0U);
        advance_commands(40U, 4095U, 0U, 1U);
        assert(abs_motor_phase == 4U && pwm_motor1 == 0U); check_gate(0U);
        unsigned steps=0;
        while (abs_motor_phase != 5U && steps++ < 50U) {
            advance_commands(20U,4095U,0U,1U);assert(pwm_motor1==0U);
        }
        assert(abs_motor_phase == 5U && pwm_motor1 == 0U); check_gate(0U);
        advance_commands(40U, 4095U, 0U, 0U);
        assert(abs_motor_phase == 4U && pwm_motor1 == 0U); check_gate(0U);
        break;
    }

    case 16: {
        uint8_t d[8]={0U,0U,0U,0U,0U,0U,0U,0U};Protocol_Seal(0x121U,d,1U);d[7]^=1U;
        ComIf_RxIndication(0U,d,8U);AbsNodeS_MainFunction();assert(abs_dtc_flags==4U);check_gate(0U);
        command(0U,0U,0U,1U);advance_commands(600U,0U,0U,0U);assert(abs_dtc_flags==0U && abs_motor_armed);check_gate(0U);break;
    }
    case 17: {
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);advance_commands(200U,3000U,0U,0U);assert(abs_motor_armed);
        uint8_t d[8]={0xB8U,0x0BU,0U,0U,0U,0U,0U,0U};Protocol_Seal(0x121U,d,2U);
        ComIf_RxIndication(0U,d,8U);AbsNodeS_MainFunction();assert(!abs_motor_armed && pwm_motor1==0U && abs_rx_main_lost<128U);check_gate(0U);break;
    }
    case 18: command(0U,0U,0U,1U);for(unsigned i=1U;i<=20U;i++) { tick=i*20U;command(0U,0U,0U,1U); }assert(abs_dtc_flags==1U && abs_rx_main_count==1U);check_gate(0U);break;
    case 19: command(0U,0U,0U,100U);for(unsigned i=1U;i<=20U;i++) { tick=i*20U;command(0U,0U,0U,99U); }assert(abs_dtc_flags==1U && abs_rx_main_count==1U);check_gate(0U);break;
    case 20: {
        uint8_t d[8]={0U,0U,0U,0U,1U,0U,0U,0U};Protocol_Seal(0x121U,d,1U);ComIf_RxIndication(0U,d,8U);
        tick=1000U;AbsNodeS_MainFunction();assert(abs_dtc_flags==1U && !abs_motor_armed);check_gate(0U);break;
    }
    case 21: command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        for(unsigned i=0U;i<300U;i++) { enc1++;advance_commands(20U,4095U,0U,0U); }
#if PHYSICAL_MOTOR_COUNT==2 && ABS_MOTOR_OUTPUT_ENABLE
        assert(abs_dtc_flags==2U);
#else
        assert(abs_dtc_flags==0U);
#endif
        break;
    case 22: command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
#if ABS_ENCODER_CALIBRATED
        assert(abs_motor_armed);
#else
        assert(!abs_motor_armed);
#endif
        break;
    case 23: {
        uint8_t d[8]={0};Protocol_Seal(0x121U,d,1U);d[7]^=1U;
        ComIf_RxIndication(0U,d,8U);AbsNodeS_MainFunction();assert(abs_dtc_flags==4U);
        command(0U,1U,0U,1U);advance_commands(700U,0U,1U,0U);
        assert(abs_dtc_flags==0U && !abs_motor_armed);check_gate(0U);
        advance_commands(600U,0U,0U,0U);assert(abs_motor_armed);check_gate(0U);break;
    }
    case 24: /* Low-end noise, held below start: zero relay transitions. */
        command(0U,0U,0U,0U); advance_commands(600U,0U,0U,0U);
        for (unsigned i=0;i<20;i++) {
            advance_commands(20U,60U,0U,0U);
            advance_commands(220U,140U,0U,0U);
        }
        assert(abs_motor_armed && pwm_motor1==0U && direction_changes==0U);
        assert(abs_dtc_flags==0U);check_gate(0U);break;
    case 25: { /* Neutral immediately sends direct IN1/IN2 to 00. */
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        advance_commands(300U,3000U,0U,0U);assert(pwm_motor1>0U);
        uint32_t before=direction_changes;
        (void)before;
        advance_commands(20U,0U,0U,0U);assert(pwm_motor1==0U);
        assert(actual_dir[0]==0U && actual_dir[1]==0U);
#if ABS_MOTOR_OUTPUT_ENABLE
        assert(direction_changes==before+1U);
#endif
        advance_commands(240U,3000U,0U,0U);assert(pwm_motor1>0U);
#if ABS_MOTOR_OUTPUT_ENABLE
        assert(direction_changes==before+2U);
#endif
        advance_commands(20U,0U,0U,0U);assert(!actual_dir[0] && !actual_dir[1]);
        break;
    }
    case 26: /* Neutral during setup requires a fresh start and setup guard. */
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        advance_commands(60U,3000U,0U,0U);assert(abs_motor_phase==5U);
        advance_commands(20U,0U,0U,0U);assert(!actual_dir[0] && !actual_dir[1]);
        advance_commands(60U,3000U,0U,0U);assert(abs_motor_phase==5U && pwm_motor1==0U);
        advance_commands(20U,3000U,0U,0U);assert(pwm_motor1>0U);break;
    case 27: { /* Real SWC map reaches distinct duty levels and configured cap. */
        uint16_t values[3]={1024U,2048U,4095U};uint16_t result[3];
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        for(unsigned level=0;level<3;level++) {
            for(unsigned i=0;i<350;i++) { enc1++;advance_commands(20U,values[level],0U,0U); }
            result[level]=pwm_motor1;
            assert(abs_dtc_flags==0U && pwm_motor1<=(35995U*ABS_PWM_MAX_PERCENT)/100U);
        }
        assert(result[0]<result[1] && result[1]<result[2]);
        assert(result[2]>=(35995U*ABS_PWM_MAX_PERCENT*99U)/10000U);
        advance_commands(20U,0U,0U,0U);assert(pwm_motor1==0U);check_gate(0U);break;
    }
    case 28: /* Brake immediately inhibits direct outputs. */
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        advance_commands(300U,3000U,0U,0U);advance_commands(20U,0U,0U,0U);
        advance_commands(20U,3000U,1U,0U);check_gate(0U);
        assert(!abs_motor_armed && !actual_dir[0] && !actual_dir[1]);break;
    case 29: /* After idle reversal, direct inputs stabilize before nonzero PWM. */
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        advance_commands(300U,3000U,0U,0U);advance_commands(20U,0U,0U,1U);
        assert(!actual_dir[0] && !actual_dir[1]);
        advance_commands(60U,3000U,0U,1U);assert(abs_motor_phase==4U && pwm_motor1==0U);
        advance_commands(500U,3000U,0U,1U);assert(abs_motor_phase==5U && pwm_motor1==0U);
        advance_commands(160U,3000U,0U,1U);assert(pwm_motor1>0U);break;
    case 30: /* Direct neutral and start qualification across tick wrap. */
        tick=UINT32_MAX-1000U;command(0U,0U,0U,0U);
        advance_commands(600U,0U,0U,0U);advance_commands(300U,3000U,0U,0U);
        assert(pwm_motor1>0U);advance_commands(20U,0U,0U,0U);
        advance_commands(500U,0U,0U,0U);check_gate(0U);
        assert(!actual_dir[0] && !actual_dir[1] && abs_dtc_flags==0U);break;
    case 31: /* Fault inhibits outputs; high throttle cannot restart. */
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        advance_commands(300U,3000U,0U,0U);advance_commands(20U,0U,0U,0U);
        tick+=301U;AbsNodeS_MainFunction();assert(abs_dtc_flags==1U);
        assert(!actual_dir[0] && !actual_dir[1] && pwm_motor1==0U);
        advance_commands(100U,3000U,0U,0U);assert(!abs_motor_armed);check_gate(0U);break;
    case 32:
        command(0U,0U,0U,0U);advance_commands(600U,0U,0U,0U);
        advance_commands(300U,3000U,0U,0U);advance_commands(20U,0U,0U,0U);
        advance_commands(600U,0U,0U,0U);assert(!actual_dir[0] && !actual_dir[1]);
        for(unsigned i=0;i<40;i++) { enc1++;advance_commands(20U,3000U,0U,1U);assert(pwm_motor1==0U); }
        assert(abs_motor_phase==4U);advance_commands(200U,3000U,0U,1U);assert(abs_motor_phase==5U);
        advance_commands(160U,3000U,0U,1U);assert(pwm_motor1>0U);break;
    case 33: diagnostic_available=TRUE;tick=1000U;command(0U,0U,0U,0U);assert(diag_logs>0U && feedback_count>0U);break;
    case 34: { /* PCB-BRINGUP-20261119: slow throttle ramp on a 2S battery (VM 7.0-8.4 V).
                  Motor model: the gearmotor only breaks away once the PWM duty exceeds
                  BREAKAWAY_PERCENT (1.8 V effective, the level validated at VM 12 V / 15 %,
                  needs about 25 % at 7.4 V). A free wheel that starts turning must never
                  be latched as DTC_MOTOR_NO_RESPONSE. */
        const uint32_t BREAKAWAY_PERCENT = 25U;
        uint8_t moved = 0U;
        command(0U, 0U, 0U, 0U);
        advance_commands(600U, 0U, 0U, 0U);
        assert(abs_motor_armed == 1U);
        for (uint32_t adc = 100U; adc <= 2000U; adc += 4U) {
            if ((uint32_t)pwm_motor1 * 100U >= 35995U * BREAKAWAY_PERCENT) { enc1 += 3U; moved = 1U; }
            advance_commands(ABS_MOTOR_CONTROL_PERIOD_MS, (uint16_t)adc, 0U, 0U);
            assert(abs_dtc_flags == 0U);
        }
#if ABS_MOTOR_OUTPUT_ENABLE
        assert(moved == 1U && motor_state != 4U);
#else
        (void)moved;
#endif
        assert(pwm_motor1 > 0U);
        break;
    }
    case 35: /* R2D142: a real stall at mid throttle (duty above ABS_STALL_MIN_PERCENT,
                encoder frozen) must still latch DTC_MOTOR_NO_RESPONSE and cut the output. */
        command(0U, 0U, 0U, 0U);
        advance_commands(600U, 0U, 0U, 0U);
        advance_commands(6000U, 2500U, 0U, 0U);
#if ABS_MOTOR_OUTPUT_ENABLE
        assert(abs_dtc_flags == 2U && motor_state == 4U && pwm_motor1 == 0U); check_gate(0U);
#else
        assert(abs_dtc_flags == 0U && pwm_motor1 > 0U);
#endif
        break;
    default: assert(0);
    }
    printf("PASS host case %u motor_output=%u\n", test, ABS_MOTOR_OUTPUT_ENABLE);
    return 0;
}
