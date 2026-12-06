#pragma once
#include "head_output.h"
#include "head_actions.h"

constexpr bool head_output_owners_self_test()
{
    // Sweep owners must wait for conditioned PWM, including after a pause.
    HeadMotion head; HeadOutput output; HeadRoutine routine;
    head.command(HeadMode::Routine, 0); routine.begin(0, true);
    int previous = output.pulse(); bool left = false, right = false;
    for (int now = 0; now <= 26000; now += 20) {
        const auto phase = routine.phase();
        const bool settled = !head.moving() && !output.moving();
        const bool quiet = now < 11300 || now >= 11800;
        const auto plan = routine.update(now, quiet, settled);
        if (routine.phase() != phase && phase != RoutinePhase::Waiting && !settled) return false;
        if (plan.move) head.move_to(plan.target, now, plan.duration_ms);
        if (!quiet) head.hold_at(output.stopping_pulse());
        const int desired = head.update(now);
        if (!routine.output()) output.reset(previous, now);
        const int pulse = routine.output() ? output.update(desired, now) : output.pulse();
        if (head_abs(pulse - previous) > 8) return false;
        left |= pulse == HeadMotion::minimum_us;
        right |= pulse == HeadMotion::maximum_us;
        previous = pulse;
    }
    if (!left || !right || routine.phase() != RoutinePhase::Hold
        || output.pulse() != HeadMotion::center_us || output.moving()) return false;
    for (bool reverse : {false, true}) {
        HeadScan scan; scan.begin(0, reverse);
        head.command(HeadMode::Scan, 0); output.reset(1500, 0);
        unsigned moves = 0; int target = 1500;
        for (int now = 0; now <= 16000; now += 20) {
            const bool settled = !head.moving() && !output.moving();
            const auto plan = scan.update(now, true, settled);
            if (plan.move) {
                if (moves && (!settled || output.pulse() != target)) return false;
                ++moves; target = plan.target;
                head.move_to(target, now, plan.duration_ms);
            }
            previous = output.pulse();
            const int pulse = output.update(head.update(now), now);
            if (head_abs(pulse - previous) > 8 || pulse < 1250 || pulse > 1750) return false;
            if (!scan.active() && (output.moving() || pulse != 1500)) return false;
        }
        if (moves != 4 || scan.active()) return false;
    }
    return true;
}
static_assert(head_output_owners_self_test(), "Sweep owners must finish conditioned pulses before switching legs or reporting capture-ready");
