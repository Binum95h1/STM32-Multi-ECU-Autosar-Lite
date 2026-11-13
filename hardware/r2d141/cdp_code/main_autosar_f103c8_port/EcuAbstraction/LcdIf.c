#include "LcdIf.h"
#include "I2c.h"
#include "OsIf.h"
#include "Project_Cfg.h"

#define LCD_RETRY_MS 1000U

static uint32 lcd_phase_tick;
static uint16 lcd_phase_delay;
static uint8 lcd_phase;
static boolean lcd_ready;

/* The fault stays latched until the full initialization sequence succeeds. */
volatile uint8_t g_lcd_io_fault = 0U;
volatile uint32_t g_lcd_i2c_error_count = 0U;

static uint8_t lcd_write_packet(const uint8_t *data, uint8_t len)
{
    if (I2c_MasterTransmit(LCD_I2C_7BIT, data, len) == 0U) {
        g_lcd_io_fault = 1U;
        g_lcd_i2c_error_count++;
        lcd_ready = FALSE;
        lcd_phase = 0U;
        lcd_phase_tick = OsIf_GetTimeMs();
        lcd_phase_delay = LCD_RETRY_MS;
        return 0U;
    }

    return 1U;
}

static uint8_t lcd_send_cmd(uint8_t cmd)
{
    uint8_t data_t[6];
    uint8_t data_u = (uint8_t)(cmd & 0xF0U);
    uint8_t data_l = (uint8_t)((cmd << 4U) & 0xF0U);

    data_t[0] = data_u | 0x08U;  /* EN=0: set data and RS=0. */
    data_t[1] = data_u | 0x0CU;  /* EN=1 */
    data_t[2] = data_u | 0x08U;  /* EN=0: latch high nibble. */
    data_t[3] = data_l | 0x08U;  /* EN=0: set low nibble. */
    data_t[4] = data_l | 0x0CU;  /* EN=1 */
    data_t[5] = data_l | 0x08U;  /* EN=0: latch low nibble. */

    return lcd_write_packet(data_t, 6U);
}

static uint8_t lcd_send_data(uint8_t data)
{
    uint8_t data_t[6];
    uint8_t data_u = (uint8_t)(data & 0xF0U);
    uint8_t data_l = (uint8_t)((data << 4U) & 0xF0U);

    data_t[0] = data_u | 0x09U;  /* EN=0: set data and RS=1. */
    data_t[1] = data_u | 0x0DU;  /* EN=1 */
    data_t[2] = data_u | 0x09U;  /* EN=0: latch high nibble. */
    data_t[3] = data_l | 0x09U;  /* EN=0: set low nibble. */
    data_t[4] = data_l | 0x0DU;  /* EN=1 */
    data_t[5] = data_l | 0x09U;  /* EN=0: latch low nibble. */

    return lcd_write_packet(data_t, 6U);
}

/* Startup writes one nibble per enable pulse, before byte transfers. */
static uint8_t lcd_send_init_nibble(uint8_t nibble)
{
    uint8_t data_t[3];
    uint8_t value = (uint8_t)(((nibble & 0x0FU) << 4U) | 0x08U);

    data_t[0] = value;                    /* EN=0, RS=0, RW=0, BL=1 */
    data_t[1] = (uint8_t)(value | 0x04U);  /* EN=1 */
    data_t[2] = value;                    /* EN=0: latch one nibble */

    return lcd_write_packet(data_t, 3U);
}


void LcdIf_Init(void)
{
    lcd_ready = FALSE;
    lcd_phase = 0U;
    lcd_phase_tick = OsIf_GetTimeMs();
    lcd_phase_delay = 50U;
}

boolean LcdIf_IsReady(void)
{
    return lcd_ready;
}

void LcdIf_Service(void)
{
    static const struct {
        uint8 value;
        uint8 delay_ms;
        boolean nibble;
    } sequence[] = {
        {0x03U, 5U, TRUE}, {0x03U, 1U, TRUE}, {0x03U, 10U, TRUE},
        {0x02U, 10U, TRUE}, {0x28U, 1U, FALSE}, {0x08U, 1U, FALSE},
        {0x01U, 2U, FALSE}, {0x06U, 1U, FALSE}, {0x0CU, 0U, FALSE}
    };
    uint32 now = OsIf_GetTimeMs();

    if (lcd_ready || ((uint32)(now - lcd_phase_tick) < lcd_phase_delay)) {
        return;
    }

    if ((lcd_phase == 0U) && (g_lcd_io_fault != 0U)) {
        I2c_Init();
    }

    uint8 result = sequence[lcd_phase].nibble
        ? lcd_send_init_nibble(sequence[lcd_phase].value)
        : lcd_send_cmd(sequence[lcd_phase].value);
    if (result == 0U) {
        return;
    }

    lcd_phase_tick = OsIf_GetTimeMs();
    lcd_phase_delay = sequence[lcd_phase].delay_ms;
    lcd_phase++;
    if (lcd_phase == (sizeof(sequence) / sizeof(sequence[0]))) {
        g_lcd_io_fault = 0U;
        lcd_ready = TRUE;
    }
}

void LcdIf_SendString(const char *str)
{
    if ((str == (const char *)0) || (!lcd_ready)) {
        return;
    }

    while (*str != '\0') {
        if (lcd_send_data((uint8_t)*str) == 0U) {
            return;
        }
        str++;
    }
}

void LcdIf_SetCursor(int row, int col)
{
    if (!lcd_ready) {
        return;
    }

    switch (row) {
        case 0: col |= 0x80; break;
        case 1: col |= 0xC0; break;
        default: break;
    }

    (void)lcd_send_cmd((uint8_t)col);
}

void LcdIf_Clear(void)
{
    if (lcd_ready && (lcd_send_cmd(0x01U) != 0U)) {
        OsIf_DelayMs(2U);
    }
}
