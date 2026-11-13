#ifndef PROJECT_CFG_H
#define PROJECT_CFG_H

#define HSE_CLK_HZ                8000000UL

/* Test builds only. Default firmware always uses normal CAN mode. */
#ifndef CAN_SILENT_LOOPBACK_TEST
#define CAN_SILENT_LOOPBACK_TEST   0U
#endif

#define SYSCLK_HZ                 72000000UL
#define APB1_CLK_HZ               36000000UL
#define APB2_CLK_HZ               72000000UL

#if HSE_CLK_HZ != 8000000UL || SYSCLK_HZ != 72000000UL || APB1_CLK_HZ != 36000000UL || APB2_CLK_HZ != 72000000UL
#error "Recalculate PLL, bus prescalers and all peripheral divisors before changing clocks"
#endif

#define CAN_ID_AIRBAG_TO_MAIN     0x111U
#define CAN_ID_MAIN_TO_ABS        0x121U
#define CAN_ID_ABS_TO_MAIN        0x122U
#define CAN_ID_CAN_DIAG_STATUS    0x211U

#define MAIN_TASK_PERIOD_MS       1U  
#define MAIN_ABS_TX_PERIOD_MS     20U
#define MAIN_LOG_PERIOD_MS        500U
#define MAIN_LCD_PERIOD_MS        250U
#define MAIN_CAN_DIAG_PERIOD_MS   1000U

#define CAN_TIMEOUT_CNT           100000UL
#define UART_TIMEOUT_CNT          100000UL
#define ADC_TIMEOUT_CNT           1000000UL

#define LCD_ROW_LEN               16U
#define LCD_BUF_LEN               17U
#define LCD_I2C_7BIT              0x27U
#define LCD_BLANK_LINE            "                "
#define LCD_DANGER_LINE           "AIRBAG: DANGER "
#define LCD_SAFE_LINE             "AIRBAG: SAFE   "
#define LCD_BRAKE_LINE            "   Car Braked   "

#define BUTTON_PRESSED            1U
#define BUTTON_RELEASED           0U
#define MOVAVG_OLD_WEIGHT         3U
#define MOVAVG_DIVISOR            4U
#define DISPLAY_ZERO_THRESHOLD    2U

/* Physical bench configuration; both ECUs must agree. */
#ifndef PHYSICAL_MOTOR_COUNT
#define PHYSICAL_MOTOR_COUNT       1
#endif
#if (PHYSICAL_MOTOR_COUNT != 1) && (PHYSICAL_MOTOR_COUNT != 2)
#error "PHYSICAL_MOTOR_COUNT must be 1 or 2"
#endif


#define PROJECT_ROLE 1
#ifndef PROJECT_TEST_HOOKS
#define PROJECT_TEST_HOOKS 0
#endif

#define MAIN_RX_TIMEOUT_MS 500U
#define MAIN_NEUTRAL_ADC_MAX 80U
#define MAIN_NEUTRAL_REARM_MS 500U
#define MAIN_TX_LOG_PERIOD_MS 500U
#endif /* PROJECT_CFG_H */
