#include "Can.h"
#include "Reg.h"
#include "SchM.h"
#include "Det.h"
#include "CanIf.h"
#include "Project_Cfg.h"

#define CAN_MCR_NART       (1UL << 4)
#define CAN_ESR_EWGF       (1UL << 0)
#define CAN_ESR_EPVF       (1UL << 1)
#define CAN_ESR_BOFF       (1UL << 2)

static volatile Can_ControllerStateType Can_ControllerMode = CAN_CS_UNINIT;
static const Can_ConfigType *Can_ConfigPtr = NULL_PTR;
static boolean Can_BusOffReported = FALSE;

/* Debug counters: enqueue and successful controller completion are distinct. */
volatile uint32 g_can_init_fault;
volatile uint32 g_can_rx_irq_count;
volatile uint32 g_can_rx_frame_count;
volatile uint32 g_can_rx_overflow_count;
volatile uint32 g_can_rx_rejected_count;
volatile uint32 g_can_tx_enqueue_count;
volatile uint32 g_can_tx_completed_count;
volatile uint32 g_can_tx_error_count;

#define CAN_START_SEC_CODE
#include "MemMap.h"

static Std_ReturnType Can_WaitSet(volatile uint32 *reg, uint32 mask)
{
    uint32 timeout = CAN_TIMEOUT_CNT;
    while (((*reg) & mask) == 0U) {
        if (--timeout == 0U) {
            return E_NOT_OK;
        }
    }
    return E_OK;
}

static Std_ReturnType Can_WaitClear(volatile uint32 *reg, uint32 mask)
{
    uint32 timeout = CAN_TIMEOUT_CNT;
    while (((*reg) & mask) != 0U) {
        if (--timeout == 0U) {
            return E_NOT_OK;
        }
    }
    return E_OK;
}

static Can_ErrorStateType Can_ReadErrorState(void)
{
    uint32 esr = CAN1->ESR;

    if ((esr & CAN_ESR_BOFF) != 0U) {
        return CAN_ERRORSTATE_BUSOFF;
    }
    if ((esr & CAN_ESR_EPVF) != 0U) {
        return CAN_ERRORSTATE_PASSIVE;
    }
    return CAN_ERRORSTATE_ACTIVE;
}

static void Can_ConfigGpioAndFilter(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN;

    (void)RCC->APB2ENR;
    /* All peripherals use default mapping. SWJ_CFG readback is undefined:
     * write a known value with SWD enabled and JTAG disabled. */
    AFIO->MAPR = 2UL << 24U;
    GPIOA->BSRR = 1UL << 11U;
    GPIOA->CRH = (GPIOA->CRH & ~((0xFUL << 12U) | (0xFUL << 16U)))
                 | (0x8UL << 12U) | (0xBUL << 16U); /* RX pull-up, TX AF PP. */

    CAN1->IER = 0U;
    CAN1->FMR |= 1UL;
    CAN1->FA1R &= ~1UL;
    CAN1->FS1R |= 1UL;       /* Two 32-bit list entries. */
    CAN1->FM1R |= 1UL;
    CAN1->FFA1R |= 1UL;      /* FIFO1, IRQ is its only consumer. */
    CAN1->sFilterRegister[0].FR1 = (uint32)CAN_ID_MAIN_TO_ABS << 21U;
    CAN1->sFilterRegister[0].FR2 = (uint32)CAN_ID_MAIN_TO_ABS << 21U;
    CAN1->FA1R |= 1UL;
    CAN1->FMR &= ~1UL;
    NVIC->ICPR[CAN1_RX1_IRQn / 32U] = 1UL << (CAN1_RX1_IRQn % 32U);
    NVIC->ISER[CAN1_RX1_IRQn / 32U] = 1UL << (CAN1_RX1_IRQn % 32U);
}

