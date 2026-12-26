#pragma once
#include <cstddef>
#include "cJSON.h"
#include "memory/user_memory.h"

bool buddy_home_start(BuddyMemoryReply reply, const char *legacy_key);
void buddy_home_apply_configuration(char *ssid, size_t ssid_capacity, char *password, size_t password_capacity,
                                    char *key, size_t key_capacity);
struct BuddyHomeSnapshot { bool storage_ready, selftest, gemini_configured; unsigned schema, profiles, worker_stack_min_bytes; };
BuddyHomeSnapshot buddy_home_snapshot();
bool buddy_home_has_memory_profile();
// A speaker is set by the authenticated local classifier, never by the LLM.
unsigned buddy_voice_identify(const unsigned char *pcm, size_t bytes, bool &sample);
unsigned buddy_voice_scope();
bool buddy_voice_and_face();
bool buddy_voice_enrolling();
bool buddy_home_memory_call(const char *action, const char *key, const char *value,
                            bool explicit_request, unsigned offset, cJSON *result, unsigned speaker);
void buddy_home_memory_status(cJSON *target);
struct BuddyHomePhotoSnapshot {
    bool active, previous_panic;
    const char *phase, *previous_phase;
    unsigned attempts, completed, failed, stack_min, previous_stack_min, previous_heap_free;
};
BuddyHomePhotoSnapshot buddy_home_photo_snapshot();
void buddy_home_add_tools(cJSON *declarations);
bool buddy_home_is_tool(const char *name);
bool buddy_home_queue_tool(const char *name, const char *id, const cJSON *args);
void buddy_home_cancel_session();
bool buddy_home_command(const char *line);
void buddy_home_status();
void buddy_home_setup_tick(bool wifi_connected);
