#include "ComIf.h"
#include "PduR.h"
#include "SchM.h"
#include "Can.h"
#include "OsIf.h"
#include "SystemHealth.h"
#include "Project_Protocol.h"

static volatile ComIf_MainCommandType ComIf_LastMainCommand;
static volatile boolean ComIf_HasNewMainCommand = FALSE;
static volatile uint8 rx_error;
uint8 ComIf_TakeRxErrors(void)
{
    uint8 e;
    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();
    e = rx_error;
    rx_error = 0U;
    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
    return e;
}

/* Valid receptions, successful reads, and unread values replaced by newer ones. */
volatile uint32 g_comif_main_received;
volatile uint32 g_comif_main_consumed;
volatile uint32 g_comif_main_overwritten;

void ComIf_Init(void)
{
    ComIf_HasNewMainCommand = FALSE;
    rx_error = 0U;
    g_comif_main_received = 0U;
    g_comif_main_consumed = 0U;
    g_comif_main_overwritten = 0U;
    ComIf_LastMainCommand.adcRaw = 0U;
    ComIf_LastMainCommand.brake = 0U;
    ComIf_LastMainCommand.direction = 0U;
    ComIf_LastMainCommand.sequence = 0U;
    ComIf_LastMainCommand.dlc = 0U;
}

Std_ReturnType ComIf_SendAbsFeedback(uint8 wheel1Speed, uint8 wheel2Speed, uint8 motorState,
                                     uint8 sequence, uint8 faults)
{
    uint8 data[8] = {0U};
    PduInfoType pdu = {data, 8U};

    data[0] = wheel1Speed;
    data[1] = wheel2Speed;
    data[2] = motorState;
    data[3] = sequence;
    data[4] = faults;
    Protocol_Seal(0x122U, data, SystemHealth_GetSession());

    return PduR_ComTransmit(PDUR_PDU_ABS_TO_MAIN, &pdu);
}

Std_ReturnType ComIf_SendCanDiagStatus(const Can_DebugStatusType *status)
{
    uint8 data[8];
    PduInfoType pdu = {data, 8U};

    if (status == NULL_PTR)
    {
        return E_NOT_OK;
    }

    data[0] = status->lec;
    data[1] = status->tec;
    data[2] = status->rec;
    data[3] = status->ewgf;
    data[4] = status->epvf;
    data[5] = status->boff;
    data[6] = (uint8)status->errorState;
    data[7] = (uint8)status->controllerMode;

    return PduR_ComTransmit(PDUR_PDU_CAN_DIAG_STATUS, &pdu);
}

Std_ReturnType ComIf_ReadMainCommand(ComIf_MainCommandType *cmd)
{
    if (cmd == NULL_PTR)
    {
        return E_NOT_OK;
    }

    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();
    if (ComIf_HasNewMainCommand == FALSE)
    {
        SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
        return E_NOT_OK;
    }
    *cmd = ComIf_LastMainCommand;
    ComIf_HasNewMainCommand = FALSE;
    g_comif_main_consumed++;
    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
    return E_OK;
}

Std_ReturnType ComIf_GetRxDiagnostics(ComIf_RxDiagnosticsType *stats)
{
    Std_ReturnType result;
    if (stats == NULL_PTR)
    {
        return E_NOT_OK;
    }

    /* Keep driver and handoff counts in one IRQ-consistent snapshot.
     * SchM restores the previous PRIMASK across this nested driver call. */
    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();
    result = Can_GetRxCounters(CAN_MAIN_CONTROLLER, &stats->driver);
    stats->received = g_comif_main_received;
    stats->consumed = g_comif_main_consumed;
    stats->overwritten = g_comif_main_overwritten;
    stats->pending = (ComIf_HasNewMainCommand != FALSE) ? 1U : 0U;
    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
    return result;
}

void ComIf_RxIndication(PduIdType RxPduId, const uint8 *SduDataPtr, uint8 SduLength)
{
    if (RxPduId != PDUR_PDU_MAIN_TO_ABS)
        return;
    if (!Protocol_Valid(0x121U, SduDataPtr, SduLength) || SduDataPtr[1] > 15U ||
        SduDataPtr[2] > 1U || SduDataPtr[3] > 1U)
    {
        rx_error = 1U;
        return;
    }

    g_comif_main_received++;
    if (ComIf_HasNewMainCommand != FALSE)
    {
        g_comif_main_overwritten++;
    }
    ComIf_LastMainCommand.adcRaw =
        (uint16)((uint16)SduDataPtr[0] | (((uint16)SduDataPtr[1] & 0x0FU) << 8U));
    ComIf_LastMainCommand.brake = SduDataPtr[2];
    ComIf_LastMainCommand.direction = SduDataPtr[3];
    ComIf_LastMainCommand.sequence = (SduLength >= 5U) ? SduDataPtr[4] : 0U;
    ComIf_LastMainCommand.dlc = SduLength;
    ComIf_LastMainCommand.session = SduDataPtr[5];
    ComIf_LastMainCommand.receivedTick = OsIf_GetTimeMs();
    ComIf_HasNewMainCommand = TRUE;
}
