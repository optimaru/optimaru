#ifndef PJS_MOVE_CUSTOM_SERIAL_SCHEDULE_MOVE_HPP
#define PJS_MOVE_CUSTOM_SERIAL_SCHEDULE_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "pjs/model/domain.hpp"
#include "pjs/move/custom/serial_schedule.hpp"

namespace pjs {

// Changes the order of the schedule and places every allocation again in that order, each as early
// as its predecessors and the renewable resources allow (the serial schedule generation scheme).
//
// The built-in moves change one delay or mode. A delay counts from the end of the predecessors, so
// one change shifts every successor, and once every allocation starts as early as it can almost no
// single change helps. The order of the start dates can still be improved. One change of it per
// move:
//   - one allocation moves next to another, or the two trade places: mostly
//     a few places apart (kReach), now and then anywhere (kFarOdds);
//   - a few neighbours trade places at random (kShuffleOdds);
//   - a group moves by some days: an allocation with everything before it, or
//     after it, in the precedence graph, or a whole project (kGroupOdds, kMaxShift);
//   - one allocation, half the time two of a project, switches its execution mode;
//   - none: the order of the schedule pushed to the right (kJustifyOdds,
//     justifyRight), a forward-backward pass.
// A schedule within capacity, placed again in its own order, never ends later, so the acceptance
// judges the change of order alone. A rebuilt schedule exceeds a renewable capacity only where a
// delay hits the end of the delay range.
//
// Projects that end after their critical path go first, and half the moves pick their allocation
// there: the project delay is scored above the makespan.
//
// Pinned allocations keep their value and take their resources whatever is left. Non-renewable
// resources depend on the modes only and are left to the score. Does nothing while an allocation is
// unassigned (inside a ruin).
//
// Cost per move: a few passes over the allocations, then one assignment per changed value.
// Solver::Config::custom_move_probability limits how often it is drawn.
class SerialScheduleMove final : public optimaru::MoveOperator<ProjectJobSchedule> {
public:
    static constexpr const char* kSetting = "serial_schedule";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "change the order of the schedule (the place of one allocation or a group, "
            "or an execution mode) and place every allocation again in that order, as "
            "early as its predecessors and the renewable resources allow. Without it "
            "the search changes one delay or mode at a time and stalls early.";

    // How far apart in the order the two allocations mostly are.
    static constexpr int kReach = 8;
    // One move in this many changes nothing but the order: that of justifyRight.
    static constexpr int kJustifyOdds = 8;
    // Of the changes of order, one in this many moves a group, by up to this many days; of the
    // rest, one in this many shuffles a few neighbours; of what is left, one in this many reaches
    // anywhere.
    static constexpr int kGroupOdds = 4;
    static constexpr int kMaxShift = 64;
    static constexpr int kShuffleOdds = 6;
    static constexpr int kFarOdds = 6;
    // Draws to find a second allocation of the project with several modes, or one of a late
    // project.
    static constexpr int kSecondModeTries = 16;
    static constexpr int kLateTries = 8;
    // What the allocations of a late project are ahead by in the order: more than twice any start
    // date.
    static constexpr std::int64_t kUrgent = std::int64_t{1} << 40;

    const char* name() const override { return "serialSchedule"; }

