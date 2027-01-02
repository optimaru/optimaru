#ifndef FL_MOVE_CUSTOM_RESITE_FACILITIES_MOVE_HPP
#define FL_MOVE_CUSTOM_RESITE_FACILITIES_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "fl/move/custom/facility_plan.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/utils/random.hpp"

namespace fl {

// Changes the set of sites around one random consumer. SwapFacilityMove trades one facility for
// another; this move also reaches one facility more, and sets in which two sites have to change
// together.
//
// 1. Draws how many to open and to close (kKinds, up to two each), and which ones among the kSpread
//    nearest closed and open facilities.
// 2. The consumers of the closed facilities go, in random order, to the nearest facility with room;
//    the opened ones take the consumers nearer to them.
// 3. settle() improves who goes where, so that a set of sites is judged by a good assignment.
//
// No move when a consumer finds no room. A few O(consumers) passes, `reach` consumers per facility
// that takes and at most kSettleLimit improvements.
class ResiteFacilitiesMove final : public optimaru::BatchMove<FacilityLocationProblem> {
public:
    static constexpr const char* kSetting = "resite_facility";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "open and close up to two facilities each around one consumer, then let consumers move "
            "and "
            "trade places while the distance falls.";

    // How many of the consumer's nearest facilities are considered.
    static constexpr int kSurroundings = 24;
    static constexpr int kSpread = 6;
    static constexpr int kPullRounds = 2;
    static constexpr int kSettleLimit = 60;

    // nullptr without a list of other facilities (close_facility_keep = 0).
    template <typename Context>
    static std::unique_ptr<ResiteFacilitiesMove> from(const Context& context) {
        if (context.keep <= 0) return nullptr;
        const int wide = std::min(context.problem.facilityCount(), kSurroundings);
        const int reach = pullReach(context.problem);
        return std::make_unique<ResiteFacilitiesMove>(
                context.nearest.facilities(context.keep), context.keep,
                context.nearest.facilities(wide), wide, context.nearest.consumers(reach), reach);
    }

    // As for SwapFacilityMove; `surroundings` is the same list as `preference`, `wide` long.
    ResiteFacilitiesMove(std::shared_ptr<std::vector<int>> preference, int keep,
                         std::shared_ptr<std::vector<int>> surroundings, int wide,
                         std::shared_ptr<std::vector<int>> nearest, int reach)
        : preference_(std::move(preference)),
          keep_(keep),
          surroundings_(std::move(surroundings)),
          wide_(wide),
          nearest_(std::move(nearest)),
          reach_(reach) {}

    const char* name() const override { return "resiteFacilities"; }

    bool propose(const FacilityLocationProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        plan_.load(problem);
        const int center = optimaru::random_index(rng, problem.consumerCount());
        const Kind kind = kKinds[optimaru::random_index(rng, kKindCount)];
        const int* around = surroundingsOf(center);
        opened_.clear();
        closed_.clear();
        for (int rank = 0; rank < wide_; ++rank) {
            (plan_.isOpen(around[rank]) ? closed_ : opened_).push_back(around[rank]);
        }
        if (!draw(opened_, kind.open, rng) || !draw(closed_, kind.close, rng)) return false;

        members_.clear();
        for (int c = 0; !closed_.empty() && c < problem.consumerCount(); ++c) {
            if (contains(closed_, plan_.facilityOf(c))) members_.push_back(c);
        }
        for (int f : closed_) plan_.close(f);
        for (int f : opened_) plan_.open(f);
        optimaru::random_shuffle(members_.begin(), members_.end(), rng);
        for (int c : members_) {
            const int other = openWithRoom(problem, c);
            if (other < 0 || !plan_.addToNearest(problem, *preference_, keep_, c, other))
                return false;  // no room for this one: no move
        }
        for (int f : opened_) plan_.pull(problem, *nearest_, reach_, f, kPullRounds);
        plan_.settle(problem, *preference_, keep_, kSettleLimit);

        plan_.propose(problem, changes);
        return !changes.empty();
    }

private:
    struct Kind {
        int open;
        int close;
    };
    // Half of the time one for one, else one more, one fewer or a pair.
    static constexpr int kKindCount = 12;
    static constexpr Kind kKinds[kKindCount] = {{1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 0}, {1, 0},
                                                {0, 1}, {0, 1}, {2, 1}, {1, 2}, {2, 2}, {2, 2}};

    const int* surroundingsOf(int consumerIndex) const {
        return surroundings_->data() + static_cast<std::size_t>(consumerIndex) * wide_;
    }

    static bool contains(const std::vector<int>& list, int value) {
        return std::find(list.begin(), list.end(), value) != list.end();
    }

    // Keeps `count` of the list (ascending distance), drawn among its nearest.
    static bool draw(std::vector<int>& list, int count, std::mt19937_64& rng) {
        const int size = static_cast<int>(list.size());
        if (size < count) return false;
        for (int i = 0; i < count; ++i) {
            const int offset = optimaru::random_index(rng, std::min(size - i, kSpread));
            std::swap(list[i], list[i + offset]);
        }
        list.resize(count);
        return true;
    }

    // The nearest open facility of the surroundings with room for the consumer, for when its own
    // list has none; -1 = none.
    int openWithRoom(const FacilityLocationProblem& problem, int consumerIndex) const {
        const int* order = surroundingsOf(consumerIndex);
        const auto demand = problem.consumers[consumerIndex].demand;
        for (int rank = 0; rank < wide_; ++rank) {
            if (plan_.isOpen(order[rank]) && plan_.fits(problem, order[rank], demand))
                return order[rank];
        }
        return -1;
    }

    std::shared_ptr<std::vector<int>> preference_;
    int keep_;
    std::shared_ptr<std::vector<int>> surroundings_;
    int wide_;
    std::shared_ptr<std::vector<int>> nearest_;
    int reach_;

    // Scratch, reused across moves.
    FacilityPlan plan_;
    std::vector<int> opened_;
    std::vector<int> closed_;
    std::vector<int> members_;
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_RESITE_FACILITIES_MOVE_HPP