void Can_Init(const Can_ConfigType *ConfigPtr)
{
    const Can_ConfigType *config = ConfigPtr;

    if (config == NULL_PTR) {
        config = &Can_Config;
    }

    Can_ConfigPtr = NULL_PTR;
    Can_ControllerMode = CAN_CS_UNINIT;
    g_can_init_fault = 0U;

    RCC->APB1ENR |= RCC_APB1ENR_CAN1EN;
    RCC->APB1RSTR |= RCC_APB1RSTR_CAN1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_CAN1RST;

    CAN1->MCR &= ~CAN_MCR_SLEEP;
    if (Can_WaitClear(&CAN1->MSR, CAN_MSR_SLAK) != E_OK) {
        g_can_init_fault = 1U;
        return;
    }

    CAN1->MCR |= CAN_MCR_INRQ;
    if (Can_WaitSet(&CAN1->MSR, CAN_MSR_INAK) != E_OK) {
        g_can_init_fault = 2U;
        return;
    }

    CAN1->MCR |= CAN_MCR_ABOM;
    CAN1->MCR &= ~CAN_MCR_NART;       /* retransmission enabled */
    CAN1->BTR = config->bitTimingRegisterValue;

    Can_ConfigGpioAndFilter();

    Can_ConfigPtr = config;
    Can_ControllerMode = CAN_CS_STOPPED;
    Can_BusOffReported = FALSE;
}

void Can_DeInit(void)
{
    if (Can_ControllerMode == CAN_CS_UNINIT) {
        return;
    }

    CAN1->IER = 0U;
    CAN1->MCR |= CAN_MCR_INRQ;
    (void)Can_WaitSet(&CAN1->MSR, CAN_MSR_INAK);
    CAN1->MCR |= CAN_MCR_SLEEP;
    (void)Can_WaitSet(&CAN1->MSR, CAN_MSR_SLAK);

    Can_ConfigPtr = NULL_PTR;
    Can_ControllerMode = CAN_CS_UNINIT;
}

Std_ReturnType Can_SetControllerMode(uint8 Controller, Can_ControllerStateType Transition)
{
    if (Controller != CAN_MAIN_CONTROLLER) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_SET_CONTROLLER_MODE, CAN_E_PARAM_CONTROLLER);
        return E_NOT_OK;
    }

    if (Can_ConfigPtr == NULL_PTR) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_SET_CONTROLLER_MODE, CAN_E_UNINIT);
        return E_NOT_OK;
    }

    switch (Transition) {
    case CAN_CS_STARTED:
        CAN1->MCR &= ~CAN_MCR_SLEEP;
        if (Can_WaitClear(&CAN1->MSR, CAN_MSR_SLAK) != E_OK) {
            return E_NOT_OK;
        }
        CAN1->MCR &= ~CAN_MCR_INRQ;
        if (Can_WaitClear(&CAN1->MSR, CAN_MSR_INAK) != E_OK) {
            return E_NOT_OK;
        }
        Can_ControllerMode = CAN_CS_STARTED;
        CAN1->IER = CAN_IER_FMPIE1;
        Can_BusOffReported = FALSE;
        return E_OK;

    case CAN_CS_STOPPED:
        CAN1->IER = 0U;
        CAN1->MCR |= CAN_MCR_INRQ;
        if (Can_WaitSet(&CAN1->MSR, CAN_MSR_INAK) != E_OK) {
            return E_NOT_OK;
        }
        Can_ControllerMode = CAN_CS_STOPPED;
        return E_OK;

    case CAN_CS_SLEEP:
        CAN1->IER = 0U;
        CAN1->MCR |= CAN_MCR_SLEEP;
        if (Can_WaitSet(&CAN1->MSR, CAN_MSR_SLAK) != E_OK) {
            return E_NOT_OK;
        }
        Can_ControllerMode = CAN_CS_SLEEP;
        return E_OK;

    default:
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_SET_CONTROLLER_MODE, CAN_E_TRANSITION);
        return E_NOT_OK;
    }
}

Std_ReturnType Can_GetControllerMode(uint8 Controller, Can_ControllerStateType *ControllerModePtr)
{
    if (ControllerModePtr == NULL_PTR) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_GET_CONTROLLER_MODE, CAN_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Controller != CAN_MAIN_CONTROLLER) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_GET_CONTROLLER_MODE, CAN_E_PARAM_CONTROLLER);
        return E_NOT_OK;
    }

    *ControllerModePtr = Can_ControllerMode;
    return E_OK;
}

Std_ReturnType Can_GetControllerErrorState(uint8 Controller, Can_ErrorStateType *ErrorStatePtr)
{
    if (ErrorStatePtr == NULL_PTR) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_GET_ERROR_STATE, CAN_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Controller != CAN_MAIN_CONTROLLER) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_GET_ERROR_STATE, CAN_E_PARAM_CONTROLLER);
        return E_NOT_OK;
    }
    if (Can_ControllerMode == CAN_CS_UNINIT) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_GET_ERROR_STATE, CAN_E_UNINIT);
        return E_NOT_OK;
    }

    *ErrorStatePtr = Can_ReadErrorState();
    return E_OK;
}

