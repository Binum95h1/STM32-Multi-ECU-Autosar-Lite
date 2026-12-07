#include <assert.h>
#include <stdio.h>
#include "Reg.h"

#ifdef CAN_TEST_ABS
static CAN_TypeDef registers;
#else
static CAN_t registers;
#endif
#undef CAN1
#define CAN1 (&registers)
#include "Can.c"

static unsigned depth;
void SchM_Enter_Can_EXCLUSIVE_AREA_0(void) { assert(depth++ == 0U); }
void SchM_Exit_Can_EXCLUSIVE_AREA_0(void) { assert(depth-- == 1U); }

Std_ReturnType Det_ReportError(uint16 module, uint8 instance, uint8 api, uint8 error)
{
    (void)module; (void)instance; (void)api; (void)error;
    return E_OK;
}
void Det_Print(const char *text) { (void)text; }
void nvic_enable(uint32_t irq) { (void)irq; }
void CanIf_RxIndication(uint8 controller, uint16 id, const uint8 *data, uint8 len)
{
    (void)controller; (void)id; (void)data; (void)len;
}
void CanIf_ControllerBusOff(uint8 controller) { (void)controller; }

int main(void)
{
    const uint8 bytes[8] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    Can_PduType pdu = {.id = 0x121U, .length = 8U, .sdu = bytes};
    uint32 request = (0x121UL << 21U) | CAN_TIR_TXRQ;

    assert(Can_Write(0U, &pdu) == CAN_NOT_OK);
    Can_ControllerMode = CAN_CS_STARTED;
    registers.TSR = CAN_TSR_TME0;
    assert(Can_Write(1U, &pdu) == CAN_NOT_OK);
    assert(Can_Write(0U, NULL_PTR) == CAN_NOT_OK);
    pdu.id = 0x800U;
    assert(Can_Write(0U, &pdu) == CAN_NOT_OK);
    pdu.id = 0x121U;
    pdu.length = 9U;
    assert(Can_Write(0U, &pdu) == CAN_NOT_OK);
    pdu.length = 8U;

    registers.ESR = CAN_ESR_BOFF;
    assert(Can_Write(0U, &pdu) == CAN_NOT_OK);
    assert(registers.TI0R == 0U && g_can_tx_enqueue_count == 0U);
    registers.ESR = 0U;
    assert(Can_Write(0U, &pdu) == CAN_OK);
    assert(registers.TI0R == request && registers.TDT0R == 8U);
    assert(registers.TDL0R == 0x04030201UL && registers.TDH0R == 0x08070605UL);

    /* RAM models the written W1C mask. It does not emulate bxCAN clearing it. */
    registers.TSR = CAN_TSR_TME1 | 3U;
    assert(Can_Write(0U, &pdu) == CAN_OK);
    assert(registers.TI1R == request && registers.TSR == 1U);
    assert(g_can_tx_completed_count == 1U);

    registers.TSR = CAN_TSR_TME2;
    pdu.length = 5U;
    assert(Can_Write(0U, &pdu) == CAN_OK);
    assert(registers.TI2R == request && registers.TDT2R == 5U);
    assert(registers.TDL2R == 0x04030201UL && registers.TDH2R == 5U);
    registers.TSR = 0U;
    assert(Can_Write(0U, &pdu) == CAN_BUSY);
    assert(g_can_tx_enqueue_count == 3U);

    registers.TSR = 3U | (9UL << 8U) | (5UL << 16U);
    Can_MainFunction_Write();
    assert(registers.TSR == 0x010101U);
    assert(g_can_tx_completed_count == 2U && g_can_tx_error_count == 1U);
    /* All standard identifiers, legal lengths and mailbox choices. */
    unsigned long combinations = 0UL;
    for (unsigned id = 0U; id <= 0x7FFU; id++) {
        for (unsigned length = 0U; length <= 8U; length++) {
            uint32 expected_low = 0U;
            uint32 expected_high = 0U;
            for (unsigned byte = 0U; byte < length; byte++) {
                if (byte < 4U) {
                    expected_low |= (uint32)bytes[byte] << (8U * byte);
                } else {
                    expected_high |= (uint32)bytes[byte] << (8U * (byte - 4U));
                }
            }
            for (unsigned mailbox = 0U; mailbox < 3U; mailbox++) {
                pdu.id = (uint16)id;
                pdu.length = (uint8)length;
                registers.TSR = CAN_TSR_TME0 << mailbox;
                assert(Can_Write(0U, &pdu) == CAN_OK);
                volatile uint32 *tir = mailbox == 0U ? &registers.TI0R :
                                       mailbox == 1U ? &registers.TI1R : &registers.TI2R;
                volatile uint32 *tdtr = mailbox == 0U ? &registers.TDT0R :
                                        mailbox == 1U ? &registers.TDT1R : &registers.TDT2R;
                volatile uint32 *low = mailbox == 0U ? &registers.TDL0R :
                                       mailbox == 1U ? &registers.TDL1R : &registers.TDL2R;
                volatile uint32 *high = mailbox == 0U ? &registers.TDH0R :
                                        mailbox == 1U ? &registers.TDH1R : &registers.TDH2R;
                assert(*tir == ((uint32)id << 21U | CAN_TIR_TXRQ));
                assert(*tdtr == length && *low == expected_low && *high == expected_high);
                combinations++;
            }
        }
    }
    for (unsigned length = 9U; length <= 255U; length++) {
        pdu.length = (uint8)length;
        assert(Can_Write(0U, &pdu) == CAN_NOT_OK);
    }
    pdu.length = 8U;
    pdu.sdu = NULL_PTR;
    assert(Can_Write(0U, &pdu) == CAN_NOT_OK);
    assert(depth == 0U);
    printf("FREEZE_CAN_TX_COMBINATIONS_PASS=%lu\n", combinations);
    return 0;
}
