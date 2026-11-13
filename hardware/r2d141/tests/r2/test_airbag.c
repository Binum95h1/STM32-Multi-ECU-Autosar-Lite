/* Real Airbag SWC, RTE, AccelIf, BuzzerIf and ComIf; mocked I2C/CAN/time/DIO. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "AirbagS.h"
#include "AccelIf.h"
#include "ComIf.h"
#include "I2c.h"
#include "Dio.h"
#include "CanIf.h"
#include "PduR.h"
#include "Uart.h"
#include "Project_Protocol.h"
static uint32 tick,delays,io_time;
static uint8 regs[128],address=0x68U,wrong_id,fail_io,fail_burst,fail_write,ignore_write,no_data;
static sint16 rawx,rawy,rawz=4096;
static uint8 frame[8],buzzer;
static uint32 packets;
static Std_ReturnType can_result=E_OK;

static unsigned diagnostic_logs, tx_logs, rejected_logs;
static boolean diagnostic_available;
void Det_VPrintf(const char *format, va_list args)
{
    char message[1024];
    const int length = vsnprintf(message, sizeof(message), format, args);
    assert(length >= 0 && length <= 224);
    if (strstr(message, "[AIR TX MAIN]") != NULL) {
        unsigned bytes[8];
        const char *raw = strstr(message, "RAW=");
        assert(strstr(message, "ID=0x111 DLC=8") && raw);
        assert(sscanf(raw, "RAW=%x %x %x %x %x %x %x %x", &bytes[0], &bytes[1],
                      &bytes[2], &bytes[3], &bytes[4], &bytes[5], &bytes[6], &bytes[7]) == 8);
        for (unsigned i = 0; i < 8; i++) assert(bytes[i] == frame[i]);
        assert(strstr(message, can_result == E_OK ? "RESULT=ENQUEUE" : "RESULT=REJECTED"));
        tx_logs++;
        if (can_result != E_OK) rejected_logs++;
    }
    if (strstr(message, "[AIR CAN]") != NULL) {
        assert(strstr(message, "EWGF=") && strstr(message, "EPVF="));
        assert(strstr(message, "ID=0x213") && strstr(message, "STATE="));
        diagnostic_logs++;
    }
}

const I2c_ConfigType I2c_Config={0U};
uint32 OsIf_GetTimeMs(void) { return tick; }
void OsIf_DelayMs(uint32 ms) { delays+=ms;tick+=ms; }
void Det_Print(const char *s) { (void)s; }
void Det_VPrintf(const char *s, va_list a);
void Uart_GetStats(Uart_Stats *s) { (void)memset(s,0,sizeof(*s)); }
uint8 SystemHealth_GetSession(void) { return 9U; }
uint32 SystemHealth_GetCycleMaxMs(void) { return 0U; }
void I2c_Init(const I2c_ConfigType *c) { (void)c; }
Std_ReturnType I2c_ReadReg(uint8 a,uint8 r,uint8 *out)
{
    if(fail_io || a!=address) return E_NOT_OK;
    *out=(r==0x75U)?(wrong_id?0U:0x68U):(r==0x3AU)?((no_data || !(regs[0x38U]&1U))?0U:1U):regs[r];return E_OK;
}
Std_ReturnType I2c_WriteReg(uint8 a,uint8 r,uint8 value)
{
    if(fail_io || fail_write || a!=address) return E_NOT_OK;
    if(!ignore_write) regs[r]=value;
    return E_OK;
}
Std_ReturnType I2c_ReadRegMulti(uint8 a,uint8 r,uint8 *b,uint8 n)
{
    if(fail_io || fail_burst || a!=address || r!=0x3BU || n!=6U) return E_NOT_OK;
    tick+=io_time;
    sint16 data[3]={rawx,rawy,rawz};
    for(unsigned i=0U;i<3U;i++) { b[2U*i]=(uint8)((uint16)data[i]>>8U);b[2U*i+1U]=(uint8)data[i]; }
    return E_OK;
}
void Dio_WriteChannel(Dio_ChannelType channel,Dio_LevelType level) { (void)channel;buzzer=(uint8)level; }
Std_ReturnType PduR_ComTransmit(PduIdType id,const PduInfoType *p)
{
    if(id==PDUR_PDU_AIRBAG_DEPLOY_FLAG) { assert(p->SduLength==8U);assert(Protocol_Valid(0x111U,p->SduDataPtr,8U));(void)memcpy(frame,p->SduDataPtr,8U);packets++; }
    return can_result;
}
Std_ReturnType CanIf_GetDebugStatus(uint8 c,Can_DebugStatusType *s) {
    (void)c;
    if (!diagnostic_available) return E_NOT_OK;
    (void)memset(s, 0, sizeof(*s));
    return E_OK;
}
static void step(void) { AirbagS_MainFunction();tick+=50U; }
static void run(unsigned count) { for(unsigned i=0U;i<count;i++) step(); }
static void ready(void) { run(30U);assert(frame[2]==SENSOR_HEALTHY && frame[0]==0U); }
int main(int argc,char **argv)
{
    assert(argc==2);unsigned test=(unsigned)strtoul(argv[1],NULL,10);
    if(test==13U || test==16U) tick=0xFFFFFFFFUL-800U;
    if(test==2U) address=0x69U;
    (void)AccelIf_Init();AirbagS_Init();ComIf_Init();
    switch(test) {
    case 1: step();assert(frame[2]==SENSOR_INITIALIZING);ready();assert(delays==0U);break;
    case 2: { ready();AccelIf_StatusType s;AccelIf_GetStatus(&s);assert(s.address==0x69U && s.who_am_i==0x68U);break; }
    case 3: wrong_id=1U;run(40U);assert(frame[2]==SENSOR_INIT_FAULT && packets==40U && !buzzer);break;
    case 4: fail_write=1U;run(40U);assert(frame[2]==SENSOR_INIT_FAULT && packets==40U);break;
    case 5: fail_io=1U;run(40U);assert(!buzzer && frame[0]==0U && packets==40U && delays==0U);break;
    case 6: ready();rawz=0;rawx=10240;step();assert(frame[0]==0U);rawx=10244;step();assert(frame[0]==1U);break;
    case 7: { ready();rawx=-32768;rawy=32767;rawz=0;AccelIf_AxesMgType a;assert(AccelIf_ReadAxesMg(&a)==E_OK);assert(a.x==-8000 && a.y==8000);break; }
    case 8: ready();fail_burst=1U;step();assert(frame[2]==SENSOR_READ_FAULT && frame[0]==0U && !buzzer);run(25U);assert(frame[2]!=SENSOR_HEALTHY && packets==56U);break;
    case 9: ready();fail_burst=1U;step();fail_burst=0U;run(50U);assert(frame[2]==SENSOR_HEALTHY && frame[0]==0U);break;
    case 10: ready();rawx=15000;step();assert(frame[0]==1U);fail_burst=1U;step();assert(frame[0]==1U && frame[2]==SENSOR_READ_FAULT);rawx=0;fail_burst=0U;run(50U);assert(frame[0]==1U && frame[2]==SENSOR_HEALTHY);break;
    case 11: ready();no_data=1U;run(5U);assert(frame[2]==SENSOR_STALE && frame[0]==0U && !buzzer);break;
    case 12: ready();no_data=1U;run(5U);no_data=0U;step();assert(frame[2]==SENSOR_RECOVERING);step();assert(frame[2]==SENSOR_RECOVERING);step();assert(frame[2]==SENSOR_HEALTHY);break;
    case 13: ready();no_data=1U;run(5U);assert(frame[2]==SENSOR_STALE);break;
    case 14: { ready();uint8 seq=ComIf_GetDeploySeqCounter();can_result=E_NOT_OK;step();assert(ComIf_GetDeploySeqCounter()==seq && ComIf_GetDeployTxFailCount()>0U);can_result=E_OK;step();assert(ComIf_GetDeploySeqCounter()==(uint8)(seq+1U));break; }
    case 15: ready();assert(frame[5]==9U && frame[6]==2U && frame[4]==0U);frame[3]^=1U;assert(!Protocol_Valid(0x111U,frame,8U));break;
    case 16: ready();rawx=15000;uint32 start=tick;(void)start;step();
#if AIRBAG_BUZZER_OUTPUT_ENABLE
        assert(buzzer);tick=start+100U;AirbagS_MainFunction();assert(!buzzer);tick=start+200U;AirbagS_MainFunction();assert(buzzer);
#else
        assert(!buzzer);
#endif
        break;
    case 17: run(40U);assert(delays==0U && packets==40U);break;
    case 18: ignore_write=1U;run(40U);assert(frame[2]==SENSOR_INIT_FAULT);break;
    case 19: { ready();rawx=4096;rawy=0;rawz=0;AccelIf_AxesMgType a;assert(AccelIf_ReadAxesMg(&a)==E_OK && a.x==1000);break; }
    case 20: { ready();AccelIf_StatusType a;AccelIf_GetStatus(&a);assert(a.sample_count>0U && a.ready && a.sample_seen);break; }
    case 21: ready();rawz=0;rawx=-10240;step();assert(frame[0]==0U);rawx=-10244;step();assert(frame[0]==1U);break;
    case 22: ready();assert(AccelIf_ReadAxesMg(NULL_PTR)==E_NOT_OK);break;
    case 23: { ready();AccelIf_StatusType a;do { step();AccelIf_GetStatus(&a); } while((a.sample_count%20U)!=0U);regs[0x1CU]=0U;step();assert(frame[2]==SENSOR_INIT_FAULT);break; }
    case 24: ready();io_time=1U;step();assert(frame[2]==SENSOR_HEALTHY && frame[4]<15U);break;
    case 25: ready();assert(regs[0x38U]==1U);break;
    case 26: ready();tick=10000U;step();assert(frame[2]==SENSOR_READ_FAULT && frame[0]==0U);tick=15000U;run(30U);assert(frame[2]==SENSOR_HEALTHY && frame[0]==0U);break;
    case 27: ready();rawx=15000;step();assert(frame[0]==1U);rawx=0;tick=10000U;step();assert(frame[0]==1U && frame[2]==SENSOR_READ_FAULT);tick=15000U;run(30U);assert(frame[0]==1U && frame[2]==SENSOR_HEALTHY);break;
    case 28: diagnostic_available=TRUE;ready();assert(diagnostic_logs>0U && tx_logs>0U);can_result=E_NOT_OK;run(25U);assert(rejected_logs>0U);break;
    default:assert(0);
    }
    printf("PASS Airbag R2 case=%u buzzer_out=%u\n",test,AIRBAG_BUZZER_OUTPUT_ENABLE);return 0;
}