Std_ReturnType Can_GetRxCounters(uint8 Controller, Can_RxCountersType *CountersPtr)
{
    if ((Controller != CAN_MAIN_CONTROLLER) || (CountersPtr == NULL_PTR)) {
        return E_NOT_OK;
    }

    SchM_Enter_Can_EXCLUSIVE_AREA_0();
    CountersPtr->frames = g_can_rx_frame_count;
    CountersPtr->overflowEvents = g_can_rx_overflow_count;
    CountersPtr->rejectedFrames = g_can_rx_rejected_count;
    SchM_Exit_Can_EXCLUSIVE_AREA_0();
    return E_OK;
}

Std_ReturnType Can_GetDebugStatus(uint8 Controller, Can_DebugStatusType *StatusPtr)
{
    uint32 esr;
    uint32 msr;

    if (StatusPtr == NULL_PTR) {
        return E_NOT_OK;
    }
    if (Controller != CAN_MAIN_CONTROLLER) {
        return E_NOT_OK;
    }

    esr = CAN1->ESR;
    msr = CAN1->MSR;

    StatusPtr->lec = (uint8)((esr >> 4U) & 0x7U);
    StatusPtr->tec = (uint8)((esr >> 16U) & 0xFFU);
    StatusPtr->rec = (uint8)((esr >> 24U) & 0xFFU);
    StatusPtr->ewgf = (uint8)(((esr & CAN_ESR_EWGF) != 0U) ? 1U : 0U);
    StatusPtr->epvf = (uint8)(((esr & CAN_ESR_EPVF) != 0U) ? 1U : 0U);
    StatusPtr->boff = (uint8)(((esr & CAN_ESR_BOFF) != 0U) ? 1U : 0U);
    StatusPtr->errorState = Can_ReadErrorState();
    StatusPtr->controllerMode = ((msr & CAN_MSR_SLAK) != 0U) ? CAN_CS_SLEEP :
                                (((msr & CAN_MSR_INAK) != 0U) ? CAN_CS_STOPPED : Can_ControllerMode);

    return E_OK;
}

/* Caller owns the CAN exclusive area. */
static void Can_CollectTxCompletions(uint32 tsr)
{
    uint32 clearMask = 0U;

    for (uint8 mailbox = 0U; mailbox < 3U; mailbox++) {
        uint32 shift = 8U * mailbox;
        uint32 completed = 1UL << shift;
        if ((tsr & completed) != 0U) {
            if ((tsr & (2UL << shift)) != 0U) {
                g_can_tx_completed_count++;
            } else if ((tsr & (8UL << shift)) != 0U) {
                g_can_tx_error_count++;
            }
            clearMask |= completed;
        }
    }
    if (clearMask != 0U) {
        CAN1->TSR = clearMask; /* W1C: acknowledge only observed completions. */
    }
}

