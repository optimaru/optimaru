#ifndef FL_MOVE_CUSTOM_OPEN_FACILITY_MOVE_HPP
#define FL_MOVE_CUSTOM_OPEN_FACILITY_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "fl/move/custom/facility_plan.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/utils/random.hpp"

namespace fl {

// Opens a random closed facility and lets it take the consumers nearer to it (FacilityPlan::pull).
// It closes none, unless the pull takes all consumers of one, so it reaches a solution with one
// facility more. Off by default. O(consumers + facilities) plus `reach` consumers per facility that
// takes.
class OpenFacilityMove final : public optimaru::BatchMove<FacilityLocationProblem> {
public:
    static constexpr int kPullRounds = 2;

    // `nearest` and `reach` as in buildNearestConsumers(), reach >= 1.
    OpenFacilityMove(std::shared_ptr<std::vector<int>> nearest, int reach)
        : nearest_(std::move(nearest)), reach_(reach) {}

    const char* name() const override { return "openFacility"; }

    bool propose(const FacilityLocationProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        plan_.load(problem);
        closed_.clear();
        for (int f = 0; f < problem.facilityCount(); ++f) {
            if (!plan_.isOpen(f)) closed_.push_back(f);
        }
        if (closed_.empty()) return false;  // nothing to open

        const int opened = closed_[rng() % closed_.size()];
        plan_.open(opened);
        plan_.pull(problem, *nearest_, reach_, opened, kPullRounds);
        plan_.propose(problem, changes);
        return true;  // no change at all, nobody being nearer to it, is no move
    }

private:
    std::shared_ptr<std::vector<int>> nearest_;
    int reach_;
    FacilityPlan plan_;
    std::vector<int> closed_;
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_OPEN_FACILITY_MOVE_HPP
