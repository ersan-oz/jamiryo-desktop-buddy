#pragma once
#include <cstdint>

// An intentional physical interaction is not an unsolicited room observation.
// Wait for the current turn/handling noise, without the 45s scene-comment guard.
class PickupReplyEngine {
public:
    static constexpr int64_t expiry_ms = 12000, cooldown_ms = 15000;
    constexpr bool offer(int64_t occurred, int64_t now) {
        expire(now);
        if (pending_ || occurred < 0 || now < occurred || now-occurred >= expiry_ms
            || (sent_ && (occurred < last_sent_ || occurred-last_sent_ < cooldown_ms))) return false;
        occurred_ = occurred; pending_ = true; return true;
    }
    constexpr bool expire(int64_t now) {
        if (!pending_ || (now >= occurred_ && now-occurred_ < expiry_ms)) return false;
        pending_ = false; return true;
    }
    constexpr bool take(int64_t now, bool ready, bool quiet) {
        expire(now);
        if (!pending_ || !ready || !quiet) return false;
        pending_ = false; sent_ = true; last_sent_ = now; return true;
    }
    constexpr bool pending() const { return pending_; }
private:
    bool pending_ = false, sent_ = false;
    int64_t occurred_ = 0, last_sent_ = 0;
};

constexpr bool pickup_reply_self_test()
{
    PickupReplyEngine e;
    // A microphone-busy pickup survives until the current user turn ends.
    if (!e.offer(1000,1000) || e.take(1100,true,false) || !e.pending()
        || e.take(2500,false,true) || !e.take(3000,true,true) || e.take(3100,true,true)) return false;
    // Do not let a tilt/settle event replace the independent pickup queue, or
    // repeated Move events refresh its TTL/circumvent its one-send cooldown.
    if (e.offer(4000,4000) || e.offer(17999,17999) || !e.offer(18000,18000)
        || e.offer(20000,20000) || !e.expire(30000) || e.take(30000,true,true)) return false;
    if (!e.offer(31000,31000) || !e.take(31000,true,true)) return false;
    PickupReplyEngine stale;
    if (stale.offer(1000,13000) || stale.offer(2000,1000) || stale.offer(-1,0)
        || !stale.offer(1000,12999) || !stale.expire(13000)) return false;
    PickupReplyEngine deferred;
    return deferred.offer(5000,5000) && !deferred.offer(6000,6000)
        && !deferred.take(16000,true,false) && !deferred.take(17000,true,true)
        && !deferred.pending();
}
static_assert(pickup_reply_self_test(), "Pickup speech must defer safely, expire, avoid repeat and re-arm");
