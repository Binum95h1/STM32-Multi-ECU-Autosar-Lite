#ifndef PROJECT_CFG_H
#define PROJECT_CFG_H

#include <stdint.h>

#define SYSCLK_HZ                 72000000UL
#define APB1_CLK_HZ               36000000UL

/* Buzzer output defaults OFF; the guarded stage selects a qualified interface. */
#ifndef AIRBAG_SENSOR_ONLY
#define AIRBAG_SENSOR_ONLY 0
#endif
#ifndef AIRBAG_BUZZER_OUTPUT_ENABLE
#define AIRBAG_BUZZER_OUTPUT_ENABLE 0
#endif
#if AIRBAG_SENSOR_ONLY != 0
#error "R2 uses health publication; sensor-only R1 mode is retired. Use logic profile."
#endif
#if (AIRBAG_BUZZER_OUTPUT_ENABLE != 0) && (AIRBAG_BUZZER_OUTPUT_ENABLE != 1)
#error "AIRBAG_BUZZER_OUTPUT_ENABLE must be 0 or 1"
#endif

/* Beep duration and pause are envelopes, not the internal acoustic frequency. */
#ifndef AIRBAG_BUZZER_ON_MS
#define AIRBAG_BUZZER_ON_MS 100U
#endif
#ifndef AIRBAG_BUZZER_OFF_MS
#define AIRBAG_BUZZER_OFF_MS 100U
#endif
#if (AIRBAG_BUZZER_ON_MS < 1U) || (AIRBAG_BUZZER_ON_MS > 1000U)
#error "AIRBAG_BUZZER_ON_MS must be 1..1000"
#endif
#if (AIRBAG_BUZZER_OFF_MS < 1U) || (AIRBAG_BUZZER_OFF_MS > 5000U)
#error "AIRBAG_BUZZER_OFF_MS must be 1..5000"
#endif

#define FORCE_THRESHOLD_MG        2500L
#define FORCE_THRESHOLD_SQ        (FORCE_THRESHOLD_MG * FORCE_THRESHOLD_MG)

#define I2C_TIMEOUT_CNT           100000UL
#define UART_TIMEOUT_CNT          100000UL
#define CAN_TIMEOUT_CNT           100000UL
#define CAN_ID_AIRBAG_TO_MAIN     0x111UL


#define PROJECT_ROLE 3
#ifndef PROJECT_TEST_HOOKS
#define PROJECT_TEST_HOOKS 0
#endif
#endif
