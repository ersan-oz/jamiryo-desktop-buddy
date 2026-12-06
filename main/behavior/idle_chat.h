#pragma once
#include <cstdint>
#include <string_view>

// One online opener per meaningful-interaction episode. Raw VAD, camera movement
// and the robot's own voice/gestures do not re-arm it. No persistent writes.
class IdleChatEngine {
public:
    static constexpr int64_t due_ms = 120000, expires_ms = 180000;
    constexpr void activity(int64_t now) { last_activity_ = now; used_ = false; ++interactions_; }
    constexpr int64_t age(int64_t now) const { return now >= last_activity_ ? now-last_activity_ : 0; }
    constexpr bool due(int64_t now) const { return !used_ && age(now) >= due_ms && age(now) < expires_ms; }
    constexpr bool used() const { return used_; }
    constexpr unsigned interactions() const { return interactions_; }
    constexpr const char *phase(int64_t now) const {
        return used_ ? "consumed" : age(now) >= expires_ms ? "skipped" : due(now) ? "due" : "waiting";
    }
    constexpr bool take(int64_t now, bool ready, bool quiet) {
        if (now < last_activity_ || !due(now) || !ready || !quiet) return false;
        used_ = true; // Consume BEFORE a send, so failures/reconnects cannot replay it.
        return true;
    }
private:
    int64_t last_activity_ = 0;
    bool used_ = false;
    unsigned interactions_ = 0;
};

constexpr bool idle_chat_tool_allowed(bool guard, std::string_view name)
{
    return !guard || name == "set_emotion";
}
constexpr bool idle_chat_self_test()
{
    IdleChatEngine e; e.activity(1000);
    if (e.take(120999,true,true) || !e.take(121000,true,true)
        || e.take(121001,true,true) || e.take(900000,true,true)) return false;
    // An answer/manual action creates a new episode.
    e.activity(900001);
    if (e.take(1020000,true,true) || !e.take(1020001,true,true)) return false;
    IdleChatEngine busy; busy.activity(0);
    if (busy.take(120000,false,true) || busy.take(125000,true,false)
        || !busy.take(130000,true,true)) return false;
    IdleChatEngine late; late.activity(0);
    if (late.take(180000,true,true) || late.take(3600000,true,true) || late.used()) return false;
    late.activity(3600001);
    if (!late.take(3720001,true,true)) return false;
    // Self speech, repeated polling and reconnects cannot replay a consumed turn.
    for (int64_t now=1020002;now<1600000;now+=1000) if (e.take(now,true,true)) return false;
    IdleChatEngine bounds;
    for (unsigned i=0;i<32;++i) {
        bounds.activity(i*200000);
        if (!bounds.take(i*200000+120000,true,true) || bounds.take(i*200000+120001,true,true)) return false;
    }
    return idle_chat_tool_allowed(true,"set_emotion") && !idle_chat_tool_allowed(true,"turn_head")
        && !idle_chat_tool_allowed(true,"look_around") && !idle_chat_tool_allowed(true,"remember_fact")
        && !idle_chat_tool_allowed(true,"home_assistant") && idle_chat_tool_allowed(false,"turn_head");
}
static_assert(idle_chat_self_test(), "Idle openers must respect 120s, busy/offline expiry, one-send episodes, rearming and tool limits");
