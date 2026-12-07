/*
 * bm_peer.c - Counter/session freshness monitor for one received stream.
 */
#include "bm_proto.h"
#include <string.h>

void peer_init(peer_t *p)
{
    (void)memset(p, 0, sizeof(*p));
}

void peer_invalidate(peer_t *p)
{
    p->invalid++;
    p->good = 0U;
}

uint32_t peer_age(const peer_t *p, uint32_t now)
{
    return p->seen ? (uint32_t)(now - p->last_tick) : 0xFFFFFFFFUL;
}

int peer_healthy(const peer_t *p, uint32_t now, uint32_t timeout)
{
    return p->seen && (p->good >= 3U) && (peer_age(p, now) < timeout);
}

uint8_t peer_receive(peer_t *p, uint8_t seq, uint8_t session, uint32_t ingress, uint32_t timeout)
{
    uint8_t result = PEER_PROGRESS;

    if (!p->seen)
    {
        result = PEER_FIRST;
        p->good = 0U;
    }
    else if (session != p->session)
    {
        result = PEER_RESTART;
        p->restarts++;
        p->good = 0U;
    }
    else if (seq == p->last_seq)
    {
        p->duplicates++;
        return PEER_DUPLICATE;
    }
    else if ((uint32_t)(ingress - p->last_tick) >= timeout)
    {
        uint8_t delta = (uint8_t)(seq - p->last_seq);
        uint8_t cand_delta = (uint8_t)(seq - p->cand_seq);
        if ((delta >= 128U) && !(p->cand_seen && (cand_delta > 0U) && (cand_delta < 128U) &&
                                 ((uint32_t)(ingress - p->cand_tick) < timeout)))
        {
            p->cand_seq = seq;
            p->cand_tick = ingress;
            p->cand_seen = 1U;
            p->out_of_order++;
            p->good = 0U;
            return PEER_REJECT;
        }
        result = PEER_RESYNC;
        p->resyncs++;
        p->good = 0U;
    }
    else
    {
        uint8_t delta = (uint8_t)(seq - p->last_seq);
        if (delta >= 128U)
        {
            p->out_of_order++;
            return PEER_REJECT;
        }
        p->gaps += (uint32_t)(delta - 1U);
    }
    p->cand_seen = 0U;
    p->seen = 1U;
    p->last_seq = seq;
    p->session = session;
    p->last_tick = ingress;
    p->accepted++;
    if (p->good < 3U)
    {
        p->good++;
    }
    return result;
}
