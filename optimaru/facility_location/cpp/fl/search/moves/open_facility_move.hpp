#ifndef FL_SEARCH_MOVES_OPEN_FACILITY_MOVE_HPP
#define FL_SEARCH_MOVES_OPEN_FACILITY_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "fl/search/moves/facility_plan.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace fl {

// The pull step on its own: open a closed facility, drawn uniformly, and let
// it take the consumers nearer to it than to their facility while it has
// room, then (kPullRounds rounds in all) the facilities that gave consumers
// away. No facility closes in this move: one empties only when the pull takes
// all its consumers. It is what neither CloseFacilityMove nor
// SwapFacilityMove does, a solution with one facility more; the acceptor
// judges the setup cost against the distance saved in one score evaluation.
// Off by default (Solver::Config::open_facility_moves).
//
// Cost per move: one O(consumers + facilities) census and `reach` consumers
// looked at for each facility that takes.
class OpenFacilityMove final : public optimaru::MoveOperator<FacilityLocationProblem> {
public:
    static constexpr int kPullRounds = 2;

    // `nearest` and `reach` as buildNearestConsumers gives them, reach >= 1.
    OpenFacilityMove(std::shared_ptr<std::vector<int>> nearest, int reach)
        : nearest_(std::move(nearest)), reach_(reach) {}

    const char* name() const override { return "openFacility"; }

    bool apply(optimaru::OperatorContext<FacilityLocationProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const FacilityLocationProblem& problem = ctx.editor.solution();
        plan_.load(problem);
        closed_.clear();
        for (int f = 0; f < problem.facilityCount(); ++f) {
            if (!plan_.isOpen(f)) closed_.push_back(f);
        }
        if (closed_.empty()) return false;  // nothing to open

        const int opened = closed_[rng() % closed_.size()];
        plan_.open(opened);
        plan_.pull(problem, *nearest_, reach_, opened, kPullRounds);
        if (!plan_.touchedAny()) return false;  // nobody is nearer to it
        plan_.commit(ctx.editor, entities);
        // The strict nearness test never pulls a consumer back to where it
        // was, so a touched plan changes something; this guards that.
        return plan_.committedAny();
    }

    void undo_last(optimaru::OperatorContext<FacilityLocationProblem>& ctx) override {
        plan_.undo(ctx.editor);
    }

private:
    std::shared_ptr<std::vector<int>> nearest_;
    int reach_;
    FacilityPlan plan_;
    std::vector<int> closed_;
};

}  // namespace fl

#endif  // FL_SEARCH_MOVES_OPEN_FACILITY_MOVE_HPP
