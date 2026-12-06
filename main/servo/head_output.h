#pragma once
#include "head_motion.h"

// Condition the pulse actually sent to MCPWM, across *all* trajectory owners.
// Retargeting/freeze in the planner must not reset the motor's output velocity.
// This tracks commanded pulses only; the MG90S supplies no shaft feedback.
class HeadOutput {
public:
    static constexpr double max_speed = 0.36;       // microseconds / millisecond
    static constexpr double max_acceleration = 0.0012; // microseconds / ms^2
    constexpr int pulse() const { return static_cast<int>(position_ + 0.5); }
    constexpr double velocity() const { return velocity_; }
    constexpr bool moving() const { return moving_; }
    constexpr void reset(int pulse, int64_t now)
    {
        position_ = std::clamp(pulse, HeadMotion::minimum_us, HeadMotion::maximum_us);
        velocity_ = 0; last_ = now; moving_ = false;
    }
    constexpr int stopping_pulse() const
    {
        const double speed = velocity_ < 0 ? -velocity_ : velocity_;
        return std::clamp(static_cast<int>(position_ + velocity_ * speed / (2 * max_acceleration) + 0.5),
            HeadMotion::minimum_us, HeadMotion::maximum_us);
    }
    constexpr int update(int desired, int64_t now)
    {
        desired = std::clamp(desired, HeadMotion::minimum_us, HeadMotion::maximum_us);
        // A camera/network scheduling gap must not become one large pulse jump.
        // Duplicate/catch-up task iterations cannot advance the motor either.
        const double dt = std::clamp<int64_t>(now - last_, 0, 20);
        if (now > last_) last_ = now;
        const double error = desired - position_;
        const double wanted = std::clamp(error * 0.005, -max_speed, max_speed);
        const double next = std::clamp(wanted, velocity_ - max_acceleration * dt,
            velocity_ + max_acceleration * dt);
        position_ = std::clamp(position_ + (velocity_ + next) * dt * 0.5,
            double(HeadMotion::minimum_us), double(HeadMotion::maximum_us));
        velocity_ = next;
        // Quantize only after deceleration, never by snapping a moving ramp.
        const double remaining = desired - position_;
        if (remaining > -0.4 && remaining < 0.4 && velocity_ > -0.002 && velocity_ < 0.002) {
            position_ = desired; velocity_ = 0;
        }
        moving_ = position_ != desired || velocity_ != 0;
        return pulse();
    }
private:
    double position_ = HeadMotion::center_us, velocity_ = 0;
    int64_t last_ = 0;
    bool moving_ = false;
};

constexpr double head_abs(double value) { return value < 0 ? -value : value; }
constexpr bool head_output_self_test()
{
    // Abrupt targets, reversals, both end stops and an interrupted trajectory.
    HeadOutput output;
    output.reset(1500, 0);
    int previous = output.pulse();
    double speed = 0;
    for (int now = 20; now <= 12000; now += 20) {
        const int target = now < 600 ? 1750 : now < 1200 ? 1250
            : now < 1800 ? 1700 : now < 2400 ? 1400 : now < 6000 ? 1750 : 1250;
        const int pulse = output.update(target, now);
        if (pulse < 1250 || pulse > 1750 || head_abs(pulse - previous) > 8
            || head_abs(output.velocity()) > HeadOutput::max_speed + 0.000001
            || head_abs(output.velocity() - speed) > 0.024001) return false;
        // A reversal while moving right must brake before moving left.
        if (now == 600 && output.velocity() <= 0) return false;
        if (now == 5980 && (pulse != 1750 || output.moving())) return false;
        previous = pulse; speed = output.velocity();
    }
    if (output.pulse() != 1250 || output.moving()) return false;
    output.reset(1500, 0);
    output.update(1750, 20);
    previous = output.pulse(); speed = output.velocity();
    output.update(1750, 1000); // scheduler stall, not 980ms of catch-up motion
    if (head_abs(output.pulse() - previous) > 8 || head_abs(output.velocity() - speed) > 0.024001) return false;
    previous = output.pulse(); speed = output.velocity();
    output.update(1250, 1000);
    if (output.pulse() != previous || output.velocity() != speed) return false;
    // Repeated pause requests brake the current command, rather than jumping
    // to a planner position that may be ahead of the real PWM output.
    for (int now = 1020; now <= 1500; now += 20) output.update(1750, now);
    previous = output.pulse(); speed = output.velocity();
    for (int now = 1520; now <= 3000; now += 20) {
        output.update(output.stopping_pulse(), now);
        if (head_abs(output.pulse() - previous) > 8
            || head_abs(output.velocity()) > std::max(head_abs(speed), 0.0025) + 0.000001) return false;
        previous = output.pulse(); speed = output.velocity();
    }
    if (output.moving()) return false;
    // Priority stops/off retain the last written pulse with no output jump.
    output.reset(output.pulse(), 3020);
    return !output.moving() && output.velocity() == 0;
}
static_assert(head_output_self_test(), "Actual servo pulses must brake through reversals, limit slew and survive task gaps");
