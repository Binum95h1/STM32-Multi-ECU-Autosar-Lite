#ifndef COMIF_H
#define COMIF_H

#include "Std_Types.h"
#include "ComIf_Types.h"
#include "ComIf_Cfg.h"
#include "Can_Types.h"
#include "PduR_Types.h"
#include "PduR_Cfg.h"

typedef struct
{
    Can_RxCountersType driver;
    uint32 received;
    uint32 consumed;
    uint32 overwritten;
    uint8 pending;
} ComIf_RxDiagnosticsType;

void ComIf_Init(void);
Std_ReturnType ComIf_SendAbsFeedback(uint8 wheel1Speed, uint8 wheel2Speed, uint8 motorState,
                                     uint8 sequence, uint8 faults);
Std_ReturnType ComIf_SendCanDiagStatus(const Can_DebugStatusType *status);
Std_ReturnType ComIf_ReadMainCommand(ComIf_MainCommandType *cmd);
Std_ReturnType ComIf_GetRxDiagnostics(ComIf_RxDiagnosticsType *stats);
void ComIf_RxIndication(PduIdType RxPduId, const uint8 *SduDataPtr, uint8 SduLength);

uint8 ComIf_TakeRxErrors(void);
#endif /* COMIF_H */
