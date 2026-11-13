#ifndef ACCEL_IF_H
#define ACCEL_IF_H
#include "Std_Types.h"

/* Application-facing acceleration is in mg, independent of sensor raw format. */
typedef struct
{
    sint16 x;
    sint16 y;
    sint16 z;
} AccelIf_AxesMgType;
typedef struct
{
    uint8 address;
    uint8 who_am_i;
    uint8 init_step;
    uint8 ready;
    uint32 read_errors;
    uint32 last_sample_tick, sample_count;
    uint8 last_result, last_fault, sample_seen;
    sint16 raw_x;
    sint16 raw_y;
    sint16 raw_z;
    uint8 sample_bytes[6];
} AccelIf_StatusType;

/* Init starts a cooperative state machine; Service advances one step. */
Std_ReturnType AccelIf_Init(void);
Std_ReturnType AccelIf_Service(void);
Std_ReturnType AccelIf_ReadAxesMg(AccelIf_AxesMgType *axes);
void AccelIf_GetStatus(AccelIf_StatusType *status);
#endif
