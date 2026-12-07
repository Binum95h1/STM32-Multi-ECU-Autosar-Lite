#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "Reg.h"
#ifdef CAN_TEST_ABS
static CAN_TypeDef registers;
#else
static CAN_t registers;
#endif
#undef CAN1
#define CAN1 (&registers)
#include "Can.c"

static unsigned indications;
static uint16 captured_id;
static uint8 captured_length;
static uint8 captured_data[8];
void SchM_Enter_Can_EXCLUSIVE_AREA_0(void) { }
void SchM_Exit_Can_EXCLUSIVE_AREA_0(void) { }
Std_ReturnType Det_ReportError(uint16 m, uint8 i, uint8 a, uint8 e)
{
    (void)m; (void)i; (void)a; (void)e;
    return E_OK;
}
void Det_Print(const char *message) { (void)message; }
void nvic_enable(uint32_t irq) { (void)irq; }
void CanIf_ControllerBusOff(uint8 controller) { (void)controller; }
void CanIf_RxIndication(uint8 controller, uint16 id, const uint8 *data, uint8 length)
{
    assert(controller == 0U);
    indications++;
    captured_id = id;
    captured_length = length;
    (void)memcpy(captured_data, data, sizeof(captured_data));
}

int main(void)
{
    const uint16 ids[] = {0x111U, 0x121U, 0x122U};
    const uint8 expected[8] = {1U,2U,3U,4U,5U,6U,7U,8U};
    unsigned cases = 0U;
    for (unsigned id_index = 0U; id_index < 3U; id_index++) {
        for (unsigned flags = 0U; flags < 4U; flags++) {
            for (unsigned length = 0U; length < 16U; length++) {
                registers.RF1R = 1U;
                registers.RI1R = (uint32)ids[id_index] << 21U |
                                 (flags & 1U ? 2U : 0U) |
                                 (flags & 2U ? 4U : 0U);
                registers.RDT1R = length;
                registers.RDL1R = 0x04030201UL;
                registers.RDH1R = 0x08070605UL;
                const unsigned before = indications;
                Can_RxPollIsr();
#ifdef CAN_TEST_ABS
                const unsigned accepted = flags == 0U && ids[id_index] == 0x121U &&
                                          length >= 4U && length <= 8U;
#else
                const unsigned accepted = flags == 0U && length <= 8U;
#endif
                assert(indications == before + accepted);
                assert(registers.RF1R == CAN_RF1R_RFOM1);
                if (accepted) {
                    assert(captured_id == ids[id_index] && captured_length == length);
                    assert(memcmp(captured_data, expected, sizeof(expected)) == 0);
                }
                cases++;
            }
        }
    }
    registers.RF1R = 1UL << 4U;
    const uint32 overflow_before = g_can_rx_overflow_count;
    CAN1_RX1_IRQHandler();
    assert(g_can_rx_overflow_count == overflow_before + 1U);
    printf("FREEZE_CAN_RX_CASES_PASS=%u\n", cases);
    return 0;
}
