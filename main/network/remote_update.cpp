#include "remote_update.h"
#include "firmware_update.h"
#include "servo/head_servo.h"
#include "buddy.h"
#include "display/eyes.h"
#include "behavior/presence.h"
#include "behavior/idle_sleep.h"
#include "audio/microphone.h"
#include "sensors/camera.h"
#include "gemini_live.h"
#include "home_assistant.h"
#include "home_messenger.h"
#include "conversation_policy.h"
#include "object_search.h"
#include "idle_scene.h"
#include "esp_app_desc.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_system.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "psa/crypto.h"
#include "cJSON.h"
#include <atomic>
#include <cstring>
#include <cstdio>
#include <initializer_list>

namespace {
constexpr char tag[] = "buddy_remote";
constexpr unsigned http_port = 3232, discovery_port = 3233;
constexpr char probe[] = "JAMIRYO_DISCOVER_V1";
httpd_handle_t server = nullptr;
SemaphoreHandle_t mutex = nullptr;
uint8_t pairing_key[32]{};
bool paired = false;
char device_id[32]{}, nonce[65]{};
int64_t nonce_at = 0, retry_at = 0;
std::atomic<bool> connected{false};
int64_t now_ms() { return esp_timer_get_time() / 1000; }
void hex(const uint8_t *data, size_t size, char *out)
{
    for (size_t i = 0; i < size; ++i) std::snprintf(out + 2 * i, 3, "%02x", data[i]);
}
bool unhex(const char *value, uint8_t *out)
{
    if (!value || std::strlen(value) != 64) return false;
    for (unsigned i = 0; i < 32; ++i) {
        unsigned byte = 0;
        for (unsigned j = 0; j < 2; ++j) {
            const char c = value[2*i+j];
            if (c >= '0' && c <= '9') byte = byte * 16 + c - '0';
            else if (c >= 'a' && c <= 'f') byte = byte * 16 + c - 'a' + 10;
            else return false;
        }
        out[i] = byte;
    }
    return true;
}
bool station(esp_netif_ip_info_t &info)
{
    auto *net = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    return connected.load() && net && esp_netif_get_ip_info(net, &info) == ESP_OK && info.ip.addr;
}
bool local_peer(uint32_t peer, const esp_netif_ip_info_t &info)
{
    return peer && (peer & info.netmask.addr) == (info.ip.addr & info.netmask.addr);
}
uint32_t ipv4(const sockaddr_storage &address)
{
    if (address.ss_family == AF_INET) return reinterpret_cast<const sockaddr_in *>(&address)->sin_addr.s_addr;
    if (address.ss_family == AF_INET6) {
        const auto &ip = reinterpret_cast<const sockaddr_in6 *>(&address)->sin6_addr;
        uint32_t result = 0;
        if (IN6_IS_ADDR_V4MAPPED(&ip)) std::memcpy(&result, ip.s6_addr + 12, 4);
        return result;
    }
    return 0;
}
bool lan_request(httpd_req_t *request)
{
    esp_netif_ip_info_t info{}; sockaddr_storage local{}, peer{};
    socklen_t size = sizeof(local); const int socket = httpd_req_to_sockfd(request);
    if (!station(info) || getsockname(socket, reinterpret_cast<sockaddr *>(&local), &size)) return false;
    size = sizeof(peer);
    return !getpeername(socket, reinterpret_cast<sockaddr *>(&peer), &size)
        && ipv4(local) == info.ip.addr && local_peer(ipv4(peer), info);
}
esp_err_t deny(httpd_req_t *request, httpd_err_code_t code, const char *message)
{
    httpd_resp_set_hdr(request, "Connection", "close");
    const auto result = httpd_resp_send_err(request, code, message);
    httpd_sess_trigger_close(request->handle, httpd_req_to_sockfd(request)); return result;
}
cJSON *identity()
{
    auto *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "project", "desktop_buddy");
    cJSON_AddNumberToObject(root, "protocol", 1);
    cJSON_AddStringToObject(root, "device_id", device_id);
    cJSON_AddNumberToObject(root, "port", http_port);
    cJSON_AddStringToObject(root, "version", esp_app_get_description()->version);
    xSemaphoreTake(mutex, portMAX_DELAY); cJSON_AddBoolToObject(root, "paired", paired); xSemaphoreGive(mutex);
    return root;
}
esp_err_t json(httpd_req_t *request, cJSON *root)
{
    char *wire = cJSON_PrintUnformatted(root); cJSON_Delete(root);
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const auto result = httpd_resp_send(request, wire ? wire : "{}", HTTPD_RESP_USE_STRLEN);
    cJSON_free(wire); return result;
}
esp_err_t status(httpd_req_t *request)
{
    if (!lan_request(request)) return deny(request, HTTPD_403_FORBIDDEN, "Local station network only.");
    auto *root = identity(); const auto *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state{}; uint8_t digest[32]{}; char digest_hex[65]{};
    const bool ready = running && esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_VALID;
    cJSON_AddBoolToObject(root, "ready", ready); cJSON_AddBoolToObject(root, "busy", buddy_ota_busy());
    cJSON_AddStringToObject(root, "slot", running ? running->label : "unknown");
    cJSON_AddNumberToObject(root, "uptime_ms", now_ms());
    cJSON_AddNumberToObject(root, "reset_reason", esp_reset_reason());
    const auto head = buddy_head_snapshot(); auto *motor = cJSON_AddObjectToObject(root, "head");
    cJSON_AddBoolToObject(motor, "available", head.available); cJSON_AddBoolToObject(motor, "moving", head.moving);
    cJSON_AddBoolToObject(motor, "manual_active", head.manual); cJSON_AddStringToObject(motor, "mode", head.mode);
    cJSON_AddNumberToObject(motor, "pulse_us", head.pulse_us); cJSON_AddNumberToObject(motor, "target_us", head.target_us);
    cJSON_AddNumberToObject(motor, "requested_degrees", head.requested_degrees);
    cJSON_AddNumberToObject(motor, "voice_requests", head.voice_requests);
    cJSON_AddBoolToObject(motor, "voice_selftest_pass", head.voice_selftest);
    cJSON_AddBoolToObject(motor, "natural_motion_selftest_pass", head_natural_motion_self_test());
    cJSON_AddBoolToObject(motor, "output_smoothing_selftest_pass", head.output_selftest);
    cJSON_AddNumberToObject(motor, "max_output_step_us", head.max_output_step_us);
    cJSON_AddBoolToObject(motor, "actions_selftest_pass", head.actions_selftest);
    cJSON_AddBoolToObject(motor, "scan_active", head.scan_active);
    cJSON_AddNumberToObject(motor, "scan_requests", head.scan_requests);
    cJSON_AddNumberToObject(motor, "scans_completed", head.scans_completed);
    cJSON_AddNumberToObject(motor, "gesture_moves", head.gesture_moves);
    cJSON_AddStringToObject(motor, "routine_phase", head.routine_phase);
    const auto head_settings = buddy_head_follow_settings();
    cJSON_AddBoolToObject(motor, "automatic_enabled", head_settings.enabled);
    cJSON_AddBoolToObject(motor, "reverse", head_settings.reverse);
    const auto tracking = buddy_camera_motion_snapshot(); const auto tracking_head = buddy_head_motion_follow_snapshot();
    auto *attention = cJSON_AddObjectToObject(root, "motion_tracking");
    cJSON_AddStringToObject(attention, "source", "local_frame_difference");
    cJSON_AddBoolToObject(attention, "available", tracking.available);
    cJSON_AddBoolToObject(attention, "detector_selftest_pass", tracking.selftest);
    cJSON_AddBoolToObject(attention, "controller_selftest_pass", tracking_head.selftest);
    cJSON_AddBoolToObject(attention, "sampling", tracking.sampling && tracking_head.sampling);
    cJSON_AddStringToObject(attention, "paused_by", tracking_head.paused_by);
    const auto sleep = buddy_idle_snapshot();
    cJSON_AddStringToObject(attention, "sleep_stage", buddy_sleep_name(sleep.stage));
    cJSON_AddNumberToObject(attention, "idle_ms", sleep.idle_ms);
    cJSON_AddBoolToObject(attention, "active", tracking_head.active);
    cJSON_AddNumberToObject(attention, "frames", tracking.frames);
    cJSON_AddNumberToObject(attention, "targets", tracking.targets);
    cJSON_AddNumberToObject(attention, "moves", tracking_head.moves);
    cJSON_AddNumberToObject(attention, "completed", tracking_head.completed);
    cJSON_AddNumberToObject(attention, "canceled", tracking_head.canceled);
    cJSON_AddNumberToObject(attention, "observations", tracking_head.frames);
    cJSON_AddNumberToObject(attention, "candidates", tracking.candidates);
    cJSON_AddNumberToObject(attention, "changed_cells", tracking.changed_cells);
    cJSON_AddNumberToObject(attention, "region_cells", tracking.region_cells);
    cJSON_AddNumberToObject(attention, "threshold", tracking.threshold);
    cJSON_AddNumberToObject(attention, "frame_gap_ms", tracking.frame_gap_ms);
    cJSON_AddNumberToObject(attention, "broad_rejections", tracking.broad_rejections);
    cJSON_AddNumberToObject(attention, "resets", tracking.resets);
    cJSON_AddNumberToObject(attention, "x_milli", tracking.x_milli);
    cJSON_AddNumberToObject(attention, "target_age_ms", tracking.target_age_ms);
    const auto object = buddy_object_snapshot(); auto *search = cJSON_AddObjectToObject(root, "object_search");
    cJSON_AddBoolToObject(search, "active", object.active); cJSON_AddBoolToObject(search, "selftest_pass", object.selftest);
    cJSON_AddStringToObject(search, "state", object.state);
    cJSON_AddNumberToObject(search, "searches", object.searches); cJSON_AddNumberToObject(search, "panoramas", object.panoramas);
    cJSON_AddNumberToObject(search, "aimed", object.aimed); cJSON_AddNumberToObject(search, "misses", object.misses);
    cJSON_AddNumberToObject(search, "failures", object.failures);
    const auto person = buddy_head_person_snapshot(); auto *gaze = cJSON_AddObjectToObject(root, "conversation_gaze");
    cJSON_AddBoolToObject(gaze, "active", person.active); cJSON_AddBoolToObject(gaze, "selftest_pass", person.selftest);
    cJSON_AddStringToObject(gaze, "phase", person.phase);
    cJSON_AddNumberToObject(gaze, "starts", person.starts); cJSON_AddNumberToObject(gaze, "matched", person.matched);
    cJSON_AddNumberToObject(gaze, "not_found", person.not_found); cJSON_AddNumberToObject(gaze, "canceled", person.canceled);
    cJSON_AddNumberToObject(gaze, "frames", person.frames);
    auto *motion = cJSON_AddObjectToObject(root, "motion");
    cJSON_AddBoolToObject(motion, "selftest_pass", buddy_motion_selftest_pass());
    cJSON_AddNumberToObject(motion, "move_acceleration_g", motion_settings::move_acceleration_g);
    cJSON_AddNumberToObject(motion, "move_rotation_dps", motion_settings::move_rotation_dps);
    cJSON_AddNumberToObject(motion, "move_hold_ms", motion_settings::move_hold_ms);
    const auto sensed = buddy_motion_snapshot();
    cJSON_AddNumberToObject(motion, "dynamic_g", sensed.dynamic_g);
    cJSON_AddNumberToObject(motion, "rotation_dps", sensed.rotation_dps);
    cJSON_AddNumberToObject(motion, "peak_dynamic_g", sensed.peak_dynamic_g);
    cJSON_AddNumberToObject(motion, "peak_rotation_dps", sensed.peak_rotation_dps);
    cJSON_AddBoolToObject(motion, "output_suppressed", sensed.output_suppressed);
    cJSON_AddBoolToObject(motion, "microphone_active", sensed.microphone_active);
    cJSON_AddBoolToObject(motion, "servo_suppressed", sensed.servo_suppressed);
    cJSON_AddNumberToObject(motion, "samples", sensed.samples);
    cJSON_AddNumberToObject(motion, "moves", sensed.moves);
    cJSON_AddNumberToObject(motion, "shakes", sensed.shakes);
    cJSON_AddNumberToObject(motion, "tilts", sensed.tilts);
    cJSON_AddNumberToObject(motion, "sample_age_ms", sensed.sample_age_ms);
    const auto face = buddy_display_snapshot(); auto *display = cJSON_AddObjectToObject(root, "display");
    cJSON_AddBoolToObject(display, "available", face.available);
    cJSON_AddBoolToObject(display, "renderer_selftest_pass", face.renderer_selftest);
    cJSON_AddBoolToObject(display, "pickup_visible", face.pickup_visible);
    cJSON_AddNumberToObject(display, "frames", face.frames);
    cJSON_AddNumberToObject(display, "write_errors", face.write_errors);
    cJSON_AddNumberToObject(display, "pickups", face.pickups);
    cJSON_AddNumberToObject(display, "last_pickup_age_ms", face.last_pickup_age_ms);
    const auto presence = buddy_presence_snapshot(); auto *character = cJSON_AddObjectToObject(root, "presence");
    cJSON_AddBoolToObject(character, "selftest_pass", buddy_presence_selftest_pass());
    cJSON_AddStringToObject(character, "emotion", buddy_emotion_name(presence.emotion));
    cJSON_AddNumberToObject(character, "energy", presence.energy);
    cJSON_AddNumberToObject(character, "curiosity", presence.curiosity);
    cJSON_AddNumberToObject(character, "comfort", presence.comfort);
    cJSON_AddNumberToObject(character, "blinks", presence.blinks);
    cJSON_AddNumberToObject(character, "double_blinks", presence.double_blinks);
    cJSON_AddNumberToObject(character, "slow_blinks", presence.slow_blinks);
    cJSON_AddNumberToObject(character, "glances", presence.glances);
    cJSON_AddNumberToObject(character, "engagements", presence.engagements);
    cJSON_AddNumberToObject(character, "head_sequence", presence.head_sequence);
    const auto camera = buddy_camera_snapshot(); auto *view = cJSON_AddObjectToObject(root, "camera");
    cJSON_AddBoolToObject(view, "available", camera.available);
    cJSON_AddBoolToObject(view, "enabled", camera.enabled);
    cJSON_AddNumberToObject(view, "rotation_degrees", camera.rotation_degrees);
    cJSON_AddBoolToObject(view, "orientation_verified", camera.orientation_verified);
    cJSON_AddBoolToObject(view, "rotation_selftest_pass", camera.rotation_selftest);
    cJSON_AddNumberToObject(view, "rotated_frames", camera.rotated_frames);
    cJSON_AddNumberToObject(view, "rotation_max_us", camera.rotation_max_us);
    cJSON_AddNumberToObject(view, "captured", camera.captured);
    cJSON_AddNumberToObject(view, "photos", camera.photos);
    const auto home = buddy_home_snapshot(); auto *homes = cJSON_AddObjectToObject(root, "home_profiles");
    cJSON_AddBoolToObject(homes, "storage_ready", home.storage_ready);
    cJSON_AddBoolToObject(homes, "selftest_pass", home.selftest);
    cJSON_AddBoolToObject(homes, "gemini_configured", home.gemini_configured);
    cJSON_AddNumberToObject(homes, "schema", home.schema); cJSON_AddNumberToObject(homes, "count", home.profiles);
    cJSON_AddNumberToObject(homes, "worker_stack_min_bytes", home.worker_stack_min_bytes);
    buddy_home_memory_status(cJSON_AddObjectToObject(root,"home_memory"));
    const auto last_photo = buddy_home_photo_snapshot(); auto *photo_diag = cJSON_AddObjectToObject(root,"home_photo");
    cJSON_AddBoolToObject(photo_diag,"active",last_photo.active);
    cJSON_AddStringToObject(photo_diag,"phase",last_photo.phase);
    cJSON_AddNumberToObject(photo_diag,"attempts",last_photo.attempts);
    cJSON_AddNumberToObject(photo_diag,"completed",last_photo.completed);
    cJSON_AddNumberToObject(photo_diag,"failed",last_photo.failed);
    cJSON_AddNumberToObject(photo_diag,"stack_min_bytes",last_photo.stack_min);
    cJSON_AddBoolToObject(photo_diag,"previous_boot_panicked_after_photo_stage",last_photo.previous_panic);
    cJSON_AddStringToObject(photo_diag,"previous_phase",last_photo.previous_phase);
    cJSON_AddNumberToObject(photo_diag,"previous_stack_min_bytes",last_photo.previous_stack_min);
    cJSON_AddNumberToObject(photo_diag,"previous_internal_heap_free",last_photo.previous_heap_free);
    const auto messages = buddy_messenger_snapshot(); auto *messenger = cJSON_AddObjectToObject(root, "messenger");
    cJSON_AddStringToObject(messenger,"say_transport","isolated_live_session");
    cJSON_AddBoolToObject(messenger,"isolated_read_active",buddy_ai_isolated_read());
    cJSON_AddBoolToObject(messenger, "available", messages.available); cJSON_AddBoolToObject(messenger, "selftest_pass", messages.selftest);
    cJSON_AddStringToObject(messenger, "phase", messages.phase); cJSON_AddNumberToObject(messenger, "accepted", messages.accepted);
    cJSON_AddNumberToObject(messenger, "completed", messages.completed); cJSON_AddNumberToObject(messenger, "failures", messages.failures);
    cJSON_AddNumberToObject(messenger, "phase_age_ms", messages.phase_age_ms);
    cJSON_AddNumberToObject(messenger, "failure_age_ms", messages.failure_age_ms);
    cJSON_AddStringToObject(messenger, "last_failure", messages.last_failure);
    cJSON_AddNumberToObject(messenger, "empty_boundaries", messages.empty_boundaries);
    const auto startup = buddy_ai_startup_snapshot(); auto *hello = cJSON_AddObjectToObject(root, "startup_greeting");
    cJSON_AddBoolToObject(hello, "selftest_pass", startup.selftest);
    cJSON_AddStringToObject(hello, "phase", startup.phase);
    cJSON_AddNumberToObject(hello, "requests", startup.requests);
    cJSON_AddNumberToObject(hello, "playbacks", startup.playbacks);
    cJSON_AddNumberToObject(hello, "frames", startup.frames);
    const auto opener = buddy_ai_idle_chat_snapshot(); auto *idle_chat = cJSON_AddObjectToObject(root, "idle_chat");
    cJSON_AddBoolToObject(idle_chat, "selftest_pass", opener.selftest);
    cJSON_AddNumberToObject(idle_chat, "after_ms", 120000);
    cJSON_AddNumberToObject(idle_chat, "expires_ms", 180000);
    cJSON_AddStringToObject(idle_chat, "phase", opener.phase);
    cJSON_AddNumberToObject(idle_chat, "idle_ms", opener.idle_ms);
    cJSON_AddBoolToObject(idle_chat, "due", opener.due); cJSON_AddBoolToObject(idle_chat, "used", opener.used);
    cJSON_AddNumberToObject(idle_chat, "interactions", opener.interactions);
    cJSON_AddStringToObject(idle_chat, "source", "observed_objects");
    cJSON_AddNumberToObject(idle_chat, "requests", opener.requests);
    cJSON_AddNumberToObject(idle_chat, "playbacks", opener.playbacks);
    cJSON_AddNumberToObject(idle_chat, "frames", opener.frames);
    cJSON_AddNumberToObject(idle_chat, "failures", opener.failures);
    cJSON_AddNumberToObject(idle_chat, "images", opener.images);
    cJSON_AddNumberToObject(idle_chat, "silent", opener.silent);
    const auto sweep = buddy_idle_scene_snapshot(); auto *idle_scan = cJSON_AddObjectToObject(idle_chat, "scan");
    cJSON_AddBoolToObject(idle_scan, "selftest_pass", sweep.selftest);
    cJSON_AddBoolToObject(idle_scan, "active", sweep.active);
    cJSON_AddStringToObject(idle_scan, "phase", sweep.phase);
    cJSON_AddNumberToObject(idle_scan, "scans", sweep.scans);
    cJSON_AddNumberToObject(idle_scan, "views", sweep.views);
    cJSON_AddNumberToObject(idle_scan, "panoramas", sweep.panoramas);
    cJSON_AddNumberToObject(idle_scan, "canceled", sweep.canceled);
    cJSON_AddNumberToObject(idle_scan, "failures", sweep.failures);
    const auto pickup = buddy_ai_pickup_reply_snapshot(); auto *carried = cJSON_AddObjectToObject(root, "pickup_reply");
    cJSON_AddBoolToObject(carried, "selftest_pass", pickup.selftest);
    cJSON_AddBoolToObject(carried, "pending", pickup.pending);
    cJSON_AddStringToObject(carried, "phase", pickup.phase);
    cJSON_AddNumberToObject(carried, "detected", pickup.detected);
    cJSON_AddNumberToObject(carried, "requests", pickup.requests);
    cJSON_AddNumberToObject(carried, "playbacks", pickup.playbacks);
    cJSON_AddNumberToObject(carried, "frames", pickup.frames);
    cJSON_AddNumberToObject(carried, "expired", pickup.expired);
    cJSON_AddNumberToObject(carried, "failures", pickup.failures);
    const auto ai = buddy_ai_snapshot(); auto *chat = cJSON_AddObjectToObject(root, "conversation");
    cJSON_AddBoolToObject(chat, "ready", ai.ready);
    cJSON_AddBoolToObject(chat, "guard_active", ai.conversation_guard);
    cJSON_AddBoolToObject(chat, "resume_available", ai.resume_available);
    cJSON_AddBoolToObject(chat, "selftest_pass", ai.conversation_selftest);
    cJSON_AddNumberToObject(chat, "quiet_ms", conversation_policy::autonomous_quiet_ms);
    cJSON_AddNumberToObject(chat, "sessions", ai.sessions);
    cJSON_AddNumberToObject(chat, "recoveries", ai.recoveries);
    cJSON_AddNumberToObject(chat, "last_input_age_ms", ai.last_input_age_ms);
    cJSON_AddNumberToObject(chat, "last_reply_age_ms", ai.last_reply_age_ms);
    cJSON_AddStringToObject(chat, "state", ai.state);
    cJSON_AddStringToObject(chat, "model", buddy_ai_model());
    cJSON_AddStringToObject(chat, "socket_stage", ai.socket_stage);
    cJSON_AddNumberToObject(chat, "socket_error", ai.socket_error);
    cJSON_AddNumberToObject(chat, "failures", ai.failures);
    cJSON_AddNumberToObject(chat, "retry_ms", ai.retry_ms);
    cJSON_AddNumberToObject(chat, "internal_free", ai.internal_free);
    cJSON_AddNumberToObject(chat, "internal_largest", ai.internal_largest);
    cJSON_AddNumberToObject(chat, "failure_free", ai.failure_free);
    cJSON_AddNumberToObject(chat, "failure_largest", ai.failure_largest);
    cJSON_AddNumberToObject(chat, "confirmed_inputs", ai.confirmed_inputs);
    cJSON_AddNumberToObject(chat, "ignored_vad_turns", ai.ignored_vad_turns);
    cJSON_AddBoolToObject(chat,"input_allowed",ai.input_allowed);
    cJSON_AddBoolToObject(chat,"output_pending",ai.output_pending);
    cJSON_AddBoolToObject(chat,"awaiting_tool_reply",ai.awaiting_tool_reply);
    cJSON_AddNumberToObject(chat,"microphone_frames_sent",ai.microphone_frames_sent);
    cJSON_AddNumberToObject(chat,"audio_stream_ends",ai.audio_stream_ends);
    cJSON_AddNumberToObject(chat,"blocking_tool_replies",ai.blocking_tool_replies);
    cJSON_AddNumberToObject(chat,"server_age_ms",ai.server_age_ms);
    cJSON_AddNumberToObject(chat,"reply_wait_ms",ai.reply_wait_ms);
    cJSON_AddStringToObject(chat,"last_recovery",ai.last_recovery);
    cJSON_AddNumberToObject(chat,"qualified_voice_turns",ai.qualified_voice_turns);
    cJSON_AddNumberToObject(chat,"empty_voice_boundaries",ai.empty_voice_boundaries);
    cJSON_AddNumberToObject(chat,"last_voice_turn_age_ms",ai.last_voice_turn_age_ms);
    cJSON_AddNumberToObject(chat,"last_audio_age_ms",ai.last_audio_age_ms);
    cJSON_AddNumberToObject(chat,"session_age_ms",ai.session_age_ms);
    cJSON_AddBoolToObject(chat,"resumed_session",ai.resumed_session);
    cJSON_AddBoolToObject(chat,"enabled",ai.enabled);
    cJSON_AddStringToObject(chat,"activity_handling","START_OF_ACTIVITY_INTERRUPTS");
    cJSON_AddNumberToObject(chat,"server_voice_starts",ai.server_voice_starts);
    cJSON_AddNumberToObject(chat,"server_voice_ends",ai.server_voice_ends);
    cJSON_AddNumberToObject(chat,"last_close_code",ai.last_close_code);
    cJSON_AddNumberToObject(chat,"last_http_status",ai.last_http_status);
    cJSON_AddStringToObject(chat,"last_close_reason",ai.last_close_reason);
    cJSON_AddNumberToObject(chat,"planned_renewals",ai.planned_renewals);
    cJSON_AddNumberToObject(chat,"voice_reply_timeouts",ai.voice_reply_timeouts);
    cJSON_AddNumberToObject(chat,"generation_timeouts",ai.generation_timeouts);
    cJSON_AddNumberToObject(chat,"websocket_closures",ai.websocket_closures);
    auto *recovery = cJSON_AddObjectToObject(chat,"recovery_detail");
    cJSON_AddNumberToObject(recovery,"session_age_ms",ai.recovery_session_age_ms);
    cJSON_AddNumberToObject(recovery,"server_age_ms",ai.recovery_server_age_ms);
    cJSON_AddNumberToObject(recovery,"reply_wait_ms",ai.recovery_reply_wait_ms);
    cJSON_AddBoolToObject(recovery,"was_resumed",ai.recovery_was_resumed);
    cJSON_AddBoolToObject(recovery,"cloud_heard_speech",ai.recovery_cloud_heard);
    auto *usage = cJSON_AddObjectToObject(chat,"last_turn_usage");
    cJSON_AddNumberToObject(usage,"prompt_tokens",ai.usage_prompt_tokens);
    cJSON_AddNumberToObject(usage,"response_tokens",ai.usage_response_tokens);
    cJSON_AddNumberToObject(usage,"thought_tokens",ai.usage_thought_tokens);
    cJSON_AddNumberToObject(chat,"empty_transcribed_turns",ai.empty_transcribed_turns);
    cJSON_AddNumberToObject(chat,"server_interruptions",ai.server_interruptions);
    cJSON_AddNumberToObject(chat,"interruptions_waiting_reply",ai.interruptions_waiting_reply);
    cJSON_AddNumberToObject(chat,"silent_keepalives",ai.silent_keepalives);
    cJSON_AddStringToObject(chat,"input_mode","completed_user_audio");
    cJSON_AddNumberToObject(chat,"completed_audio_inputs",ai.completed_audio_inputs);
    cJSON_AddNumberToObject(chat,"ignored_audio_inputs",ai.ignored_audio_inputs);
    cJSON_AddNumberToObject(chat,"oversized_audio_inputs",ai.oversized_audio_inputs);
    cJSON_AddNumberToObject(chat,"filtered_notices",ai.filtered_notices);
    cJSON_AddNumberToObject(chat,"expression_continuations",ai.expression_continuations);
    cJSON_AddNumberToObject(chat,"empty_clip_releases",ai.empty_clip_releases);
    cJSON_AddNumberToObject(chat,"topic_updates",ai.topic_updates);
    cJSON_AddNumberToObject(chat,"topic_restores",ai.topic_restores);
    cJSON_AddBoolToObject(chat,"topic_available",ai.topic_count>0);
    cJSON_AddNumberToObject(chat,"topic_count",ai.topic_count);
    auto *tx = cJSON_AddObjectToObject(chat,"transport");
    int rssi = 0;
    if (esp_wifi_sta_get_rssi(&rssi) == ESP_OK) cJSON_AddNumberToObject(tx,"rssi_dbm",rssi);
    cJSON_AddNumberToObject(tx,"wifi_drops",ai.wifi_drops);
    cJSON_AddNumberToObject(tx,"tx_failures",ai.tx_failures);
    cJSON_AddNumberToObject(tx,"setup_failures",ai.setup_failures);
    cJSON_AddNumberToObject(tx,"voice_failures",ai.voice_tx_failures);
    cJSON_AddNumberToObject(tx,"unfinished_retries",ai.unfinished_retries);
    cJSON_AddNumberToObject(tx,"unfinished_sent",ai.unfinished_sent);
    cJSON_AddNumberToObject(tx,"voice_ms",ai.last_voice_tx_ms);
    cJSON_AddNumberToObject(tx,"setup_ms",ai.last_setup_tx_ms);
    cJSON_AddStringToObject(tx,"last_error",ai.last_tx_error);
    cJSON_AddNumberToObject(tx,"failed_after_bytes",ai.last_tx_offset);
    cJSON_AddNumberToObject(tx,"socket_errno",ai.last_transport_errno);
    cJSON_AddNumberToObject(tx,"tls_error",ai.last_tls_error);
    cJSON_AddStringToObject(chat,"input_pause_reason",!ai.ready ? "connection"
        : ai.reply_wait_ms>0 ? "awaiting_recognized_reply"
        : ai.output_pending ? "model_output_or_tool"
        : !ai.input_allowed ? "local_activity" : "none");
    const auto mic = microphone_snapshot(); auto *microphone = cJSON_AddObjectToObject(root,"microphone");
    cJSON_AddBoolToObject(microphone,"ready",mic.ready);
    cJSON_AddBoolToObject(microphone,"active",mic.active);
    cJSON_AddNumberToObject(microphone,"rms",mic.rms);
    cJSON_AddNumberToObject(microphone,"gate_rms",mic.gate_rms);
    cJSON_AddNumberToObject(microphone,"onsets",mic.onsets);
    cJSON_AddNumberToObject(microphone,"qualified_turns",mic.qualified_turns);
    cJSON_AddNumberToObject(microphone,"rejected_noise",mic.rejected_noise);
    cJSON_AddNumberToObject(microphone,"rejected_motor",mic.rejected_motor);
    cJSON_AddNumberToObject(microphone,"last_clear_blocks",mic.last_clear_blocks);
    cJSON_AddNumberToObject(microphone,"last_voiced_blocks",mic.last_voiced_blocks);
    cJSON_AddNumberToObject(microphone,"read_errors",mic.read_errors);
    cJSON_AddNumberToObject(microphone,"sample_age_ms",mic.sample_age_ms);
    cJSON_AddNumberToObject(chat, "context_trigger_tokens", conversation_policy::context_trigger_tokens);
    cJSON_AddNumberToObject(chat, "context_target_tokens", conversation_policy::context_target_tokens);
    if (running && esp_partition_get_sha256(running, digest) == ESP_OK) {
        hex(digest, sizeof(digest), digest_hex); cJSON_AddStringToObject(root, "image_sha256", digest_hex);
    }
    return json(request, root);
}
esp_err_t challenge(httpd_req_t *request)
{
    if (!lan_request(request)) return deny(request, HTTPD_403_FORBIDDEN, "Local station network only.");
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (!paired) { xSemaphoreGive(mutex); return deny(request, HTTPD_403_FORBIDDEN, "Pair once over USB."); }
    uint8_t random[32]; esp_fill_random(random, sizeof(random)); hex(random, sizeof(random), nonce); nonce_at = now_ms();
    auto *root = cJSON_CreateObject(); cJSON_AddStringToObject(root, "device_id", device_id);
    cJSON_AddStringToObject(root, "nonce", nonce); cJSON_AddNumberToObject(root, "expires_seconds", 60);
    xSemaphoreGive(mutex); return json(request, root);
}
bool authenticate(httpd_req_t *request, uint8_t body_digest[32])
{
    char supplied_nonce[65]{}, supplied_digest[65]{}, supplied_auth[65]{};
    uint8_t auth[32]{}, key[32]{};
    if (httpd_req_get_hdr_value_len(request, "Origin")) return false;
    if (httpd_req_get_hdr_value_str(request, "X-Jamiryo-Nonce", supplied_nonce, sizeof(supplied_nonce)) != ESP_OK
        || httpd_req_get_hdr_value_str(request, "X-Jamiryo-SHA256", supplied_digest, sizeof(supplied_digest)) != ESP_OK
        || httpd_req_get_hdr_value_str(request, "X-Jamiryo-Auth", supplied_auth, sizeof(supplied_auth)) != ESP_OK
        || !unhex(supplied_digest, body_digest) || !unhex(supplied_auth, auth)) return false;
    xSemaphoreTake(mutex, portMAX_DELAY);
    const bool valid = paired && nonce[0] && !std::strcmp(supplied_nonce, nonce)
        && now_ms() >= nonce_at && now_ms() - nonce_at <= 60000;
    if (valid) std::memcpy(key, pairing_key, sizeof(key));
    xSemaphoreGive(mutex);
    if (!valid) return false;
    char wire[256]; const int length = std::snprintf(wire, sizeof(wire), "jamiryo-ota-v1\n%s\n%s\n%s", device_id, supplied_nonce, supplied_digest);
    psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attrs, PSA_KEY_TYPE_HMAC); psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attrs, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    psa_key_id_t id{}; uint8_t expected[32]{}; size_t count = 0;
    bool ok = psa_import_key(&attrs, key, sizeof(key), &id) == PSA_SUCCESS;
    if (ok) ok = psa_mac_compute(id, PSA_ALG_HMAC(PSA_ALG_SHA_256), reinterpret_cast<const uint8_t *>(wire), length, expected, sizeof(expected), &count) == PSA_SUCCESS && count == 32;
    if (id) psa_destroy_key(id);
    std::memset(key, 0, sizeof(key));
    unsigned difference = 0; for (unsigned i = 0; i < 32; ++i) difference |= expected[i] ^ auth[i];
    if (!ok || difference) return false;
    xSemaphoreTake(mutex, portMAX_DELAY);
    ok = nonce[0] && !std::strcmp(nonce, supplied_nonce); if (ok) nonce[0] = 0;
    xSemaphoreGive(mutex); return ok;
}
esp_err_t upload(httpd_req_t *request)
{
    uint8_t expected[32];
    if (!lan_request(request) || !authenticate(request, expected)) return deny(request, HTTPD_403_FORBIDDEN, "Invalid update authentication.");
    return buddy_ota_upload(request, expected);
}
void discovery_task(void *)
{
    for (;;) {
        if (!connected.load()) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
        const int socket = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in address{}; address.sin_family = AF_INET; address.sin_port = htons(discovery_port); address.sin_addr.s_addr = INADDR_ANY;
        timeval timeout{1,0};
        if (socket < 0 || bind(socket, reinterpret_cast<sockaddr *>(&address), sizeof(address))) {
            if (socket >= 0) close(socket);
            vTaskDelay(pdMS_TO_TICKS(3000)); continue;
        }
        setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        for (;;) {
            char buffer[64]; sockaddr_in peer{}; socklen_t size = sizeof(peer);
            const int count = recvfrom(socket, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr *>(&peer), &size);
            if (count < 0) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
            esp_netif_ip_info_t info{};
            if (count != sizeof(probe)-1 || std::memcmp(buffer, probe, count) || !station(info) || !local_peer(peer.sin_addr.s_addr, info)) continue;
            auto *root = identity(); char *wire = cJSON_PrintUnformatted(root); cJSON_Delete(root);
            if (wire) { sendto(socket, wire, std::strlen(wire), 0, reinterpret_cast<sockaddr *>(&peer), size); cJSON_free(wire); }
        }
    }
}
} // namespace

