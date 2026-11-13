#ifndef SWC_MAINNODES_H
#define SWC_MAINNODES_H
#include <stdint.h>
#include "Std_Types.h"
void MainNodeS_Init(void);
void MainNodeS_MainFunction(void);

#include "Std_Types.h"
#define MAIN_STOP_AIRBAG_LINK 1U
#define MAIN_STOP_ABS_LINK 2U
#define MAIN_STOP_SENSOR 4U
#define MAIN_STOP_COLLISION 8U
#define MAIN_STOP_DRIVE_FAULT 16U
#define MAIN_STOP_PROTOCOL 32U
#define MAIN_STOP_ADC 128U
#define MAIN_STOP_REARM 64U
typedef struct
{
    uint32 reasons, airAge, absAge, airGaps, absGaps, airRestarts, absRestarts, airDuplicates,
        absDuplicates;
    uint8 armed;
} MainNodeS_Status;
void MainNodeS_GetStatus(MainNodeS_Status *out);
#endif
