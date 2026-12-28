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

// ---------------------------------------------------------------------------
// ResiteFacilitiesMove: another set of sites around one consumer
// ---------------------------------------------------------------------------
// SwapFacilityMove trades one facility for another. Two things stay out of its
// reach: a solution with one facility more, and a better set in which two sites
// change together, each change on its own being worse. This move draws a consumer
// and changes the sites around it, opening up to two and closing up to two:
//   1. the kind (how many to open, how many to close) is drawn from kKinds; the
//      facilities are drawn among the kSpread nearest closed and open ones of the
//      consumer;
//   2. the consumers of the closed facilities go, in random order, to the nearest
//      facility with room (the add step), and the opened ones take the consumers
//      nearer to them (the pull step);
//   3. the settle step then improves who goes where around all of them, so that the
//      acceptor judges a set of sites by a good assignment and not by a first one.
// A consumer that finds no room = no move.
//
// Cost per move: a few O(consumers) passes, `reach` consumers looked at for each
// facility that takes, and at most kSettleLimit improvements in the settle step.
class ResiteFacilitiesMove final : public optimaru::BatchMove<FacilityLocationProblem> {
public:
    // How far down a consumer's list of facilities the sites are looked for.
    static constexpr int kSurroundings = 24;
    static constexpr int kSpread = 6;
    static constexpr int kPullRounds = 2;
    static constexpr int kSettleLimit = 60;

    // `preference`, `keep`, `nearest` and `reach` as for SwapFacilityMove;
    // `surroundings` is the same list as `preference`, `wide` facilities long.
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
    // One for one half of the time, one more or one fewer, and the pairs.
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

    // The nearest open facility of the surroundings with room for the
    // consumer, for when its shortlist has none; -1 when there is none.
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

    // Scratch, reused across moves (no per-move allocation).
    FacilityPlan plan_;
    std::vector<int> opened_;
    std::vector<int> closed_;
    std::vector<int> members_;
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_RESITE_FACILITIES_MOVE_HPP
