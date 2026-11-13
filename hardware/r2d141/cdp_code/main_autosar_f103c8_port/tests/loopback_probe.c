#include "Project_Cfg.h"
#if CAN_SILENT_LOOPBACK_TEST
#include "Can.h"
#include "Reg.h"
#include "ComIf.h"
#include "OsIf.h"
#include "Det.h"

extern volatile uint32 g_can_rx_frame_count;
/* Bit 0=ABS, bit 1=Airbag, bit 2=filter reject. Expected result=7. */
volatile uint32 g_loopback_result = 0U;

static uint8 Probe_Send(uint16 id, const uint8 *data, uint8 length)
{
    Can_PduType pdu = {id, length, data, 0U};
    uint32 before = g_can_rx_frame_count;
    uint32 start = OsIf_GetTimeMs();
    if (Can_Write(0U, &pdu) != CAN_OK) { return 0U; }
    while ((g_can_rx_frame_count == before) &&
           ((OsIf_GetTimeMs() - start) < 100U)) { __asm volatile ("nop"); }
    return (g_can_rx_frame_count != before) ? 1U : 0U;
}

void LoopbackProbe_Run(void)
{
    const uint8 abs_data[4] = {40U, 60U, 2U, 0x10U};
    const uint8 airbag_data[2] = {1U, 0x20U};
    ComIf_AbsFeedbackType abs_status;
    ComIf_AirbagStatusType airbag_status;
    uint32 before;
    g_loopback_result = 0U;
    if ((Probe_Send(0x122U, abs_data, 4U) != 0U) &&
        (ComIf_ReadAbsFeedback(&abs_status) == E_OK) &&
        (abs_status.wheel1Speed == 40U) && (abs_status.wheel2Speed == 60U) &&
        (abs_status.motorState == 2U) && (abs_status.sequence == 0x10U)) {
        g_loopback_result |= 1U;
    }
    if ((Probe_Send(0x111U, airbag_data, 2U) != 0U) &&
        (ComIf_ReadAirbagStatus(&airbag_status) == E_OK) &&
        (airbag_status.deploy == 1U) && (airbag_status.sequence == 0x20U)) {
        g_loopback_result |= 2U;
    }
    before = g_can_rx_frame_count;
    {
        Can_PduType rejected = {0U, 2U, airbag_data, 0U};
        /* A fresh probe uses mailbox 0; require TX complete as well as no RX. */
        if (Can_Write(0U, &rejected) == CAN_OK) {
            OsIf_DelayMs(10U);
            if ((g_can_rx_frame_count == before) &&
                ((CAN1->TSR & CAN_TSR_TXOK0) != 0U)) {
                g_loopback_result |= 4U;
            }
        }
    }
    Det_Printf("LOOPBACK result=%lu (expected 7; internal test only)\r\n",
               (unsigned long)g_loopback_result);
}
#endif
