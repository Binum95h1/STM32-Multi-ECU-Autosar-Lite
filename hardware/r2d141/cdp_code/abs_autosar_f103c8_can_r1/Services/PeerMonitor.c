#include "PeerMonitor.h"
#include <string.h>
void Peer_Init(PeerMonitor *p)
{
    (void)memset(p, 0, sizeof(*p));
}
void Peer_Invalidate(PeerMonitor *p)
{
    p->invalid++;
    p->good = 0U;
}
uint32 Peer_Age(const PeerMonitor *p, uint32 now)
{
    return p->seen ? (uint32)(now - p->lastTick) : 0xFFFFFFFFUL;
}
boolean Peer_Healthy(const PeerMonitor *p, uint32 now, uint32 timeout)
{
    return (p->seen && p->good >= 3U && Peer_Age(p, now) < timeout) ? TRUE : FALSE;
}
uint8 Peer_Receive(PeerMonitor *p, uint8 seq, uint8 session, uint32 ingress, uint32 timeout)
{
    uint8 result = PEER_PROGRESS;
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
    else if (seq == p->lastSeq)
    {
        p->duplicates++;
        return PEER_DUPLICATE;
    }
    else if ((uint32)(ingress - p->lastTick) >= timeout)
    {
        uint8 delta = (uint8)(seq - p->lastSeq);
        if (delta >= 128U && !(p->candidateSeen && (uint8)(seq - p->candidateSeq) > 0U &&
                               (uint8)(seq - p->candidateSeq) < 128U &&
                               (uint32)(ingress - p->candidateTick) < timeout))
        {
            p->candidateSeq = seq;
            p->candidateTick = ingress;
            p->candidateSeen = 1U;
            p->outOfOrder++;
            p->good = 0U;
            return PEER_REJECT;
        }
        result = PEER_RESYNC;
        p->resyncs++;
        p->good = 0U;
    }
    else
    {
        uint8 delta = (uint8)(seq - p->lastSeq);
        if (delta >= 128U)
        {
            p->outOfOrder++;
            return PEER_REJECT;
        }
        p->gaps += (uint32)(delta - 1U);
    }
    p->candidateSeen = 0U;
    p->seen = 1U;
    p->lastSeq = seq;
    p->session = session;
    p->lastTick = ingress;
    p->accepted++;
    if (p->good < 3U)
        p->good++;
    return result;
}
