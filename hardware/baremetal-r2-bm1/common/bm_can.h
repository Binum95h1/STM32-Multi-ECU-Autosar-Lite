/*
 * bm_can.h - Minimal register-level bxCAN API for the bare-metal baseline.
 *
 * Same controller settings as the AUTOSAR-lite Can driver (500 kbit/s,
 * BTR=0x00180005, ABOM on, automatic retransmission, FIFO1 + IRQ for RX),
 * but without CanIf/PduR/COM/RTE above it and without DET parameter checks:
 * the application packs the payload and calls can_send() directly, and the
 * RX interrupt hands the frame straight to can_on_rx() in the application.
 */
#ifndef BM_CAN_H
#define BM_CAN_H

#include <stdint.h>

typedef struct
{
    uint8_t lec, tec, rec, ewgf, epvf, boff, state, mode;
} can_status_t;

#define CAN_STATE_ACTIVE 0U
#define CAN_STATE_PASSIVE 1U
#define CAN_STATE_BUSOFF 2U
/* same encoding as the diagnostic byte of the AUTOSAR-lite build */
#define CAN_MODE_STOPPED 0U
#define CAN_MODE_STARTED 1U
#define CAN_MODE_SLEEP 2U

typedef struct
{
    uint32_t rx_frames, rx_overflow, rx_rejected, tx_enqueued, tx_done, tx_error;
} can_counters_t;

/* rx_id0/rx_id1: identifiers accepted into FIFO1 (pass 0,0 for a TX-only node). */
int can_init(uint16_t rx_id0, uint16_t rx_id1);
int can_send(uint16_t id, const uint8_t data[8]);
void can_poll(void); /* collect TX completions, report bus-off once */
void can_get_status(can_status_t *s);
void can_get_counters(can_counters_t *c);
int can_is_started(void);

/* Implemented by the ECU application. Runs in interrupt context. */
void can_on_rx(uint16_t id, const uint8_t data[8], uint8_t dlc);

#endif
