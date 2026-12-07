#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "EcuM.h"
#include "BuzzerIf.h"
#include "Dio.h"
#include "AccelIf.h"
#include "BswM.h"
#include "OsIf.h"

static int fail_init;
static unsigned high_writes, delays, last_delay, requests, failure_logs;
static Dio_LevelType pin;
static unsigned cases;
uint32 OsIf_GetTimeMs(void) { return 10U; }
void OsIf_DelayMs(uint32 ms)
{
    delays++;last_delay=ms;

}
void Det_Print(const char *text) { (void)text; }
void Det_Printf(const char *format, ...)
{
    if (strstr(format,"MPU6050 INIT FAIL") != NULL) { failure_logs++; }
}
void Dio_WriteChannel(Dio_ChannelType channel,Dio_LevelType value)
{
    assert(channel==DIO_CHANNEL_BUZZER);pin=value;
    if (value==STD_HIGH) { high_writes++; }
}
Std_ReturnType AccelIf_Init(void) { return fail_init ? E_NOT_OK : E_OK; }
void AccelIf_GetStatus(AccelIf_StatusType *status)
{
    memset(status,0,sizeof(*status));status->who_am_i=0x68U;
}
void BswM_RequestMode(BswM_StateType state)
{
    assert(state==BSWM_STATE_RUN);requests++;
}
static void quiet(void)
{
    assert(high_writes==0U);
#if AIRBAG_BUZZER_OUTPUT_ENABLE
    assert(pin==STD_LOW);
#endif
}
int main(int argc, char **argv)
{
    /* Explicitly prove link-only mocks cannot silently qualify EcuM_Init. */
    if ((argc == 2) && (strcmp(argv[1], "--unexpected-init") == 0)) {
        EcuM_Init();
        assert(!"out-of-scope EcuM_Init must fail fast");
    }
    assert(argc == 1);
    EcuM_StartupTwo();quiet();cases++;
    assert(delays==0U);cases++;
    assert(requests==1U);cases++;
    /* A software startup/reinit also stops any old pattern immediately. */
    (void)BuzzerIf_SetAlarm(TRUE);high_writes=0U;
    EcuM_StartupTwo();quiet();cases++;
    fail_init=1;delays=last_delay=requests=failure_logs=0U;
    EcuM_StartupTwo();
    quiet();cases++;
    assert(delays==0U && last_delay==0U);cases++;
    assert(requests==1U && failure_logs==0U);cases++;
    fail_init=0;
    (void)BuzzerIf_SetAlarm(TRUE);
#if AIRBAG_BUZZER_OUTPUT_ENABLE
    assert(pin==STD_HIGH);
#else
    assert(high_writes==0U);
#endif
    cases++;
    printf("HOST_STARTUP_QUIET_PASS=%u OUT=%u\n",cases,AIRBAG_BUZZER_OUTPUT_ENABLE);
    return 0;
}
