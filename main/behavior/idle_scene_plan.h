#pragma once
#include <cstdint>

// One cooperative three-view sweep, then center and wait for a quiet moment.
// The interaction generation invalidates all evidence when the user returns.
class IdleScenePlan {
public:
    enum class Stage { Idle, Moving, Capture, Returning, Ready, Failed };
    static constexpr int64_t timeout_ms = 18000, fresh_ms = 8000;
    constexpr bool start(int64_t now, unsigned generation) {
        if (active()) return false;
        stage_ = Stage::Moving; view_ = 1; generation_ = generation; deadline_ = now+timeout_ms; return true;
    }
    constexpr bool active() const { return stage_ >= Stage::Moving && stage_ <= Stage::Ready; }
    constexpr Stage stage() const { return stage_; }
    constexpr unsigned view() const { return view_; }
    constexpr bool current(int64_t now, unsigned generation) const {
        return active() && generation == generation_ && now >= deadline_-timeout_ms && now < deadline_;
    }
    constexpr bool settled() {
        if (stage_ == Stage::Moving) stage_ = Stage::Capture;
        else if (stage_ == Stage::Returning) stage_ = Stage::Ready;
        else return false;
        return true;
    }
    constexpr bool captured(unsigned view, bool ok) {
        if (stage_ != Stage::Capture || view != view_) return false;
        if (!ok) { stage_ = Stage::Failed; return false; }
        if (view_ < 3) { ++view_; stage_ = Stage::Moving; }
        else stage_ = Stage::Returning;
        return true;
    }
    constexpr bool deliver(int64_t now, unsigned generation, int64_t captured, bool has_image, bool quiet) {
        if (!current(now,generation) || stage_ != Stage::Ready || !has_image || captured <= 0
            || now < captured || now-captured >= fresh_ms || !quiet) return false;
        stage_ = Stage::Idle; return true;
    }
    constexpr void cancel() { stage_ = Stage::Idle; }
private:
    Stage stage_ = Stage::Idle;
    unsigned view_ = 0, generation_ = 0;
    int64_t deadline_ = 0;
};
constexpr bool idle_scene_plan_self_test()
{
    IdleScenePlan p;
    if (!p.start(1000,7) || p.start(1100,7) || p.deliver(1100,7,1000,true,true)
        || p.current(1100,8) || p.current(999,7) || p.current(19000,7)
        || p.captured(1,true)) return false;
    for (unsigned view=1;view<=3;++view) {
        if (p.view()!=view || !p.settled() || p.captured(view+1,true) || !p.captured(view,true)) return false;
    }
    if (p.stage()!=IdleScenePlan::Stage::Returning || p.deliver(5000,7,4000,true,true)
        || !p.settled() || p.deliver(5000,8,4000,true,true) || p.deliver(5000,7,4000,false,true)
        || p.deliver(5000,7,4000,true,false) || p.deliver(12000,7,4000,true,true)
        || p.deliver(5000,7,6000,true,true) || !p.deliver(5000,7,4000,true,true)
        || p.deliver(5001,7,4000,true,true) || p.active()) return false;
    if (!p.start(20000,9) || !p.settled() || p.captured(1,false) || p.active()) return false;
    p.cancel(); return !p.active();
}
static_assert(idle_scene_plan_self_test(), "Idle scene chat needs settled fresh views, quiet, current interaction and one delivery");
