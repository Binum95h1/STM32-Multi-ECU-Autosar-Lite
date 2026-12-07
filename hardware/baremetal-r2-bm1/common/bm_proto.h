/*
 * bm_proto.h - Application protocol v2 helpers (same wire format as the
 * AUTOSAR-lite build, see CAN_CONTRACT.md) and the sequence/session monitor.
 */
#ifndef BM_PROTO_H
#define BM_PROTO_H

#include <stdint.h>

#define PROTO_VERSION 2U
#define PROTO_DLC 8U

#define ID_AIRBAG_TO_MAIN 0x111U
#define ID_MAIN_TO_ABS 0x121U
#define ID_ABS_TO_MAIN 0x122U
#define ID_DIAG_MAIN 0x211U
#define ID_DIAG_ABS 0x212U
#define ID_DIAG_AIRBAG 0x213U

#define SENSOR_INITIALIZING 0U
#define SENSOR_HEALTHY 1U
#define SENSOR_READ_FAULT 2U
#define SENSOR_INIT_FAULT 3U
#define SENSOR_RECOVERING 4U
#define SENSOR_STALE 5U
#define SAMPLE_MAX_AGE_10MS 15U

/* CRC8 poly 0x1D, init 0xFF, xorout 0xFF over ID high, ID low, B0..B6 */
static inline uint8_t crc8_frame(uint16_t id, const uint8_t *d)
{
    uint8_t crc = 0xFFU;
    for (uint8_t i = 0U; i < 9U; i++)
    {
        uint8_t v = (i == 0U) ? (uint8_t)(id >> 8) : (i == 1U) ? (uint8_t)id : d[i - 2U];
        crc ^= v;
        for (uint8_t b = 0U; b < 8U; b++)
        {
            crc = (uint8_t)((crc & 0x80U) ? ((uint32_t)crc << 1) ^ 0x1DU : ((uint32_t)crc << 1));
        }
    }
    return (uint8_t)(crc ^ 0xFFU);
}

static inline void frame_seal(uint16_t id, uint8_t *d, uint8_t session)
{
    d[5] = session;
    d[6] = PROTO_VERSION;
    d[7] = crc8_frame(id, d);
}

static inline int frame_valid(uint16_t id, const uint8_t *d, uint8_t dlc)
{
    return (dlc == 8U) && (d[6] == PROTO_VERSION) && (d[7] == crc8_frame(id, d));
}

static inline uint16_t crc16_ccitt(const char *s, uint16_t n)
{
    uint16_t crc = 0xFFFFU;
    for (uint16_t i = 0U; i < n; i++)
    {
        crc ^= (uint16_t)((uint16_t)(uint8_t)s[i] << 8);
        for (uint8_t b = 0U; b < 8U; b++)
        {
            crc = (uint16_t)((crc & 0x8000U) ? ((uint32_t)crc << 1) ^ 0x1021U : ((uint32_t)crc << 1));
        }
    }
    return crc;
}

/* ---- sequence / session / freshness monitor (same policy as R2D142) ---- */
#define PEER_REJECT 0U
#define PEER_PROGRESS 1U
#define PEER_FIRST 2U
#define PEER_RESTART 3U
#define PEER_RESYNC 4U
#define PEER_DUPLICATE 5U

typedef struct
{
    uint32_t last_tick, accepted, gaps, duplicates, restarts, resyncs, out_of_order, invalid;
    uint8_t last_seq, session, seen, good, cand_seq, cand_seen;
    uint32_t cand_tick;
} peer_t;

void peer_init(peer_t *p);
void peer_invalidate(peer_t *p);
uint8_t peer_receive(peer_t *p, uint8_t seq, uint8_t session, uint32_t ingress, uint32_t timeout);
int peer_healthy(const peer_t *p, uint32_t now, uint32_t timeout);
uint32_t peer_age(const peer_t *p, uint32_t now);

#endif
