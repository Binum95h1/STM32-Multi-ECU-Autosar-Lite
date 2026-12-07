#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "PeerMonitor.h"

static unsigned long checks;

static void Establish(PeerMonitor *peer, uint8_t sequence, uint32_t tick)
{
    Peer_Init(peer);
    assert(Peer_Receive(peer, (uint8_t)(sequence - 2U), 1U, tick - 20U, 500U) == PEER_FIRST);
    assert(Peer_Receive(peer, (uint8_t)(sequence - 1U), 1U, tick - 10U, 500U) == PEER_PROGRESS);
    assert(Peer_Receive(peer, sequence, 1U, tick, 500U) == PEER_PROGRESS);
    assert(Peer_Healthy(peer, tick, 500U));
}

int main(void)
{
    PeerMonitor peer;
    for (unsigned previous = 0U; previous < 256U; previous++) {
        for (unsigned delta = 0U; delta < 256U; delta++) {
            const uint32_t last_tick = UINT32_MAX - 5U;
            const uint32_t now = 4U;
            Establish(&peer, (uint8_t)previous, last_tick);
            const uint8_t result = Peer_Receive(
                &peer, (uint8_t)(previous + delta), 1U, now, 500U);

            if (delta == 0U) {
                assert(result == PEER_DUPLICATE);
                assert(peer.duplicates == 1U && peer.lastTick == last_tick);
            } else if (delta < 128U) {
                assert(result == PEER_PROGRESS);
                assert(peer.gaps == delta - 1U && peer.lastTick == now);
            } else {
                assert(result == PEER_REJECT);
                assert(peer.outOfOrder == 1U && peer.lastTick == last_tick);
            }
            checks++;
        }

        Establish(&peer, (uint8_t)previous, 0U);
        const uint8_t candidate = (uint8_t)(previous + 128U);
        assert(Peer_Receive(&peer, candidate, 1U, 500U, 500U) == PEER_REJECT);
        assert(!Peer_Healthy(&peer, 500U, 500U));
        assert(Peer_Receive(&peer, (uint8_t)(candidate + 1U), 1U, 501U, 500U) == PEER_RESYNC);
        assert(!Peer_Healthy(&peer, 501U, 500U));
        assert(Peer_Receive(&peer, (uint8_t)(candidate + 2U), 1U, 502U, 500U) == PEER_PROGRESS);
        assert(Peer_Receive(&peer, (uint8_t)(candidate + 3U), 1U, 503U, 500U) == PEER_PROGRESS);
        assert(Peer_Healthy(&peer, 503U, 500U));
        checks++;
    }

    for (unsigned session = 0U; session < 256U; session++) {
        Peer_Init(&peer);
        assert(Peer_Receive(&peer, 255U, (uint8_t)session, 0U, 500U) == PEER_FIRST);
        assert(Peer_Receive(&peer, 255U, (uint8_t)(session + 1U), 1U, 500U) == PEER_RESTART);
        assert(peer.restarts == 1U && peer.gaps == 0U && peer.good == 1U);
        assert(!Peer_Healthy(&peer, 1U, 500U));
        checks++;
    }

    Establish(&peer, 1U, UINT32_MAX - 200U);
    assert(Peer_Healthy(&peer, 298U, 500U));
    assert(!Peer_Healthy(&peer, 299U, 500U));
    Peer_Invalidate(&peer);
    assert(!Peer_Healthy(&peer, 0U, 500U));
    printf("FREEZE_PEER_COMBINATIONS_PASS=%lu\n", checks);
    return 0;
}
