#pragma once
#include <cstddef>

namespace live_tx {
// One WebSocket text message, even across a slow uplink. Only the network
// task writes application messages. Control frames are legal between fragments.
constexpr size_t frame_bytes = 2048;
// Allow for TLS and WS overhead within the configured 1440-byte TCP MSS.
// After the initial exchange keep the higher steady-state voice throughput.
constexpr size_t cold_bytes = 1360;
// This client sends the JSON terminator and WebSocket FIN together. A
// disconnected body without that suffix cannot be a completed user command.
// Once a final write has even been attempted, delivery is ambiguous: stop.
struct Delivery {
    bool final_attempted=false;
    constexpr void sending(bool final) { final_attempted |= final; }
    constexpr bool recoverable(bool second_attempt, bool acknowledged, unsigned sent,
                               long long elapsed) const {
        return !second_attempt && !acknowledged && sent && !final_attempted
            && elapsed>=0 && elapsed<7500;
    }
};
static_assert(Delivery{}.recoverable(false,false,1360,300)
    && !Delivery{}.recoverable(true,false,1360,300)
    && !Delivery{}.recoverable(false,true,1360,300)
    && !Delivery{}.recoverable(false,false,1360,7500)
    && !Delivery{true}.recoverable(false,false,1360,300));
static_assert(cold_bytes+80<=1440 && cold_bytes%8==0 && frame_bytes%8==0);
constexpr bool cold_upload(bool confirmed, bool slow_setup, long long session_age_ms) {
    return !confirmed || (slow_setup && session_age_ms < 60000);
}
static_assert(cold_upload(false,false,65000) && cold_upload(true,true,59999)
    && !cold_upload(true,true,60000) && !cold_upload(true,false,30000));

template<class Write>
constexpr bool text(const char *bytes, size_t size, Write write, bool cold=false) {
    if (!bytes || !size) return false;
    const size_t limit = cold ? cold_bytes : frame_bytes;
    for (size_t at = 0; at < size; ) {
        const size_t count = size-at > limit ? limit : size-at;
        if (!write(bytes+at, count, at==0, at+count==size)) return false;
        at += count;
    }
    return true;
}

// Split raw PCM on base64 triplet boundaries. Only the last block may
// contain padding. Never finish a truncated command after a failed write.
template<class Write, class Encode>
constexpr bool audio(const char *prefix, size_t pre, const unsigned char *pcm, size_t size,
           const char *suffix, size_t post, char *scratch, Write write, Encode encode, bool cold=false) {
    const size_t pcm_bytes = (cold ? cold_bytes : frame_bytes) / 4 * 3;
    if (!size || size%2 || !pcm || !scratch || !write(prefix,pre,true,false)) return false;
    for (size_t at = 0; at < size; ) {
        const size_t count = size-at > pcm_bytes ? pcm_bytes : size-at;
        size_t written = 0;
        if (!encode(scratch,frame_bytes+1,&written,pcm+at,count)
            || written != 4*((count+2)/3) || !write(scratch,written,false,false)) return false;
        at += count;
    }
    return write(suffix,post,false,true);
}
}
