/* Real Main SWC/RTE/ComIf/PduR/CanIf; deterministic time, inputs and MCAL. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "MainNodeS.h"
#include "MainNodeS_Internal.h"
#include "ComIf.h"
#include "CanIf.h"
#include "PduR.h"
#include "Can.h"
#include "Dio.h"
#include "SchM.h"
#include "Uart.h"
#include "Project_Protocol.h"
static uint32 tick,adc;
static boolean adc_ok=TRUE;
boolean Adc_IsHealthy(void) { return adc_ok; }
static uint8 brake,dir,air_seq,abs_seq,air_session=1U,abs_session=1U;
static uint8 captured[8];static uint16 captured_id;

static unsigned diag_logs;
static boolean diagnostic_available;
void Det_VPrintf(const char *format, va_list args)
{
    char message[1024];
    const int length = vsnprintf(message, sizeof(message), format, args);
    assert(length >= 0 && length <= 224);
    if (strstr(message, "[CAN DIAG]") != NULL && strstr(message, "GetDebugStatus FAIL") == NULL) {
        assert(strstr(message, "NODE=MAIN") && strstr(message, "ID=0x211"));
        assert(strstr(message, "LEC=0") && strstr(message, "TEC=0") && strstr(message, "REC=0"));
        assert(strstr(message, "EWGF=0") && strstr(message, "EPVF=0") && strstr(message, "BOFF=0"));
        diag_logs++;
    }
    if (strstr(message, "[MAIN TX ABS]") != NULL) {
        unsigned raw[8];
        const char *start = strstr(message, "RAW=");
        assert(strstr(message, "DLC=8") && strstr(message, "TX_ENQUEUE="));
        assert(strstr(message, "TX_OK=") == NULL && start != NULL);
        assert(sscanf(start + 4, "%x %x %x %x %x %x %x %x",
                      &raw[0], &raw[1], &raw[2], &raw[3],
                      &raw[4], &raw[5], &raw[6], &raw[7]) == 8);
        assert(captured_id == 0x121U);
        for (unsigned i = 0U; i < 8U; i++) assert(raw[i] == captured[i]);
    }
}

uint32 Adc_Read(void) { return adc; }
uint8 Dio_ReadChannel(Dio_ChannelType id) { return id==DIO_CHANNEL_BRAKE_SW?brake:dir; }
uint32 OsIf_GetTimeMs(void) { return tick; }
void OsIf_DelayMs(uint32 ms) { tick+=ms; }
void Det_Print(const char *s) { (void)s; }
void Det_VPrintf(const char *s, va_list a);
Std_ReturnType Det_ReportError(uint16 a,uint8 b,uint8 c,uint8 d) { (void)a;(void)b;(void)c;(void)d;return E_OK; }
void Uart_GetStats(Uart_Stats *s) { (void)memset(s,0,sizeof(*s)); }
uint8 SystemHealth_GetSession(void) { return 7U; }
uint32 SystemHealth_GetCycleMaxMs(void) { return 0U; }
static boolean lcd_ready = TRUE, lcd_fail_data;
static char lcd_screen[2][LCD_ROW_LEN];
static unsigned lcd_row, lcd_col, lcd_writes, can_writes;
void LcdIf_Init(void) { }
void LcdIf_Service(void) { }
boolean LcdIf_IsReady(void) { return lcd_ready; }
void LcdIf_Clear(void) { }
void LcdIf_SetCursor(int r, int c)
{
    assert(lcd_ready && r >= 0 && r < 2 && c >= 0 && (unsigned)c < LCD_ROW_LEN);
    lcd_row = (unsigned)r;
    lcd_col = (unsigned)c;
}
void LcdIf_SendString(const char *s)
{
    assert(lcd_ready && s[0] != '\0' && s[1] == '\0');
    if (lcd_fail_data) {
        lcd_fail_data = FALSE;
        lcd_ready = FALSE;
        return;
    }
    lcd_screen[lcd_row][lcd_col] = s[0];
    lcd_writes++;
}
Can_ReturnType Can_Write(Can_HwHandleType h,const Can_PduType *p)
{ (void)h;can_writes++;assert(p->length==8U);captured_id=p->id;(void)memcpy(captured,p->sdu,8U);return CAN_OK; }
Std_ReturnType Can_GetDebugStatus(uint8 id,Can_DebugStatusType *s) { (void)id;if(!diagnostic_available)return E_NOT_OK;(void)memset(s,0,sizeof(*s));s->controllerMode=CAN_CS_STARTED;return E_OK; }
void MainNodeS_SendCommandToAbs(void);
void MainNodeS_UpdateLcd(void);
void MainNodeS_UpdateDisplaySpeed(void);
static void air_packet(uint8 health,uint8 deploy,uint8 age)
{
    uint8 d[8]={deploy,air_seq++,health,0U,age,0U,0U,0U};Protocol_Seal(0x111U,d,air_session);CanIf_RxIndication(0U,0x111U,d,8U);
}
static void abs_packet(uint8 speed,uint8 state,uint8 faults)
{
    uint8 d[8]={speed,20U,state,abs_seq++,faults,0U,0U,0U};Protocol_Seal(0x122U,d,abs_session);CanIf_RxIndication(0U,0x122U,d,8U);
}
static void step(uint8 peers,uint8 health,uint8 deploy,uint8 speed,uint8 state,uint8 faults)
{
    if(peers&1U) air_packet(health,deploy,0U);
    if(peers&2U) abs_packet(speed,state,faults);
    MainNodeS_MainFunction();
}
static void run(uint32 ms,uint8 peers,uint8 health,uint8 deploy)
{ for(uint32 i=0U;i<ms;i+=20U) { tick+=20U;step(peers,health,deploy,0U,0U,0U); } }
static MainNodeS_Status status(void) { MainNodeS_Status s;MainNodeS_GetStatus(&s);return s; }
static void ready(void) { run(700U,3U,SENSOR_HEALTHY,0U);assert(status().reasons==0U && status().armed); }
static void stopped(void)
{ MainNodeS_SendCommandToAbs();assert(captured_id==0x121U && Protocol_Valid(0x121U,captured,8U));assert(captured[0]==0U && captured[1]==0U && captured[2]==1U); }
int main(int argc,char **argv)
{
    assert(argc==2);unsigned test=(unsigned)strtoul(argv[1],NULL,10);
    if(test==19U) tick=0xFFFFFFFFUL-200U;
    SchM_Init();CanIf_Init(&CanIf_Config);PduR_Init(&PduR_Config);ComIf_Init();MainNodeS_Init();
    switch(test) {
    case 1: assert(status().reasons&(MAIN_STOP_AIRBAG_LINK|MAIN_STOP_ABS_LINK));stopped();break;
    case 2: run(700U,2U,SENSOR_HEALTHY,0U);assert(status().reasons&MAIN_STOP_AIRBAG_LINK);stopped();break;
    case 3: run(700U,1U,SENSOR_HEALTHY,0U);assert(status().reasons&MAIN_STOP_ABS_LINK);MainNodeS_UpdateLcd();assert(strstr(lcd_row1,"---"));stopped();break;
    case 4: ready();MainNodeS_SendCommandToAbs();assert(captured[2]==0U && captured[5]==7U);break;
    case 5: adc=3000U;run(1000U,3U,SENSOR_HEALTHY,0U);assert(!status().armed);stopped();adc=0U;ready();adc=3000U;MainNodeS_SendCommandToAbs();assert((captured[0]|((uint16)captured[1]<<8U))==3000U && captured[2]==0U);break;
    case 6: ready();adc=3000U;run(520U,2U,SENSOR_HEALTHY,0U);assert(status().reasons&MAIN_STOP_AIRBAG_LINK);stopped();break;
    case 7: ready();run(520U,1U,SENSOR_HEALTHY,0U);assert(status().reasons&MAIN_STOP_ABS_LINK);MainNodeS_UpdateLcd();assert(strstr(lcd_row1,"---"));stopped();break;
    case 8: {
        ready();uint8 d[8]={0U,air_seq++,SENSOR_HEALTHY,0U,0U,0U,0U,0U};Protocol_Seal(0x111U,d,air_session);d[7]^=1U;CanIf_RxIndication(0U,0x111U,d,8U);MainNodeS_MainFunction();assert(status().reasons&MAIN_STOP_PROTOCOL);stopped();ready();break;
    }
    case 9: { uint8 d[2]={0U,1U};CanIf_RxIndication(0U,0x111U,d,2U);MainNodeS_MainFunction();assert(ComIf_GetRejectedCount()==1U);stopped();break; }
    case 10: { uint8 d[8]={0U,0U,1U,0U,0U,0U,1U,0U};d[7]=Protocol_Crc8(0x111U,d,7U);CanIf_RxIndication(0U,0x111U,d,8U);MainNodeS_MainFunction();assert(status().reasons&MAIN_STOP_PROTOCOL);stopped();break; }
    case 11: ready();for(uint8 h=0U;h<=5U;h++) if(h!=SENSOR_HEALTHY) { run(100U,3U,h,0U);assert(status().reasons&MAIN_STOP_SENSOR);stopped(); }break;
    case 12: ready();air_packet(SENSOR_HEALTHY,0U,15U);MainNodeS_MainFunction();assert(status().reasons&MAIN_STOP_SENSOR);stopped();break;
    case 13: ready();adc=2000U;run(100U,3U,SENSOR_HEALTHY,1U);assert(status().reasons&MAIN_STOP_COLLISION);stopped();run(700U,3U,SENSOR_HEALTHY,0U);assert(!status().armed);stopped();adc=0U;ready();break;
    case 14: ready();air_session=2U;air_seq=0U;step(3U,SENSOR_HEALTHY,0U,0U,0U,0U);assert(status().airRestarts==1U && status().airGaps==0U);stopped();break;
    case 15: ready();for(unsigned i=0U;i<30U;i++) { tick+=20U;air_seq--;step(3U,SENSOR_HEALTHY,0U,0U,0U,0U); }assert(status().reasons&MAIN_STOP_AIRBAG_LINK);assert(status().airDuplicates>=25U);stopped();break;
    case 16: ready();tick+=20U;step(3U,SENSOR_HEALTHY,0U,0U,4U,2U);assert(status().reasons&MAIN_STOP_DRIVE_FAULT);stopped();break;
    case 17: ready();run(520U,1U,SENSOR_READ_FAULT,0U);assert((status().reasons&(MAIN_STOP_SENSOR|MAIN_STOP_ABS_LINK))==(MAIN_STOP_SENSOR|MAIN_STOP_ABS_LINK));run(80U,1U,SENSOR_HEALTHY,0U);assert(status().reasons&MAIN_STOP_ABS_LINK);stopped();break;
    case 18: { ready();uint8 d[8]={0U,0U,5U,abs_seq++,0U,0U,0U,0U};Protocol_Seal(0x122U,d,abs_session);CanIf_RxIndication(0U,0x122U,d,8U);MainNodeS_MainFunction();assert(status().reasons&MAIN_STOP_PROTOCOL);stopped();break; }
    case 19: ready();run(520U,2U,SENSOR_HEALTHY,0U);assert(status().reasons&MAIN_STOP_AIRBAG_LINK);stopped();break;
    case 20: ready();air_packet(SENSOR_HEALTHY,0U,0U);abs_packet(0U,0U,0U);tick+=600U;MainNodeS_MainFunction();assert(status().reasons&MAIN_STOP_AIRBAG_LINK);stopped();break;
    case 21: ready();for(unsigned i=0U;i<30U;i++) { tick+=20U;air_seq-=2U;step(3U,SENSOR_HEALTHY,0U,0U,0U,0U);air_seq++; }assert(status().reasons&MAIN_STOP_AIRBAG_LINK);stopped();break;
    case 22: ready();step(3U,SENSOR_HEALTHY,2U,0U,0U,0U);assert(status().reasons&MAIN_STOP_PROTOCOL);stopped();break;
    case 23: ready();step(3U,SENSOR_HEALTHY,0U,6U,1U,0U);for(unsigned i=0U;i<50U;i++) MainNodeS_UpdateDisplaySpeed();
#if PHYSICAL_MOTOR_COUNT==1
        assert(speed_display==6U);
#else
        assert(speed_display==13U);
#endif
        break;
    case 24: ready();adc=4095U;brake=1U;MainNodeS_SendCommandToAbs();stopped();brake=0U;MainNodeS_SendCommandToAbs();stopped();adc=0U;ready();break;
    case 25: run(800U,3U,SENSOR_HEALTHY,0U);adc_ok=FALSE;step(3U,SENSOR_HEALTHY,0U,0U,0U,0U);assert(status().reasons&MAIN_STOP_ADC);stopped();break;
    case 26: {
        ready();
        assert(lcd_writes > 0U);
        lcd_fail_data = TRUE;
        run(400U,3U,SENSOR_HEALTHY,1U);
        assert(!lcd_ready);
        unsigned before_lcd = lcd_writes;
        unsigned before_can = can_writes;
        run(200U,3U,SENSOR_HEALTHY,1U);
        assert(lcd_writes == before_lcd && can_writes > before_can);
        assert(status().reasons & MAIN_STOP_COLLISION);
        stopped();

        /* A reinitialized controller has lost every displayed character. */
        (void)memset(lcd_screen, ' ', sizeof(lcd_screen));
        lcd_ready = TRUE;
        run(1000U,3U,SENSOR_HEALTHY,1U);
        assert(lcd_writes == before_lcd + 2U * LCD_ROW_LEN);
        assert(memcmp(lcd_screen[0], lcd_row0, LCD_ROW_LEN) == 0);
        assert(memcmp(lcd_screen[1], lcd_row1, LCD_ROW_LEN) == 0);
        stopped();
        break;
    }
    case 27: diagnostic_available=TRUE;ready();run(1200U,3U,SENSOR_HEALTHY,0U);assert(diag_logs>0U);break;
    default: assert(0);
    }
    printf("PASS Main R2 case=%u motors=%u\n",test,PHYSICAL_MOTOR_COUNT);return 0;
}
