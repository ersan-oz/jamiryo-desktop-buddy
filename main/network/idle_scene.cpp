#include "idle_scene.h"
#include "behavior/idle_scene_plan.h"
#include "servo/head_servo.h"
#include "servo/object_view.h"
#include "sensors/faces.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <atomic>
#include <cstring>

namespace {
IdleScenePlan plan;
unsigned serial = 0, token = 0;
bool reverse = false;
BuddyVisionFrame panorama;
std::atomic<bool> active{false};
std::atomic<const char *> phase{"idle"};
std::atomic<unsigned> scans{0}, views{0}, panoramas{0}, canceled{0}, failures{0};
int64_t now_ms() { return esp_timer_get_time()/1000; }
void release(BuddyVisionFrame &frame) {
    if (frame.jpeg) { std::memset(frame.jpeg,0,frame.bytes); heap_caps_free(frame.jpeg); }
    frame = {};
}
void reset(const char *reason) {
    buddy_camera_search_cancel(token); buddy_head_object_cancel(token);
    token = 0; release(panorama); plan.cancel(); active.store(false); phase.store(reason);
}
void fail(const char *reason) { failures.fetch_add(1); reset(reason); }
}
bool buddy_idle_scene_start(unsigned generation)
{
    if (active.load() || !buddy_camera_observing() || buddy_faces_exclusive_capture()) return false;
    // Explicit find_object tokens occupy the lower 31 bits.
    token = 0x80000000u | (++serial & 0x7fffffffu);
    reverse = buddy_head_follow_settings().reverse;
    if (!buddy_head_object_begin(token,false)
        || !buddy_head_object_move(token,object_view::target(1,500,reverse))) {
        fail("servo_unavailable"); return false;
    }
    plan.start(now_ms(),generation); scans.fetch_add(1); active.store(true); phase.store("moving"); return true;
}
void buddy_idle_scene_cancel()
{
    if (active.load()) { canceled.fetch_add(1); reset("canceled"); }
}
bool buddy_idle_scene_active() { return active.load(); }
bool buddy_idle_scene_motor_noise() { return active.load() && buddy_head_motion_recent(); }
void buddy_idle_scene_tick(unsigned generation, bool allowed)
{
    if (!active.load()) return;
    const int64_t now = now_ms();
    if (!allowed || !plan.current(now,generation) || !buddy_camera_observing()
        || buddy_faces_exclusive_capture() || !buddy_head_object_current(token)) {
        buddy_idle_scene_cancel(); return;
    }
    if (plan.stage()==IdleScenePlan::Stage::Moving && buddy_head_object_settled(token)) {
        if (!buddy_camera_search_request(token,plan.view())) { fail("capture_unavailable"); return; }
        plan.settled(); phase.store("capturing");
    }
    BuddySearchCapture capture;
    while (buddy_camera_search_result_for(token,capture)) {
        if (capture.search_id==token && plan.stage()==IdleScenePlan::Stage::Capture && capture.view==plan.view()) {
            const bool complete = capture.view==3;
            const bool ok = capture.ok && (!complete || (capture.frame.jpeg && capture.frame.bytes>=4));
            if (!plan.captured(capture.view,ok)) { release(capture.frame); fail("capture_failed"); return; }
            views.fetch_add(1);
            if (complete) {
                panorama = capture.frame; capture.frame = {}; panoramas.fetch_add(1);
                buddy_camera_search_cancel(token);
                if (!buddy_head_object_move(token,1500)) { fail("servo_override"); return; }
                phase.store("returning");
            } else {
                if (!buddy_head_object_move(token,object_view::target(plan.view(),500,reverse))) {
                    release(capture.frame); fail("servo_override"); return;
                }
                phase.store("moving");
            }
        }
        release(capture.frame);
    }
    if (plan.stage()==IdleScenePlan::Stage::Returning && buddy_head_object_settled(token)) {
        plan.settled(); phase.store("ready");
    }
    if (plan.stage()==IdleScenePlan::Stage::Ready && panorama.jpeg && now_ms()-panorama.captured_ms>=IdleScenePlan::fresh_ms)
        fail("stale_image");
}
bool buddy_idle_scene_take(BuddyVisionFrame &frame, unsigned generation, bool quiet)
{
    if (!active.load() || !buddy_camera_observing()
        || !plan.deliver(now_ms(),generation,panorama.captured_ms,panorama.jpeg && panorama.bytes>=4,quiet)) return false;
    frame = panorama; panorama = {};
    reset("delivered"); return true;
}
BuddyIdleSceneSnapshot buddy_idle_scene_snapshot()
{
    return {idle_scene_plan_self_test(),active.load(),phase.load(),scans.load(),views.load(),panoramas.load(),canceled.load(),failures.load()};
}
