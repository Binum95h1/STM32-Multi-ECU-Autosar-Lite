#ifndef BUZZERIF_H
#define BUZZERIF_H
#include "Std_Types.h"
/* Immediate output, retained for the existing brief sensor-read error signal. */
Std_ReturnType BuzzerIf_Set(boolean on);
/* Call periodically; FALSE stops and resets, TRUE starts/repeats the envelope. */
Std_ReturnType BuzzerIf_SetAlarm(boolean active);
#endif
