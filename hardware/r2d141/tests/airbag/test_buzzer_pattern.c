#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "BuzzerIf.h"
#include "Dio.h"
#include "OsIf.h"
#include "Project_Cfg.h"

static uint32 now;
static unsigned writes;
static unsigned cases;
static Dio_LevelType pin;
uint32 OsIf_GetTimeMs(void) { return now; }
void Dio_WriteChannel(Dio_ChannelType channel, Dio_LevelType value)
{
    assert(channel == DIO_CHANNEL_BUZZER);
    pin = value;
    writes++;
}
static void expect(boolean requested)
{
#if AIRBAG_BUZZER_OUTPUT_ENABLE
    assert(pin == (requested ? STD_HIGH : STD_LOW));
#else
    (void)requested;
    assert(writes == 0U);
#endif
}
static void step(uint32 tick, boolean active, boolean output)
{
    now = tick;
    assert(BuzzerIf_SetAlarm(active) == E_OK);
    expect(output);
}
static void pass(void) { cases++; }
int main(void)
{
    const uint32 on = AIRBAG_BUZZER_ON_MS;
    const uint32 off = AIRBAG_BUZZER_OFF_MS;
    const uint32 period = on + off;
    const uint32 start = 12345U;
    step(0U, FALSE, FALSE); pass();
    step(start, TRUE, TRUE); pass();
    step(start + on - 1U, TRUE, TRUE); pass();
    step(start + on, TRUE, FALSE); pass();
    step(start + period - 1U, TRUE, FALSE); pass();
    step(start + period, TRUE, TRUE); pass();
    step(start + period + on, TRUE, FALSE); pass();
    step(start + 8U * period + on + 1U, TRUE, FALSE); pass();
    step(start + 9U * period, TRUE, TRUE); pass();
    step(start + 9U * period + 1U, FALSE, FALSE); pass();
    step(start + 9U * period + 2U, TRUE, TRUE); pass();
    step(start + 9U * period + 3U, FALSE, FALSE); pass();
    /* Repeated requests cannot restart the on phase at every 50 ms call. */
    const uint32 frequent = 100000U;
    step(frequent, TRUE, TRUE);
    for (uint32 dt = 0U; dt < 20U * period; dt += 37U) {
        step(frequent + dt, TRUE, ((dt % period) < on) ? TRUE : FALSE);
    }
    pass();
    step(frequent + 20U * period, FALSE, FALSE);
    const uint32 wrap_start = UINT32_MAX - 100U;
    step(wrap_start, TRUE, TRUE);
    step(wrap_start + on, TRUE, FALSE);
    step(wrap_start + period, TRUE, TRUE);
    step(wrap_start + period + on, TRUE, FALSE); pass();
    step(5000U, FALSE, FALSE);
    assert(BuzzerIf_Set(TRUE) == E_OK); expect(TRUE);
    assert(BuzzerIf_Set(FALSE) == E_OK); expect(FALSE); pass();
    /* Frequent servicing remains correct over multiple full tick wraps. */
    step(0U, FALSE, FALSE); step(0U, TRUE, TRUE);
    const uint32 jump = 1000000000U;
    for (uint64_t elapsed = jump; elapsed <= 10000000000ULL; elapsed += jump) {
        step((uint32)elapsed, TRUE, ((elapsed % period) < on) ? TRUE : FALSE);
    }
    pass();
    step(now, FALSE, FALSE); pass();
    printf("HOST_BUZZER_PATTERN_PASS=%u OUT=%u ON_MS=%u OFF_MS=%u\n",
           cases, AIRBAG_BUZZER_OUTPUT_ENABLE, (unsigned)on, (unsigned)off);
    return 0;
}
