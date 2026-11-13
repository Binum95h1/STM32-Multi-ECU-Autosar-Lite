#include "ComIf.h"
#include "PduR.h"
#include "SchM.h"
#include "OsIf.h"
#include "SystemHealth.h"
#include "Project_Protocol.h"
static volatile ComIf_AbsFeedbackType last_abs;
static volatile ComIf_AirbagStatusType last_air;
static volatile boolean new_abs, new_air;
static volatile uint8 rx_errors;
static volatile uint32 rejected;
void ComIf_Init(void)
{
    new_abs = FALSE;
    new_air = FALSE;
    rx_errors = 0U;
    rejected = 0U;
}
uint8 ComIf_TakeRxErrors(void)
{
    uint8 e;
    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();
    e = rx_errors;
    rx_errors = 0U;
    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
    return e;
}
uint32 ComIf_GetRejectedCount(void)
{
    return rejected;
}
Std_ReturnType ComIf_SendMainCommand(uint16 adc, uint8 brake, uint8 dir, uint8 seq)
{
    uint8 d[8] = {(uint8)adc, (uint8)(adc >> 8U), brake, dir, seq, 0U, 0U, 0U};
    PduInfoType pdu = {d, 8U};
    Protocol_Seal(0x121U, d, SystemHealth_GetSession());
    return PduR_ComTransmit(PDUR_PDU_MAIN_TO_ABS, &pdu);
}
Std_ReturnType ComIf_SendCanDiagStatus(const Can_DebugStatusType *s)
{
    if (s == NULL_PTR)
        return E_NOT_OK;
    uint8 d[8] = {s->lec,
                  s->tec,
                  s->rec,
                  s->ewgf,
                  s->epvf,
                  s->boff,
                  (uint8)s->errorState,
                  (uint8)s->controllerMode};
    PduInfoType pdu = {d, 8U};
    return PduR_ComTransmit(PDUR_PDU_CAN_DIAG_STATUS, &pdu);
}
Std_ReturnType ComIf_ReadAbsFeedback(ComIf_AbsFeedbackType *out)
{
    if (out == NULL_PTR)
        return E_NOT_OK;
    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();
    if (!new_abs)
    {
        SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
        return E_NOT_OK;
    }
    *out = last_abs;
    new_abs = FALSE;
    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
    return E_OK;
}
Std_ReturnType ComIf_ReadAirbagStatus(ComIf_AirbagStatusType *out)
{
    if (out == NULL_PTR)
        return E_NOT_OK;
    SchM_Enter_ComIf_EXCLUSIVE_AREA_0();
    if (!new_air)
    {
        SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
        return E_NOT_OK;
    }
    *out = last_air;
    new_air = FALSE;
    SchM_Exit_ComIf_EXCLUSIVE_AREA_0();
    return E_OK;
}
void ComIf_RxIndication(PduIdType id, const uint8 *d, uint8 n)
{
    uint8 error = (id == PDUR_PDU_ABS_TO_MAIN) ? 2U : (id == PDUR_PDU_AIRBAG_TO_MAIN) ? 1U : 0U;
    uint16 can_id = (error == 2U) ? 0x122U : 0x111U;
    if (!error)
        return;
    if (!Protocol_Valid(can_id, d, n) ||
        ((error == 2U) ? (d[2] > 4U || (d[4] & 0xF8U) != 0U) : (d[0] > 1U || d[2] > SENSOR_STALE)))
    {
        rejected++;
        rx_errors |= error;
        return;
    }
    if (error == 2U)
    {
        last_abs.wheel1Speed = d[0];
        last_abs.wheel2Speed = d[1];
        last_abs.motorState = d[2];
        last_abs.sequence = d[3];
        last_abs.faultFlags = d[4];
        last_abs.session = d[5];
        last_abs.receivedTick = OsIf_GetTimeMs();
        last_abs.dlc = 8U;
        new_abs = TRUE;
    }
    else
    {
        last_air.deploy = d[0];
        last_air.sequence = d[1];
        last_air.reserved = d[2];
        last_air.health = d[2];
        last_air.initStep = d[3];
        last_air.sampleAge = d[4];
        last_air.session = d[5];
        last_air.receivedTick = OsIf_GetTimeMs();
        last_air.dlc = 8U;
        new_air = TRUE;
    }
}