bool buddy_remote_start()
{
    mutex = xSemaphoreCreateMutex(); if (!mutex || psa_crypto_init() != PSA_SUCCESS) return false;
    uint8_t mac[6]; if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) return false;
    std::snprintf(device_id, sizeof(device_id), "jamiryo-%02x%02x%02x%02x%02x%02x", mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    nvs_handle_t handle;
    if (nvs_open("buddy_update", NVS_READONLY, &handle) == ESP_OK) {
        size_t size = sizeof(pairing_key); paired = nvs_get_blob(handle, "key", pairing_key, &size) == ESP_OK && size == sizeof(pairing_key);
        nvs_close(handle);
    }
    return xTaskCreate(discovery_task, "buddy_discover", 3072, nullptr, 1, nullptr) == pdPASS;
}
void buddy_remote_tick(bool wifi_connected)
{
    connected.store(wifi_connected);
    if (!mutex || server || !wifi_connected || now_ms() < 20000 || now_ms() < retry_at) return;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = http_port; config.ctrl_port = 32320; config.stack_size = 10240;
    config.task_priority = 2; config.max_uri_handlers = 3; config.max_open_sockets = 2;
    config.lru_purge_enable = true; config.recv_wait_timeout = 10;
    if (httpd_start(&server, &config) != ESP_OK) { server = nullptr; retry_at = now_ms() + 10000; return; }
    for (const auto &route : {httpd_uri_t{.uri="/status",.method=HTTP_GET,.handler=status,.user_ctx=nullptr},
                            httpd_uri_t{.uri="/challenge",.method=HTTP_GET,.handler=challenge,.user_ctx=nullptr},
                            httpd_uri_t{.uri="/update",.method=HTTP_POST,.handler=upload,.user_ctx=nullptr}}) {
        if (httpd_register_uri_handler(server, &route) != ESP_OK) { httpd_stop(server); server = nullptr; retry_at = now_ms()+10000; return; }
    }
    ESP_LOGI(tag, "REMOTE_OTA: READY port=%u discovery=%u (key withheld)", http_port, discovery_port);
}
bool buddy_remote_command(const char *line)
{
    if (!mutex) return false;
    if (!std::strcmp(line, "ota-info")) {
        auto *root = identity(); esp_netif_ip_info_t info{}; char host[16]{};
        if (station(info)) std::snprintf(host, sizeof(host), IPSTR, IP2STR(&info.ip));
        cJSON_AddStringToObject(root, "host", host); char *wire = cJSON_PrintUnformatted(root); cJSON_Delete(root);
        ESP_LOGI(tag, "REMOTE_OTA_INFO: %s", wire ? wire : "{}"); cJSON_free(wire); return true;
    }
    if (std::strncmp(line, "ota-pair ", 9)) return false;
    uint8_t key[32]{}; bool ok = unhex(line + 9, key) && !buddy_ota_busy();
    nvs_handle_t handle;
    if (ok) {
        ok = nvs_open("buddy_update", NVS_READWRITE, &handle) == ESP_OK;
        if (ok) { ok = nvs_set_blob(handle, "key", key, sizeof(key)) == ESP_OK && nvs_commit(handle) == ESP_OK; nvs_close(handle); }
    }
    if (ok) { xSemaphoreTake(mutex, portMAX_DELAY); std::memcpy(pairing_key,key,sizeof(key)); paired=true; nonce[0]=0; xSemaphoreGive(mutex); }
    std::memset(key,0,sizeof(key)); ESP_LOGI(tag,"REMOTE_OTA_PAIR: %s (key withheld)",ok ? "SAVED" : "REJECTED"); return true;
}