    bool apply(optimaru::OperatorContext<ProjectJobSchedule>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        ProjectJobSchedule& schedule = ctx.editor.solution();
        const int count = schedule.allocationCount();
        if (count == 0) return false;
        using Traits = optimaru::SolutionTraits<ProjectJobSchedule>;

        // The working schedule: values, dates and the order of its starts.
        value_.resize(count);
        start_.resize(count);
        end_.resize(count);
        movable_.clear();
        for (int a : schedule.topologicalOrder) {
            const Allocation& allocation = schedule.allocations[a];
            if (allocation.modeDelay < 0) return false;  // inside a ruin
            int done = 0;
            for (int p : allocation.predecessorAllocations) done = std::max(done, end_[p]);
            value_[a] = allocation.modeDelay;
            start_[a] = done + schedule.delayOfValue(allocation.modeDelay);
            end_[a] = start_[a] + schedule.executionModeOf(a, allocation.modeDelay).duration;
            if (!Traits::is_pinned(schedule, a)) movable_.push_back(a);
        }
        if (movable_.size() < 2) return false;
        // Rebuilt on every move: the operator may be applied to another schedule of the same size.
        position_.resize(count);
        for (int i = 0; i < count; ++i) position_[schedule.topologicalOrder[i]] = i;
        key_.resize(count);
        for (int a = 0; a < count; ++a) key_[a] = 2 * static_cast<std::int64_t>(start_[a]);
        bool anyLate = false;
        if (schedule.projects.size() > 1) {
            lateProject_.assign(schedule.projects.size(), 0);
            for (int a = 0; a < count; ++a) {
                if (schedule.jobTypeOf(a) != JobType::SINK) continue;
                if (end_[a] > schedule.projectCriticalPathEndDateOf(a)) {
                    lateProject_[schedule.jobs[schedule.allocations[a].job].project] = 1;
                    anyLate = true;
                }
            }
            for (int a = 0; a < count; ++a) {
                if (lateProject_[schedule.jobs[schedule.allocations[a].job].project])
                    key_[a] -= kUrgent;
            }
        }
        // Ties go by the topological position: a predecessor of duration 0 stays ahead of its
        // successor.
        std::sort(movable_.begin(), movable_.end(), [this](int a, int b) {
            return key_[a] != key_[b] ? key_[a] < key_[b] : position_[a] < position_[b];
        });

        // Half the moves are about a late project when there is one.
        const int size = static_cast<int>(movable_.size());
        int at = static_cast<int>(rng() % static_cast<std::uint64_t>(size));
        if (anyLate && (rng() & 1u) != 0) {
            for (int attempt = 0; attempt < kLateTries; ++attempt) {
                if (lateProject_[schedule.jobs[schedule.allocations[movable_[at]].job].project])
                    break;
                at = static_cast<int>(rng() % static_cast<std::uint64_t>(size));
            }
        }
        const int moved = movable_[at];
        const int modeCount = schedule.executionModeCountOf(moved);
        if (rng() % kJustifyOdds == 0) {
            justifyRight(schedule, value_, start_, end_, position_, key_, decoder_);
        } else if (modeCount > 1 && rng() % 3 == 0) {
            switchMode(schedule, moved, rng);
            // Half the time a second allocation of the project switches too: at the capacity of a
            // non-renewable resource one mode can take more only when another gives some back.
            if ((rng() & 1u) != 0) {
                const int project = schedule.jobs[schedule.allocations[moved].job].project;
                for (int attempt = 0; attempt < kSecondModeTries; ++attempt) {
                    const int other = movable_[rng() % static_cast<std::uint64_t>(size)];
                    if (other == moved || schedule.executionModeCountOf(other) < 2) continue;
                    if (schedule.jobs[schedule.allocations[other].job].project != project) continue;
                    switchMode(schedule, other, rng);
                    break;
                }
            }
        } else if (rng() % kGroupOdds == 0) {
            // A group moves by a number of days: the allocation with everything before or after it,
            // or its whole project.
            std::int64_t shift = 2;
            while (shift < 2 * kMaxShift && (rng() & 1u) != 0) shift *= 2;
            const bool earlier = (rng() & 1u) != 0;
            if (earlier) shift = -shift;
            if (schedule.projects.size() > 1 && (rng() & 1u) != 0) {
                const int project = schedule.jobs[schedule.allocations[moved].job].project;
                for (int a = 0; a < count; ++a) {
                    if (schedule.jobs[schedule.allocations[a].job].project == project)
                        key_[a] += shift;
                }
            } else {
                seen_.assign(count, 0);
                stack_.assign(1, moved);
                seen_[moved] = 1;
                while (!stack_.empty()) {
                    const int a = stack_.back();
                    stack_.pop_back();
                    key_[a] += shift;
                    const std::vector<int>& next =
                            earlier ? schedule.allocations[a].predecessorAllocations
                                    : schedule.successorAllocations[a];
                    for (int b : next) {
                        if (!seen_[b]) {
                            seen_[b] = 1;
                            stack_.push_back(b);
                        }
                    }
                }
            }
        } else if (rng() % kShuffleOdds == 0) {
            // A few neighbours trade their places at random.
            const int span = std::min(size - at, 3 + static_cast<int>(rng() % 3));
            for (int i = span - 1; i > 0; --i) {
                const int j = static_cast<int>(rng() % static_cast<std::uint64_t>(i + 1));
                std::swap(key_[movable_[at + i]], key_[movable_[at + j]]);
            }
        } else {
            int other_at;
            if (rng() % kFarOdds == 0) {
                other_at = static_cast<int>(rng() % static_cast<std::uint64_t>(size));
                if (other_at == at) return false;
            } else {
                int distance = 1;
                while (distance < kReach && (rng() & 1u) != 0) ++distance;
                other_at = (rng() & 1u) != 0 ? at + distance : at - distance;
                if (other_at < 0 || other_at >= size) return false;
            }
            const int other = movable_[other_at];
            if (rng() % 3 == 0) {
                std::swap(key_[moved], key_[other]);
            } else {
                key_[moved] = key_[other] + (other_at > at ? 1 : -1);
            }
        }

        serialSchedule(schedule, value_, key_, position_, start_, end_, planned_, decoder_);

        changed_.clear();
        ctx.editor.begin_batch();
        for (int a : schedule.topologicalOrder) {
            const int before = schedule.allocations[a].modeDelay;
            if (before == planned_[a]) continue;
            changed_.push_back({a, before});
            ctx.editor.assign(a, planned_[a]);
            entities.push_back(a);
        }
        ctx.editor.end_batch();
        return !changed_.empty();
    }

