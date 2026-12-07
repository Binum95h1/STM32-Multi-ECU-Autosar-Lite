#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ComIf.h"
#include "PduR.h"
#include "Can.h"

static uint8 expected[8];
static unsigned transmissions;
static Std_ReturnType transmit_result = E_OK;
uint32 OsIf_GetTimeMs(void) { return 0U; }
uint8 SystemHealth_GetSession(void) { return 1U; }
void SchM_Enter_ComIf_EXCLUSIVE_AREA_0(void) { }
void SchM_Exit_ComIf_EXCLUSIVE_AREA_0(void) { }
#ifdef CAN_TEST_ABS
Std_ReturnType Can_GetRxCounters(uint8 controller, Can_RxCountersType *out)
{
    (void)controller;
    (void)memset(out, 0, sizeof(*out));
    return E_OK;
}
#endif

Std_ReturnType PduR_ComTransmit(PduIdType id, const PduInfoType *pdu)
{
    assert(id == PDUR_PDU_CAN_DIAG_STATUS);
    assert(pdu->SduLength == sizeof(expected));
    assert(memcmp(pdu->SduDataPtr, expected, sizeof(expected)) == 0);
    transmissions++;
    return transmit_result;
}

int main(void)
{
    const uint8 counts[] = {0U, 127U, 128U, 255U};
    Can_DebugStatusType status;
    (void)memset(&status, 0, sizeof(status));
    assert(ComIf_SendCanDiagStatus(NULL_PTR) == E_NOT_OK && transmissions == 0U);
    for (unsigned lec = 0U; lec < 8U; lec++) {
        for (unsigned tec = 0U; tec < 4U; tec++) {
            for (unsigned rec = 0U; rec < 4U; rec++) {
                for (unsigned flags = 0U; flags < 8U; flags++) {
                    status.lec = expected[0] = (uint8)lec;
                    status.tec = expected[1] = counts[tec];
                    status.rec = expected[2] = counts[rec];
                    status.ewgf = expected[3] = (uint8)(flags & 1U);
                    status.epvf = expected[4] = (uint8)((flags >> 1U) & 1U);
                    status.boff = expected[5] = (uint8)((flags >> 2U) & 1U);
                    status.errorState = CAN_ERRORSTATE_BUSOFF;
                    status.controllerMode = CAN_CS_STARTED;
                    expected[6] = (uint8)status.errorState;
                    expected[7] = (uint8)status.controllerMode;
                    assert(ComIf_SendCanDiagStatus(&status) == E_OK);
                }
            }
        }
    }
    transmit_result = E_NOT_OK;
    assert(ComIf_SendCanDiagStatus(&status) == E_NOT_OK);
    printf("FREEZE_DIAG_TRANSMISSIONS_PASS=%u\n", transmissions);
    return 0;
}
