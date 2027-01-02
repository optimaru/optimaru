#ifndef FL_MOVE_CUSTOM_SWAP_FACILITY_MOVE_HPP
#define FL_MOVE_CUSTOM_SWAP_FACILITY_MOVE_HPP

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

// Opens one facility and closes another in a single move. Opening one with a change move costs a
// whole setup cost for one consumer and is rejected, so without this move the search keeps the
// facilities it first settled on.
//
// 1. Opens a random closed facility f and closes g, the facility of one of the kSeeds consumers
//    nearest to f.
// 2. The consumers of g go to the nearest facility with room, f included.
// 3. f takes the consumers nearer to it while it has room, then the facilities that gave some away
//    do the same (FacilityPlan::pull).
//
// No move when a consumer of g finds no room. Two O(consumers) passes and `reach` consumers per
// facility that takes.
class SwapFacilityMove final : public optimaru::BatchMove<FacilityLocationProblem> {
public:
    static constexpr const char* kSetting = "swap_facility";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "open a closed facility and close the one that serves its surroundings in a single "
            "step. "
            "Without it the search keeps the facilities it first settles on.";

    // nullptr without a list of other facilities (close_facility_keep = 0).
    template <typename Context>
    static std::unique_ptr<SwapFacilityMove> from(const Context& context) {
        if (context.keep <= 0) return nullptr;
        const int reach = pullReach(context.problem);
        return std::make_unique<SwapFacilityMove>(context.nearest.facilities(context.keep),
                                                  context.keep, context.nearest.consumers(reach),
                                                  reach);
    }

    static constexpr int kSeeds = 8;
    static constexpr int kPullRounds = 2;

    // `preference` as in buildFacilityPreference(), `nearest` as in buildNearestConsumers(). `keep`
    // and `reach` are at least 1.
    SwapFacilityMove(std::shared_ptr<std::vector<int>> preference, int keep,
                     std::shared_ptr<std::vector<int>> nearest, int reach)
        : preference_(std::move(preference)),
          keep_(keep),
          nearest_(std::move(nearest)),
          reach_(reach) {}

    const char* name() const override { return "swapFacility"; }

    bool propose(const FacilityLocationProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int facilityCount = problem.facilityCount();
        const int consumerCount = problem.consumerCount();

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

        // The farthest from the new facility first, because the other facilities have to take them.
        // By meters, without distanceWeight.
        members_.clear();
        for (int c = 0; c < consumerCount; ++c) {
            if (plan_.facilityOf(c) == closing) members_.push_back(c);
        }
        std::sort(members_.begin(), members_.end(), [&problem, opened](int a, int b) {
            const std::int64_t da = problem.distanceOf(a, opened);
            const std::int64_t db = problem.distanceOf(b, opened);
            return da != db ? da > db : a < b;
        });
        for (int c : members_) {
            if (!plan_.addToNearest(problem, *preference_, keep_, c, opened))
                return false;  // no room for this one: no move
        }

        plan_.pull(problem, *nearest_, reach_, opened, kPullRounds);

        plan_.propose(problem, changes);
        return true;
    }

private:
    std::shared_ptr<std::vector<int>> preference_;
    int keep_;
    std::shared_ptr<std::vector<int>> nearest_;
    int reach_;

    // Scratch, reused across moves.
    FacilityPlan plan_;
    std::vector<int> closed_;
    std::vector<int> members_;
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_SWAP_FACILITY_MOVE_HPP