    void undo_last(optimaru::OperatorContext<ProjectJobSchedule>& ctx) override {
        ctx.editor.begin_batch();
        for (auto it = changed_.rbegin(); it != changed_.rend(); ++it) {
            ctx.editor.assign(it->first, it->second);
        }
        ctx.editor.end_batch();
    }

private:
    void switchMode(const ProjectJobSchedule& schedule, int allocation, std::mt19937_64& rng) {
        const int modeCount = schedule.executionModeCountOf(allocation);
        const int current = schedule.executionModeIndexOfValue(allocation, value_[allocation]);
        const int next = (current + 1 +
                          static_cast<int>(rng() % static_cast<std::uint64_t>(modeCount - 1))) %
                         modeCount;
        value_[allocation] = schedule.valueOf(schedule.delayOfValue(value_[allocation]), next);
    }

    // Scratch, reused across moves.
    std::vector<int> value_;         // per allocation: its value, with the changed mode
    std::vector<int> start_;         // per allocation: start, first as read, then as placed
    std::vector<int> end_;           // per allocation: end, likewise
    std::vector<std::int64_t> key_;  // per allocation: its place in the order
    std::vector<int> position_;      // per allocation: its topological position
    std::vector<int> movable_;       // the allocations that are not pinned, by start
    std::vector<int> planned_;       // per allocation: its value after the move
    std::vector<char> seen_;         // per allocation: in the group that moves
    std::vector<char> lateProject_;  // per project: ends after its critical path
    std::vector<int> stack_;         // the walk over the precedence graph
    std::vector<std::pair<int, int>> changed_;  // (allocation, value before), for the undo
    SerialScheduleScratch decoder_;             // the placement's profile and heap
};

}  // namespace pjs

#endif  // PJS_MOVE_CUSTOM_SERIAL_SCHEDULE_MOVE_HPP
