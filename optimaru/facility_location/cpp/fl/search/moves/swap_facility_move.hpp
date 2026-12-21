#ifndef FL_SEARCH_MOVES_SWAP_FACILITY_MOVE_HPP
#define FL_SEARCH_MOVES_SWAP_FACILITY_MOVE_HPP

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

// ---------------------------------------------------------------------------
// SwapFacilityMove — close one facility and open another
// ---------------------------------------------------------------------------
// CloseFacilityMove takes a facility out of the solution and nothing puts
// another one in: once the search has settled on its facilities, opening one
// is a change move that pays a whole setup cost for a single consumer, and
// late acceptance turns it down. So the search keeps the facilities it has
// and only improves who goes where.
//
// This move opens a closed facility f and closes an open one g in one step:
//   1. f is drawn uniformly among the closed facilities, and g is the
//      facility of one of the kSeeds consumers nearest to f, so g serves
//      where f stands;
//   2. the consumers of g leave, the farthest from f first, each to the
//      nearest facility with room among the open ones of its shortlist and
//      f;
//   3. a facility that has just gained room takes the consumers that are
//      nearer to it than to the facility they are at, nearest first, while
//      it has room: first f, then (kPullRounds rounds in all) the facilities
//      that gave consumers away.
// A consumer of g that finds no room = no move. The acceptor judges the whole
// trade in one score evaluation. Steps 2 and 3 are the add and pull steps of
// FacilityPlan (search/moves/facility_plan.hpp); OpenFacilityMove (open_facility_move.hpp) is
// step 3 on its own.
//
// Cost per move: two O(consumers) passes (the census and the consumers of
// g), and `reach` consumers looked at for each facility that takes.
class SwapFacilityMove final : public optimaru::MoveOperator<FacilityLocationProblem> {
public:
    static constexpr int kSeeds = 8;
    static constexpr int kPullRounds = 2;

    // `preference`: as for CloseFacilityMove. `nearest`: per facility, the
    // `reach` nearest consumers in ascending distance (flattened
    // facilityIndex * reach + rank). `reach` and `keep` are at least 1:
    // runEngine registers the move for a problem with consumers and
    // facilities only (Solver::solve returns before it otherwise).
    SwapFacilityMove(std::shared_ptr<std::vector<int>> preference, int keep,
                     std::shared_ptr<std::vector<int>> nearest, int reach)
        : preference_(std::move(preference)),
          keep_(keep),
          nearest_(std::move(nearest)),
          reach_(reach) {}

    const char* name() const override { return "swapFacility"; }

    bool apply(optimaru::OperatorContext<FacilityLocationProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const FacilityLocationProblem& problem = ctx.editor.solution();
        const int facilityCount = problem.facilityCount();
        const int consumerCount = problem.consumerCount();

        // Census: the plan starts as the current assignment.
        plan_.load(problem);
        closed_.clear();
        for (int f = 0; f < facilityCount; ++f) {
            if (!plan_.isOpen(f)) closed_.push_back(f);
        }
        if (closed_.empty()) return false;  // nothing to open

        const int opened = closed_[rng() % closed_.size()];
        const int* around = nearest_->data() + static_cast<std::size_t>(opened) * reach_;
        const int closing = plan_.facilityOf(around[rng() % std::min(kSeeds, reach_)]);
        if (closing < 0) return false;  // inside a ruin: that consumer is nowhere
        plan_.close(closing);
        plan_.open(opened);

        // The consumers of the closing facility, the farthest from the new
        // one first: they are the ones the other facilities have to take.
        // Ranked by meters, not by weighted distance: the move's search was
        // measured on meters, and with the default weights both orders agree.
        members_.clear();
        for (int c = 0; c < consumerCount; ++c) {
            if (plan_.facilityOf(c) == closing) members_.push_back(c);
        }
        std::sort(members_.begin(), members_.end(), [&problem, opened](int a, int b) {
            const std::int64_t da = problem.distanceOf(a, opened);
            const std::int64_t db = problem.distanceOf(b, opened);
            return da != db ? da > db : a < b;
        });
        // Add: each to its nearest facility with room.
        for (int c : members_) {
            if (!plan_.addToNearest(problem, *preference_, keep_, c, opened))
                return false;  // no room for this one: no move
        }

        // Pull: whoever gained room takes the consumers nearer to it.
        plan_.pull(problem, *nearest_, reach_, opened, kPullRounds);

        plan_.commit(ctx.editor, entities);
        return true;
    }

    void undo_last(optimaru::OperatorContext<FacilityLocationProblem>& ctx) override {
        plan_.undo(ctx.editor);
    }

private:
    std::shared_ptr<std::vector<int>> preference_;
    int keep_;
    std::shared_ptr<std::vector<int>> nearest_;
    int reach_;

    // Scratch, reused across moves (no per-move allocation).
    FacilityPlan plan_;
    std::vector<int> closed_;
    std::vector<int> members_;
};

}  // namespace fl

#endif  // FL_SEARCH_MOVES_SWAP_FACILITY_MOVE_HPP
