#ifndef ALB_MOVE_CUSTOM_CLOSE_STATION_MOVE_HPP
#define ALB_MOVE_CUSTOM_CLOSE_STATION_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "alb/model/domain.hpp"
#include "alb/move/custom/station_window.hpp"
#include "optimaru/move/custom/operators.hpp"

namespace alb {

// Empties one used station in a single move. usedStationsCost falls only when the last task of a
// station leaves, so no change of one task gets there. Picks the lighter of two random stations and
// moves its tasks in topological order, each to the nearest used station of its window with room,
// else the nearest one with room, else the less loaded neighbour. O(tasks + stations) per move.
class CloseStationMove final : public optimaru::MoveOperator<AssemblyLineBalancingProblem> {
public:
    static constexpr const char* kSetting = "close_station";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription = "empty one used station in a single step.";

    // Null with one station: nowhere to move the tasks to.
    template <typename Context>
    static std::unique_ptr<CloseStationMove> from(const Context& context) {
        if (context.problem.stationCount < 2) return nullptr;
        return std::make_unique<CloseStationMove>(context.rank);
    }

    explicit CloseStationMove(std::shared_ptr<const std::vector<int>> rank)
        : rank_(std::move(rank)) {}

    const char* name() const override { return "closeStation"; }

    bool apply(optimaru::OperatorContext<AssemblyLineBalancingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        AssemblyLineBalancingProblem& problem = ctx.editor.solution();
        const int stationCount = problem.stationCount;
        const int taskCount = problem.taskCount();

        load_.assign(stationCount, 0);
        count_.assign(stationCount, 0);
        for (const Task& task : problem.tasks) {
            if (task.station >= 0) {
                load_[task.station] += task.duration;
                ++count_[task.station];
            }
        }
        used_.clear();
        for (int s = 0; s < stationCount; ++s) {
            if (count_[s] > 0) used_.push_back(s);
        }
        if (used_.size() < 2) return false;  // nowhere to move the tasks to

        int victim = used_[rng() % used_.size()];
        const int rival = used_[rng() % used_.size()];
        if (load_[rival] < load_[victim]) victim = rival;

        members_.clear();
        for (int t = 0; t < taskCount; ++t) {
            if (problem.tasks[t].station == victim) members_.push_back(t);
        }
        const std::vector<int>& rank = *rank_;
        std::sort(members_.begin(), members_.end(),
                  [&rank](int a, int b) { return rank[a] < rank[b]; });

        // Being emptied, so never a target.
        load_[victim] = 0;
        count_[victim] = 0;
        lastVictim_ = victim;

        ctx.editor.begin_batch();
        for (int t : members_) {
            const int target = pickTarget(problem, t, victim);
            ctx.editor.assign(t, target);
            load_[target] += problem.tasks[t].duration;
            ++count_[target];
            entities.push_back(t);
        }
        ctx.editor.end_batch();
        return true;
    }

    void undo_last(optimaru::OperatorContext<AssemblyLineBalancingProblem>& ctx) override {
        ctx.editor.begin_batch();
        for (int t : members_) ctx.editor.assign(t, lastVictim_);
        ctx.editor.end_batch();
    }

private:
    int pickTarget(const AssemblyLineBalancingProblem& problem, int task, int victim) const {
        const int stationCount = problem.stationCount;
        const std::int64_t duration = problem.tasks[task].duration;
        const StationWindow window = windowOf(problem, task);
        auto fits = [&](int s) { return load_[s] + duration <= problem.cycleTime; };
        int roomy = -1;  // nearest station in the window with room (maybe unused)
        for (int k = 1; k < stationCount; ++k) {
            const int below = victim - k;
            const int above = victim + k;
            const bool belowIn = below >= window.lo && below <= window.hi && below >= 0;
            const bool aboveIn = above >= window.lo && above <= window.hi && above < stationCount;
            if (belowIn && fits(below)) {
                if (count_[below] > 0) return below;
                if (roomy < 0) roomy = below;
            }
            if (aboveIn && fits(above)) {
                if (count_[above] > 0) return above;
                if (roomy < 0) roomy = above;
            }
            if (below < window.lo && above > window.hi) break;
        }
        if (roomy >= 0) return roomy;
        // Nothing fits in the window: the less loaded neighbour.
        const int below = victim - 1;
        const int above = victim + 1;
        if (below < 0) return above < stationCount ? above : victim;
        if (above >= stationCount) return below;
        return load_[above] < load_[below] ? above : below;
    }

    std::shared_ptr<const std::vector<int>> rank_;  // topological rank per task

    // Scratch, reused across moves.
    std::vector<std::int64_t> load_;
    std::vector<int> count_;
    std::vector<int> used_;
    std::vector<int> members_;
    int lastVictim_ = -1;
};

}  // namespace alb

#endif  // ALB_MOVE_CUSTOM_CLOSE_STATION_MOVE_HPP