Can_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo)
{
    volatile uint32 *tir;
    volatile uint32 *tdtr;
    volatile uint32 *tdlr;
    volatile uint32 *tdhr;
    uint32 tsr;
    uint32 low = 0U;
    uint32 high = 0U;

    if (Hth != CAN_MAIN_HOH_ABS_TX) { return CAN_NOT_OK; }

    if (Can_ControllerMode == CAN_CS_UNINIT) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_WRITE, CAN_E_UNINIT);
        return CAN_NOT_OK;
    }

    if ((PduInfo == NULL_PTR) || (PduInfo->sdu == NULL_PTR)) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_WRITE, CAN_E_PARAM_POINTER);
        return CAN_NOT_OK;
    }

    if ((PduInfo->length > 8U) || (PduInfo->id > 0x7FFU)) {
        (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, CAN_SID_WRITE, CAN_E_PARAM_DATA_LENGTH);
        return CAN_NOT_OK;
    }

    for (uint8 i = 0U; (i < PduInfo->length) && (i < 4U); i++) {
        low |= ((uint32)PduInfo->sdu[i] << (8U * i));
    }
    for (uint8 i = 4U; i < PduInfo->length; i++) {
        high |= ((uint32)PduInfo->sdu[i] << (8U * (i - 4U)));
    }

    SchM_Enter_Can_EXCLUSIVE_AREA_0();
    if ((Can_ControllerMode != CAN_CS_STARTED) || ((CAN1->ESR & CAN_ESR_BOFF) != 0U)) {
        SchM_Exit_Can_EXCLUSIVE_AREA_0();
        return CAN_NOT_OK;
    }

    /* Reuse only mailboxes already empty in the completion snapshot. */
    tsr = CAN1->TSR;
    Can_CollectTxCompletions(tsr);
    if ((tsr & CAN_TSR_TME0) != 0U) {
        tir = &CAN1->TI0R;
        tdtr = &CAN1->TDT0R;
        tdlr = &CAN1->TDL0R;
        tdhr = &CAN1->TDH0R;
    } else if ((tsr & CAN_TSR_TME1) != 0U) {
        tir = &CAN1->TI1R;
        tdtr = &CAN1->TDT1R;
        tdlr = &CAN1->TDL1R;
        tdhr = &CAN1->TDH1R;
    } else if ((tsr & CAN_TSR_TME2) != 0U) {
        tir = &CAN1->TI2R;
        tdtr = &CAN1->TDT2R;
        tdlr = &CAN1->TDL2R;
        tdhr = &CAN1->TDH2R;
    } else {
        SchM_Exit_Can_EXCLUSIVE_AREA_0();
        return CAN_BUSY;
    }

    *tir = ((uint32)PduInfo->id << 21U);
    *tdtr = PduInfo->length;
    *tdlr = low;
    *tdhr = high;
    *tir = ((uint32)PduInfo->id << 21U) | CAN_TIR_TXRQ;
    g_can_tx_enqueue_count++;
    SchM_Exit_Can_EXCLUSIVE_AREA_0();

    return CAN_OK;
}

void Can_RxPollIsr(void)
{
    if ((CAN1->RF1R & (1UL << 4U)) != 0U) {
        g_can_rx_overflow_count++;
        CAN1->RF1R = 1UL << 4U; /* W1C, do not clear by read-modify-write. */
    }
    while ((CAN1->RF1R & CAN_RF1R_FMP1) != 0U) {
        uint32 ri = CAN1->RI1R;
        uint32 rdt = CAN1->RDT1R;
        uint32 rl = CAN1->RDL1R;
        uint32 rh = CAN1->RDH1R;
        uint16 id = (uint16)((ri >> CAN_RI1R_STID_S) & 0x7FFU);
        uint8 dlc = (uint8)(rdt & 0x0FU);
        uint8 d[8];
        for (uint8 i = 0U; i < 4U; i++) {
            d[i] = (uint8)(rl >> (8U * i));
            d[i + 4U] = (uint8)(rh >> (8U * i));
        }
        CAN1->RF1R = CAN_RF1R_RFOM1;
        if (((ri & ((1UL << 2U) | (1UL << 1U))) != 0U) ||
            (id != CAN_ID_MAIN_TO_ABS) || (dlc < 4U) || (dlc > 8U)) {
            g_can_rx_rejected_count++;
            continue;
        }
        g_can_rx_frame_count++;
        CanIf_RxIndication(CAN_MAIN_CONTROLLER, id, d, dlc);
    }
}

void CAN1_RX1_IRQHandler(void)
{
    g_can_rx_irq_count++;
    Can_RxPollIsr();
}

void USB_LP_CAN1_RX0_IRQHandler(void)
{
    /* FIFO0 is unused in this ABS node configuration. */
}

void Can_MainFunction_BusOff(void)
{
    if (Can_ControllerMode == CAN_CS_UNINIT) {
        return;
    }

    if ((CAN1->ESR & CAN_ESR_BOFF) != 0U) {
        if (Can_BusOffReported == FALSE) {
            Can_BusOffReported = TRUE;
            Det_Print("CAN BUS-OFF detected\r\n");
        }
    } else {
        Can_BusOffReported = FALSE;
    }
}

void Can_MainFunction_Mode(void)
{
    /* Mode transitions are executed synchronously in this educational driver. */
}

void Can_MainFunction_Write(void)
{
    SchM_Enter_Can_EXCLUSIVE_AREA_0();
    if (Can_ControllerMode == CAN_CS_STARTED) {
        Can_CollectTxCompletions(CAN1->TSR);
    }
    SchM_Exit_Can_EXCLUSIVE_AREA_0();
}

void Can_MainFunction_Read(void)
{
    /* FIFO1 is consumed only by CAN1_RX1_IRQHandler. */
}

#define CAN_STOP_SEC_CODE
#include "MemMap.h"
