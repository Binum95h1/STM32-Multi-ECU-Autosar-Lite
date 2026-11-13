#ifndef PEER_MONITOR_H
#define PEER_MONITOR_H
#include "Std_Types.h"
#define PEER_REJECT 0U
#define PEER_PROGRESS 1U
#define PEER_FIRST 2U
#define PEER_RESTART 3U
#define PEER_RESYNC 4U
#define PEER_DUPLICATE 5U
typedef struct
{
    uint32 lastTick, accepted, gaps, duplicates, restarts, resyncs, outOfOrder, invalid;
    uint8 lastSeq, session, seen, good, candidateSeq, candidateSeen;
    uint32 candidateTick;
} PeerMonitor;
void Peer_Init(PeerMonitor *p);
void Peer_Invalidate(PeerMonitor *p);
uint8 Peer_Receive(PeerMonitor *p, uint8 seq, uint8 session, uint32 ingress, uint32 timeout);
boolean Peer_Healthy(const PeerMonitor *p, uint32 now, uint32 timeout);
uint32 Peer_Age(const PeerMonitor *p, uint32 now);
#endif
