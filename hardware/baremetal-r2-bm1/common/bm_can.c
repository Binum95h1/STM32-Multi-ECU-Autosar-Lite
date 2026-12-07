/*
 * bm_can.c - bxCAN on PA11 (RX) / PA12 (TX), 500 kbit/s, standard 11-bit IDs.
 */
#include "bm_can.h"
#include "bm_reg.h"
#include "bm_uart.h"

#define MCR_INRQ (1UL << 0)
#define MCR_SLEEP (1UL << 1)
#define MCR_NART (1UL << 4)
#define MCR_ABOM (1UL << 6)
#define MSR_INAK (1UL << 0)
#define MSR_SLAK (1UL << 1)
#define TSR_TME0 (1UL << 26)
#define ESR_EWGF (1UL << 0)
#define ESR_EPVF (1UL << 1)
#define ESR_BOFF (1UL << 2)
#define RF1R_FMP1 3UL
#define RF1R_FOVR1 (1UL << 4)
#define RF1R_RFOM1 (1UL << 5)
#define IER_FMPIE1 (1UL << 4)
#define TIR_TXRQ 1UL

/* 36 MHz / (6 * (1 + 9 + 2)) = 500 kbit/s, sample point 83.3 % */
#define CAN_BTR_500K 0x00180005UL

static uint8_t started;
static uint8_t busoff_reported;
static volatile can_counters_t cnt;

static int wait_reg(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    uint32_t left = 100000UL;
    while ((*reg & mask) != value)
    {
        if (--left == 0U)
        {
            return -1;
        }
    }
    return 0;
}

int can_init(uint16_t rx_id0, uint16_t rx_id1)
{
    started = 0U;
    RCC->APB2ENR |= (1UL << 2) | (1UL << 0); /* GPIOA, AFIO */
    RCC->APB1ENR |= 1UL << 25;               /* CAN1 */
    RCC->APB1RSTR |= 1UL << 25;
    RCC->APB1RSTR &= ~(1UL << 25);

    /* PA11 input pull-up (recessive when idle), PA12 AF push-pull */
    GPIOA->ODR |= 1UL << 11;
    GPIOA->CRH = (GPIOA->CRH & ~((0xFUL << 12) | (0xFUL << 16))) | (0x8UL << 12) | (0xBUL << 16);

    CAN1->MCR &= ~MCR_SLEEP;
    if (wait_reg(&CAN1->MSR, MSR_SLAK, 0U) != 0)
    {
        return -1;
    }
    CAN1->MCR |= MCR_INRQ;
    if (wait_reg(&CAN1->MSR, MSR_INAK, MSR_INAK) != 0)
    {
        return -1;
    }
    CAN1->MCR = (CAN1->MCR | MCR_ABOM | MCR_INRQ) & ~(MCR_NART | (1UL << 2) | (1UL << 3) |
                                                    (1UL << 5) | (1UL << 7));
    CAN1->BTR = CAN_BTR_500K;
    CAN1->IER = 0U;

    if ((rx_id0 != 0U) || (rx_id1 != 0U))
    {
        CAN1->FMR |= 1UL; /* FINIT */
        CAN1->FA1R &= ~1UL;
        CAN1->FS1R |= 1UL;  /* 32-bit scale */
        CAN1->FM1R |= 1UL;  /* identifier list: two exact IDs */
        CAN1->FFA1R |= 1UL; /* bank 0 -> FIFO1 */
        CAN1->FB[0].FR1 = (uint32_t)rx_id0 << 21;
        CAN1->FB[0].FR2 = (uint32_t)rx_id1 << 21;
        CAN1->FA1R |= 1UL;
        CAN1->FMR &= ~1UL;
        NVIC_ICPR(0) = 1UL << CAN1_RX1_IRQ;
        NVIC_ISER(0) = 1UL << CAN1_RX1_IRQ;
    }

    CAN1->MCR &= ~MCR_INRQ; /* leave init mode: join the bus */
    if (wait_reg(&CAN1->MSR, MSR_INAK, 0U) != 0)
    {
        return -1;
    }
    if ((rx_id0 != 0U) || (rx_id1 != 0U))
    {
        CAN1->IER = IER_FMPIE1;
    }
    started = 1U;
    busoff_reported = 0U;
    return 0;
}

int can_is_started(void)
{
    return started;
}

static void collect_tx(uint32_t tsr)
{
    uint32_t clear = 0U;
    for (uint32_t mb = 0U; mb < 3U; mb++)
    {
        uint32_t rqcp = 1UL << (8U * mb);
        if ((tsr & rqcp) != 0U)
        {
            if ((tsr & (2UL << (8U * mb))) != 0U)
            {
                cnt.tx_done++;
            }
            else if ((tsr & (8UL << (8U * mb))) != 0U)
            {
                cnt.tx_error++;
            }
            clear |= rqcp;
        }
    }
    if (clear != 0U)
    {
        CAN1->TSR = clear; /* write-1-to-clear */
    }
}

