#pragma once
#include "sensors/camera.h"

// Network-task-only control; the microphone stays available during the sweep.
bool buddy_idle_scene_start(unsigned generation);
void buddy_idle_scene_tick(unsigned generation, bool allowed);
void buddy_idle_scene_cancel();
bool buddy_idle_scene_active();
bool buddy_idle_scene_motor_noise();
bool buddy_idle_scene_take(BuddyVisionFrame &frame, unsigned generation, bool quiet);
struct BuddyIdleSceneSnapshot {
    bool selftest, active;
    const char *phase;
    unsigned scans, views, panoramas, canceled, failures;
};
BuddyIdleSceneSnapshot buddy_idle_scene_snapshot();
