#pragma once
#include <algorithm>
#include <cstdint>

namespace live_health {
// An eye update never asks for more conversation. Only the two fixed
// one-line events can need a continuation if the model sent eyes alone.
constexpr bool continue_fixed_line(bool greeting, bool pickup, bool audible)
{
    return !audible && (greeting || pickup);
}
static_assert(continue_fixed_line(true,false,false)
    && continue_fixed_line(false,true,false)
    && !continue_fixed_line(false,false,false)
    && !continue_fixed_line(true,false,true)
    && !continue_fixed_line(false,true,true));
// Give a non-blocking eye update a chance to arrive alongside speech.
// Only one continuation per clip, and never after silence was requested.
constexpr bool resume_expression(bool waiting, bool audio, bool ignored, bool continued)
{
    return waiting && !audio && !ignored && !continued;
}
constexpr bool finished_empty(int64_t now, int64_t boundary, bool waiting, bool active)
{
    return waiting && !active && boundary>0 && now-boundary>=3500;
}
static_assert(resume_expression(true,false,false,false)
    && !resume_expression(true,true,false,false)
    && !resume_expression(true,false,true,false)
    && !resume_expression(true,false,false,true)
    && !resume_expression(false,false,false,false));
static_assert(!finished_empty(4499,1000,true,false)
    && finished_empty(4500,1000,true,false)
    && !finished_empty(5000,1000,true,true)
    && !finished_empty(5000,1000,false,false)
    && !finished_empty(5000,0,true,false));
constexpr int64_t reply_timeout_ms = 20000;
// A peer closed the socket before minute six and then rejected resumption.
// Rotate during a quiet gap, leaving room for a follow-up to the last reply.
constexpr int64_t renewal_age_ms = 4 * 60 * 1000;
constexpr bool renewal_gap(int64_t now, int64_t last_input, int64_t last_reply)
{
    const auto latest = std::max(last_input,last_reply);
    return latest<=0 || now-latest>=15000;
}
static_assert(renewal_gap(241000,0,0) && !renewal_gap(241000,240000,0)
    && !renewal_gap(241000,200000,227000) && renewal_gap(241000,200000,226000));
constexpr bool microphone_turn_allowed(bool ready, bool output_pending, bool recognized_reply_wait)
{
    return ready && !output_pending && !recognized_reply_wait;
}
static_assert(microphone_turn_allowed(true,false,false)
    && !microphone_turn_allowed(true,false,true)
    && !microphone_turn_allowed(true,true,false)
    && !microphone_turn_allowed(false,false,false),
    "Once a finished spoken request is recognized, motor noise must not interrupt its answer");
enum class CloseAction { Retry, FreshSession, QuotaBackoff, AuthenticationStop };
constexpr CloseAction close_action(unsigned code, bool quota, bool authentication)
{
    if (authentication) return CloseAction::AuthenticationStop;
    if (quota) return CloseAction::QuotaBackoff;
    // 1008 alone is not proof of invalid credentials. Session policy/expiry
    // cannot disable a previously working companion for the whole boot.
    if (code == 1007 || code == 1008) return CloseAction::FreshSession;
    return CloseAction::Retry;
}
constexpr bool close_action_self_test()
{
    return close_action(1008,false,false) == CloseAction::FreshSession
        && close_action(1007,false,false) == CloseAction::FreshSession
        && close_action(1008,true,false) == CloseAction::QuotaBackoff
        && close_action(1008,false,true) == CloseAction::AuthenticationStop
        && close_action(1000,false,false) == CloseAction::Retry
        && close_action(1011,false,false) == CloseAction::Retry;
}
static_assert(close_action_self_test(), "Session closure alone cannot permanently disable listening");
constexpr bool fresh_after_reply_failure(bool rejected_resume, bool awaiting_tool_reply, unsigned prior_unanswered)
{
    return rejected_resume || awaiting_tool_reply || prior_unanswered >= 1;
}
constexpr bool keep_waiting_for_tool_audio(bool awaiting_tool_reply, bool turn_has_audio)
{
    return awaiting_tool_reply && !turn_has_audio;
}
// Only actual response audio or a blocking tool handoff acknowledges a spoken
// request. Empty turn boundaries and unrelated session metadata are not replies.
constexpr bool voice_reply_acknowledged(bool audio, bool blocking_tool)
{
    return audio || blocking_tool;
}
constexpr int64_t preserve_voice_wait(int64_t pending_since, int64_t now, bool qualified)
{
    return pending_since > 0 ? pending_since : qualified ? now : 0;
}
constexpr int64_t wait_after_transcription(int64_t pending_since, int64_t now, bool microphone_active, bool has_audio)
{
    return preserve_voice_wait(pending_since,now,!microphone_active && !has_audio);
}
static_assert(wait_after_transcription(0,1000,true,false)==0
    && wait_after_transcription(0,1000,false,false)==1000
    && wait_after_transcription(0,1000,false,true)==0
    && wait_after_transcription(700,1000,true,false)==700,
    "Streaming recognition must not start the reply timeout before the person finishes speaking");
constexpr bool keep_waiting_for_voice(int64_t pending_since, bool turn_has_audio)
{
    return pending_since > 0 && !turn_has_audio;
}
constexpr bool voice_wait_self_test()
{
    // Regression sequence: qualified speech, short new VAD onset, empty
    // server boundary, then metadata. None may postpone or acknowledge it.
    const auto pending = preserve_voice_wait(0, 1000, true);
    const auto noise = preserve_voice_wait(pending, 5000, false);
    const auto next_speech = preserve_voice_wait(noise, 17000, true);
    return pending == 1000 && noise == pending && next_speech == pending
        && preserve_voice_wait(0, 5000, false) == 0
        && keep_waiting_for_voice(next_speech, false)
        && !keep_waiting_for_voice(0, false) && !keep_waiting_for_voice(pending, true)
        && !voice_reply_acknowledged(false, false)
        && voice_reply_acknowledged(true, false) && voice_reply_acknowledged(false, true);
}
static_assert(voice_wait_self_test(), "Noise and empty boundaries must not erase an unanswered spoken request");
static_assert(fresh_after_reply_failure(false,true,0) && fresh_after_reply_failure(true,false,0)
    && fresh_after_reply_failure(false,false,1) && !fresh_after_reply_failure(false,false,0)
    && keep_waiting_for_tool_audio(true,false) && !keep_waiting_for_tool_audio(true,true)
    && !keep_waiting_for_tool_audio(false,false),
    "A missing post-tool answer must not resume a wedged tool turn or complete on an empty mic boundary");

// Transient failures never turn off a companion left running overnight.
// Clamp before shifting so an arbitrarily long outage remains safe.
constexpr int64_t retry_delay_ms(unsigned failures)
{
    return std::min<int64_t>(30000, 1000LL << std::min(failures ? failures - 1 : 0, 5U));
}
constexpr bool reply_stalled(int64_t now, int64_t waiting_since, bool receiving_speech)
{
    return waiting_since > 0 && !receiving_speech && now - waiting_since >= reply_timeout_ms;
}
constexpr bool renew_when_idle(int64_t now, int64_t connected_at, bool idle)
{
    return connected_at > 0 && idle && now - connected_at >= renewal_age_ms;
}

inline bool self_test()
{
    // No false recovery during silence or while a person is still speaking.
    if (reply_stalled(900000, 0, false) || reply_stalled(21000, 1000, true)
        || reply_stalled(20999, 1000, false) || !reply_stalled(21000, 1000, false)) return false;
    // A missing first packet, a late complete response and planned rotation.
    if (renew_when_idle(renewal_age_ms + 1000, 1000, false)
        || renew_when_idle(renewal_age_ms + 999, 1000, true)
        || !renew_when_idle(renewal_age_ms + 1000, 1000, true)) return false;
    // More than five failures, including overflow-sized counters, keep retrying.
    return close_action_self_test() && voice_wait_self_test() && retry_delay_ms(1) == 1000 && retry_delay_ms(2) == 2000 && retry_delay_ms(5) == 16000 && retry_delay_ms(6) == 30000
        && retry_delay_ms(1000) == 30000 && retry_delay_ms(UINT32_MAX) == 30000;
}
} // namespace live_health