int can_send(uint16_t id, const uint8_t data[8])
{
    uint32_t primask;
    uint32_t tsr;
    uint32_t mb;
    uint32_t low = (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) |
                   ((uint32_t)data[3] << 24);
    uint32_t high = (uint32_t)data[4] | ((uint32_t)data[5] << 8) | ((uint32_t)data[6] << 16) |
                    ((uint32_t)data[7] << 24);

    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask)::"memory");
    if (!started || ((CAN1->ESR & ESR_BOFF) != 0U))
    {
        __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
        return -1;
    }
    tsr = CAN1->TSR;
    collect_tx(tsr);
    if ((tsr & TSR_TME0) != 0U)
    {
        mb = 0U;
    }
    else if ((tsr & (TSR_TME0 << 1)) != 0U)
    {
        mb = 1U;
    }
    else if ((tsr & (TSR_TME0 << 2)) != 0U)
    {
        mb = 2U;
    }
    else
    {
        __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
        return -1; /* all three mailboxes pending */
    }
    CAN1->TX[mb].TIR = (uint32_t)id << 21;
    CAN1->TX[mb].TDTR = 8U;
    CAN1->TX[mb].TDLR = low;
    CAN1->TX[mb].TDHR = high;
    CAN1->TX[mb].TIR = ((uint32_t)id << 21) | TIR_TXRQ;
    cnt.tx_enqueued++;
    __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
    return 0;
}

void CAN1_RX1_IRQHandler(void)
{
    if ((CAN1->RF1R & RF1R_FOVR1) != 0U)
    {
        cnt.rx_overflow++;
        CAN1->RF1R = RF1R_FOVR1;
    }
    while ((CAN1->RF1R & RF1R_FMP1) != 0U)
    {
        uint32_t ri = CAN1->RX[1].RIR;
        uint32_t rdt = CAN1->RX[1].RDTR;
        uint32_t rl = CAN1->RX[1].RDLR;
        uint32_t rh = CAN1->RX[1].RDHR;
        uint8_t d[8];
        uint8_t dlc = (uint8_t)(rdt & 0x0FU);
        for (uint32_t i = 0U; i < 4U; i++)
        {
            d[i] = (uint8_t)(rl >> (8U * i));
            d[i + 4U] = (uint8_t)(rh >> (8U * i));
        }
        CAN1->RF1R = RF1R_RFOM1; /* release the FIFO slot */
        if (((ri & 6UL) != 0U) || (dlc > 8U)) /* IDE or RTR set */
        {
            cnt.rx_rejected++;
            continue;
        }
        cnt.rx_frames++;
        can_on_rx((uint16_t)((ri >> 21) & 0x7FFU), d, dlc);
    }
}

void USB_LP_CAN1_RX0_IRQHandler(void)
{
    /* FIFO0 unused */
}

void can_poll(void)
{
    uint32_t primask;
    if (!started)
    {
        return;
    }
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask)::"memory");
    collect_tx(CAN1->TSR);
    __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
    if ((CAN1->ESR & ESR_BOFF) != 0U)
    {
        if (!busoff_reported)
        {
            busoff_reported = 1U;
            log_print("CAN BUS-OFF detected");
        }
    }
    else
    {
        busoff_reported = 0U;
    }
}

void can_get_status(can_status_t *s)
{
    uint32_t esr = CAN1->ESR;
    uint32_t msr = CAN1->MSR;
    s->lec = (uint8_t)((esr >> 4) & 7U);
    s->tec = (uint8_t)(esr >> 16);
    s->rec = (uint8_t)(esr >> 24);
    s->ewgf = (uint8_t)((esr & ESR_EWGF) ? 1U : 0U);
    s->epvf = (uint8_t)((esr & ESR_EPVF) ? 1U : 0U);
    s->boff = (uint8_t)((esr & ESR_BOFF) ? 1U : 0U);
    s->state = (esr & ESR_BOFF) ? CAN_STATE_BUSOFF : (esr & ESR_EPVF) ? CAN_STATE_PASSIVE
                                                                       : CAN_STATE_ACTIVE;
    s->mode = (msr & MSR_SLAK) ? CAN_MODE_SLEEP
              : (msr & MSR_INAK) ? CAN_MODE_STOPPED
                                 : (started ? CAN_MODE_STARTED : CAN_MODE_STOPPED);
}

void can_get_counters(can_counters_t *c)
{
    uint32_t primask;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask)::"memory");
    c->rx_frames = cnt.rx_frames;
    c->rx_overflow = cnt.rx_overflow;
    c->rx_rejected = cnt.rx_rejected;
    c->tx_enqueued = cnt.tx_enqueued;
    c->tx_done = cnt.tx_done;
    c->tx_error = cnt.tx_error;
    __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
}
