#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "Project_Protocol.h"
#include "PeerMonitor.h"
#include "Uart.h"
#include "Det.h"
#include "SystemHealth.h"
static uint32 tick;static char capture[100000];static unsigned count;static boolean in_isr;
uint32 OsIf_GetTimeMs(void) { return tick; }
void UartHost_WriteByte(uint8 b) { assert(count<sizeof(capture)-1U);capture[count++]=(char)b;capture[count]='\0'; }
boolean UartHost_InInterrupt(void) { return in_isr; }
static void drain(void) { Uart_Stats s;do { USART2_IRQHandler();Uart_GetStats(&s); } while(s.queuedBytes); }
int main(void)
{
    unsigned checks=0U;
    assert(Protocol_Crc16("123456789",9U)==0x29B1U);checks++;
    for(unsigned session=0U;session<256U;session++) {
        uint8 d[8]={0xBCU,0x0AU,0U,1U,(uint8)session,0U,0U,0U};Protocol_Seal(0x121U,d,(uint8)session);assert(Protocol_Valid(0x121U,d,8U));checks++;
        for(unsigned bit=0U;bit<64U;bit++) { d[bit/8U]^=(uint8)(1U<<(bit%8U));assert(!Protocol_Valid(0x121U,d,8U));d[bit/8U]^=(uint8)(1U<<(bit%8U));checks++; }
        assert(!Protocol_Valid(0x122U,d,8U));checks++;
    }
    assert(!Protocol_Valid(0x121U,NULL_PTR,8U));checks++;
    PeerMonitor p;Peer_Init(&p);assert(!Peer_Healthy(&p,0U,500U));checks++;
    assert(Peer_Receive(&p,254U,1U,0U,500U)==PEER_FIRST);assert(Peer_Receive(&p,255U,1U,50U,500U)==PEER_PROGRESS);assert(Peer_Receive(&p,0U,1U,100U,500U)==PEER_PROGRESS);assert(p.gaps==0U && Peer_Healthy(&p,100U,500U));checks++;
    assert(Peer_Receive(&p,3U,1U,150U,500U)==PEER_PROGRESS && p.gaps==2U);checks++;
    assert(Peer_Receive(&p,3U,1U,200U,500U)==PEER_DUPLICATE && p.lastTick==150U);checks++;
    assert(Peer_Healthy(&p,649U,500U) && !Peer_Healthy(&p,650U,500U));checks++;
    assert(Peer_Receive(&p,0U,2U,210U,500U)==PEER_RESTART && p.restarts==1U && p.gaps==2U && !Peer_Healthy(&p,210U,500U));checks++;
    assert(Peer_Receive(&p,1U,2U,260U,500U)==PEER_PROGRESS);assert(Peer_Receive(&p,2U,2U,310U,500U)==PEER_PROGRESS);assert(Peer_Healthy(&p,310U,500U));checks++;
    Peer_Invalidate(&p);assert(!Peer_Healthy(&p,310U,500U));checks++;
    Peer_Init(&p);(void)Peer_Receive(&p,100U,1U,0U,500U);
    for(uint32 time=500U;time<=1000U;time+=50U) assert(Peer_Receive(&p,0U,1U,time,500U)==PEER_REJECT);
    assert(p.lastTick==0U);checks++;
    assert(Peer_Receive(&p,1U,1U,1050U,500U)==PEER_RESYNC && p.resyncs==1U && p.gaps==0U);checks++;
    Peer_Init(&p);(void)Peer_Receive(&p,0U,1U,0xFFFFFFFFUL-100U,500U);(void)Peer_Receive(&p,1U,1U,0xFFFFFFFFUL-50U,500U);(void)Peer_Receive(&p,2U,1U,0U,500U);assert(Peer_Healthy(&p,499U,500U) && !Peer_Healthy(&p,500U,500U));checks++;
    Uart_Init();char a[1000],b[1100];(void)memset(a,'A',sizeof(a));(void)memset(b,'B',sizeof(b));assert(Uart_QueueRecord(a,sizeof(a))==E_OK);assert(Uart_QueueRecord(b,sizeof(b))==E_NOT_OK);drain();assert(count==1000U);for(unsigned i=0U;i<count;i++) assert(capture[i]=='A');checks++;
    Uart_Stats us;Uart_GetStats(&us);assert(us.droppedRecords==1U && us.droppedBytes==1100U && us.highWater==1000U);checks++;
    Uart_Init();count=0U;Det_Init();Det_Printf("[TEST] VALUE=%u",42U);drain();assert(strstr(capture,"@R2|M|0|0|[TEST] VALUE=42|")==capture);char *last=strrchr(capture,'|');unsigned crc;assert(last && sscanf(last+1,"%x",&crc)==1 && crc==Protocol_Crc16(capture,(uint16)(last-capture)));checks++;
    for(unsigned i=0U;i<100U;i++) { tick++;Det_Printf("[WRAP] N=%u",i);drain(); }Uart_GetStats(&us);assert(!us.droppedRecords);checks++;
    unsigned old=count;in_isr=TRUE;Det_Printf("FORBIDDEN_ISR");in_isr=FALSE;drain();assert(count==old && Det_GetRejectedIsrCount()==1U);checks++;
    Det_Printf("%0300u",1U);drain();assert(Det_GetTruncatedCount()==1U && strstr(capture,"FORMAT_TRUNCATED"));checks++;
    Det_Print("one\r\ntwo\nthree");drain();assert(strstr(capture,"|one|") && strstr(capture,"|two|") && strstr(capture,"|three|"));checks++;
    printf("COMMON_PROTOCOL_PEER_UART_PASS=%u\n",checks);return 0;
}
