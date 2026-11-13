#include <assert.h>
#include "LcdIf.h"
#include "I2c.h"
#include "OsIf.h"
#include "Project_Cfg.h"

extern volatile uint8_t g_lcd_io_fault;
extern volatile uint32_t g_lcd_i2c_error_count;
static uint32 tick;
static unsigned packets, resets;
static boolean fail_next;

uint32 OsIf_GetTimeMs(void) { return tick; }
void OsIf_DelayMs(uint32 ms) { (void)ms; assert(0); }
void I2c_Init(void) { resets++; }
uint8_t I2c_MasterTransmit(uint8_t address, const uint8_t *data, uint8_t length)
{
    assert(address == LCD_I2C_7BIT);
    assert((length == 3U) || (length == 6U));
    assert(data[1] == (data[0] | 4U) && data[2] == data[0]);
    packets++;
    if (fail_next) {
        fail_next = FALSE;
        return 0U;
    }
    return 1U;
}

static void finish_init(void)
{
    for (unsigned i = 0U; i < 100U && !LcdIf_IsReady(); i++) {
        unsigned before = packets;
        LcdIf_Service();
        assert(packets <= before + 1U);
        tick++;
    }
    assert(LcdIf_IsReady());
}

int main(void)
{
    tick = UINT32_MAX - 100U;
    LcdIf_Init();
    tick += 49U;
    LcdIf_Service();
    assert(!LcdIf_IsReady() && packets == 0U);
    tick++;
    finish_init();
    assert(packets == 9U && resets == 0U);
    LcdIf_SetCursor(0, 0);
    assert(packets == 10U);
    fail_next = TRUE;
    LcdIf_SendString("X");
    assert(!LcdIf_IsReady() && g_lcd_io_fault == 1U && g_lcd_i2c_error_count == 1U);
    tick += 999U; /* Wraps through zero while backing off. */
    LcdIf_Service();
    LcdIf_SetCursor(0, 0);
    LcdIf_SendString("X");
    assert(packets == 11U && resets == 0U);
    tick++;
    fail_next = TRUE;
    LcdIf_Service();
    assert(!LcdIf_IsReady() && resets == 1U && g_lcd_i2c_error_count == 2U);
    tick += 1000U;
    finish_init();
    assert(packets == 21U && resets == 2U && g_lcd_io_fault == 0U);
    LcdIf_SendString("X");
    assert(packets == 22U);
    return 0;
}
