#pragma once
#include <cstddef>
#include <cstdint>
#include "motion_engine.h"
#include "sensors/camera.h"
#include "behavior/emotions.h"

bool buddy_ai_start();
struct BuddyStartupSnapshot { bool selftest; const char *phase; unsigned requests, playbacks, frames; };
BuddyStartupSnapshot buddy_ai_startup_snapshot();
struct BuddyIdleChatSnapshot {
    bool selftest, due, used;
    const char *phase;
    int64_t idle_ms;
    unsigned interactions, requests, playbacks, frames, failures;
    unsigned images, silent;
};
BuddyIdleChatSnapshot buddy_ai_idle_chat_snapshot();
struct BuddyPickupReplySnapshot {
    bool selftest, pending;
    const char *phase;
    unsigned detected, requests, playbacks, frames, expired, failures;
};
BuddyPickupReplySnapshot buddy_ai_pickup_reply_snapshot();
void buddy_ai_note_playback_finished(size_t frames);
bool buddy_ai_configured();
bool buddy_ai_ready();
const char *buddy_ai_model();
bool buddy_ai_isolated_read();
struct BuddyAiSnapshot {
    bool ready, conversation_guard, resume_available, conversation_selftest;
    unsigned sessions, recoveries;
    int64_t last_input_age_ms, last_reply_age_ms;
    const char *state;
    unsigned failures, retry_ms, internal_free, internal_largest, failure_free, failure_largest;
    int socket_error;
    const char *socket_stage;
    unsigned confirmed_inputs, ignored_vad_turns;
    bool input_allowed, output_pending, awaiting_tool_reply;
    unsigned microphone_frames_sent, audio_stream_ends, blocking_tool_replies;
    int64_t server_age_ms, reply_wait_ms;
    const char *last_recovery;
    unsigned qualified_voice_turns, empty_voice_boundaries;
    int64_t last_voice_turn_age_ms, last_audio_age_ms, session_age_ms;
    bool resumed_session;
    bool enabled;
    unsigned server_voice_starts, server_voice_ends, last_close_code, last_http_status;
    const char *last_close_reason;
    unsigned planned_renewals, voice_reply_timeouts, generation_timeouts, websocket_closures;
    int64_t recovery_session_age_ms, recovery_server_age_ms, recovery_reply_wait_ms;
    bool recovery_was_resumed, recovery_cloud_heard;
    unsigned usage_prompt_tokens, usage_response_tokens, usage_thought_tokens, empty_transcribed_turns;
    unsigned server_interruptions, interruptions_waiting_reply;
    unsigned silent_keepalives;
    unsigned completed_audio_inputs, ignored_audio_inputs, oversized_audio_inputs, filtered_notices;
    unsigned expression_continuations, empty_clip_releases;
    unsigned topic_updates, topic_restores;
    unsigned topic_count;
    unsigned unfinished_retries, unfinished_sent;
    unsigned tx_failures, setup_failures, voice_tx_failures, wifi_drops;
    unsigned last_tx_offset, last_voice_tx_ms, last_setup_tx_ms;
    int last_transport_errno, last_tls_error;
    const char *last_tx_error;
};
BuddyAiSnapshot buddy_ai_snapshot();
bool buddy_ai_input_allowed();
bool buddy_ai_push_microphone(const int16_t *samples, size_t count);
void buddy_ai_note_speech(bool new_utterance);
void buddy_ai_pause_microphone(bool expect_reply = false);
bool buddy_ai_output_pending();
bool buddy_ai_response_active();
BuddyEmotion buddy_ai_emotion();
bool buddy_ai_waiting_reply();
size_t buddy_ai_output_buffered();
size_t buddy_ai_read_output(int16_t *samples, size_t capacity);
void buddy_ai_motion(BuddyEvent event);
bool buddy_ai_command(const char *line);
void buddy_ai_status();
bool buddy_ai_offer_vision(BuddyVisionFrame frame);
bool buddy_ai_scene_allowed();
