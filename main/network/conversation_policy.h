#pragma once
#include <algorithm>
#include <cstdint>

namespace conversation_policy {
inline constexpr int64_t autonomous_quiet_ms = 45000;
inline constexpr int context_trigger_tokens = 32768, context_target_tokens = 16384;
constexpr bool recover_voice_timeout(bool confirmed, unsigned /*voice_starts*/, unsigned /*baseline*/)
{
    // A quiet Live connection need not send application JSON. Local level
    // detection and cloud VAD both hear gear/tap noise. Only recognized words
    // establish a user reply that can time out. Transport ping/pong handles
    // actual connection loss, and planned renewal handles connection lifetime.
    return confirmed;
}
static_assert(!recover_voice_timeout(false,3,3)
    && !recover_voice_timeout(false,4,3)
    && recover_voice_timeout(true,3,3),
    "Neither prolonged silence nor cloud-rejected noise proves a failed spoken request");

// User speech and the reply both reserve the conversational floor. A pause
// between follow-up questions is not permission to start a sensor conversation.
constexpr bool allow_autonomous(int64_t now, int64_t last_input, int64_t last_reply)
{
    const int64_t latest = std::max(last_input, last_reply);
    return latest <= 0 || (now >= latest && now - latest >= autonomous_quiet_ms);
}

constexpr bool self_test()
{
    return allow_autonomous(0, 0, 0)
        && !allow_autonomous(3000, 1000, 0)
        && !allow_autonomous(45999, 1000, 0)
        && allow_autonomous(46000, 1000, 0)
        && !allow_autonomous(46000, 1000, 5000)
        && allow_autonomous(50000, 1000, 5000)
        && !allow_autonomous(1000, 2000, 0)
        && !allow_autonomous(100000, 99000, 5000)
        && !recover_voice_timeout(false,3,3)
        && !recover_voice_timeout(false,4,3)
        && recover_voice_timeout(true,3,3)
        && context_target_tokens > 0 && context_trigger_tokens > context_target_tokens;
}
static_assert(self_test(), "Autonomous observations must respect an ongoing user conversation");
}
