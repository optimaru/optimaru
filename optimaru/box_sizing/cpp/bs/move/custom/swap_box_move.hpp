#ifndef BS_MOVE_CUSTOM_SWAP_BOX_MOVE_HPP
#define BS_MOVE_CUSTOM_SWAP_BOX_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "bs/move/custom/open_set.hpp"

namespace bs {

// Opens a size that is not in use and closes one that is, in one step. At maxBoxTypes this is the
// only way to another set of sizes.
//
// The size to open is drawn uniformly. The size to close is the one whose closing costs the least
// once the new size is open; one time in kRandomClose it is drawn uniformly, so that a walk does
// not always repeat the same swap.
class SwapBoxMove final : public OpenSetMove {
public:
    static constexpr const char* kSetting = "swap_box";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "open a size and close another in one step, three times in four the one whose "
            "closing costs the least. At max_box_types it is the only way to another set of "
            "sizes.";
    static constexpr int kRandomClose = 4;

    template <typename Context>
    static std::unique_ptr<SwapBoxMove> from(const Context& context) {
        return makeFor<SwapBoxMove>(context);
    }
    using OpenSetMove::OpenSetMove;

    const char* name() const override { return "swapBox"; }

    bool apply(optimaru::OperatorContext<BoxSizingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const BoxSizingProblem& problem = ctx.editor.solution();
        census(problem);
        if (closed_.empty() || closable_.empty()) return false;
        const int opening = closed_[optimaru::random_index(rng, static_cast<int>(closed_.size()))];
        int closing = closable_[optimaru::random_index(rng, static_cast<int>(closable_.size()))];
        if (closable_.size() > 1 && optimaru::random_index(rng, kRandomClose) != 0) {
            closing = cheapestToClose(problem, opening);
        }
        planned_[opening] = 1;
        planned_[closing] = 0;
        return commit(ctx, entities, closing);
    }

private:
    // The size in use (not required) whose parcels pay the least more when it closes and `opening`
    // opens.
    //
    // One pass over the groups of parcels: a group that the new size serves cheaper moves there and
    // costs its size nothing; any other group charges its cheapest size in use with what the next
    // cheapest would cost more. A parcel that another move left elsewhere is counted as if it were
    // in its cheapest size: this only picks what to propose.
    int cheapestToClose(const BoxSizingProblem& problem, int opening) {
        inUse_.clear();
        for (int box : ranking_->order) {
            if (planned_[box]) inUse_.push_back(box);
        }
        loss_.assign(planned_.size(), 0.0);
        const bool perGroup = ranking_->perGroup;
        for (std::size_t g = 0; g < ranking_->groups.size(); ++g) {
            const int group = static_cast<int>(g);
            const int p = ranking_->groups[g].front();  // what takes it takes its group
            // The two cheapest sizes in use that take the group.
            int first = -1;
            int second = -1;
            // With shipping prices the group's own order (only boxes that take it), else the sizes
            // in use.
            for (int box : perGroup ? ranking_->groupOrder[g] : inUse_) {
                if (perGroup ? !planned_[box] : !problem.fits(p, box)) continue;
                if (first < 0) {
                    first = box;
                } else {
                    second = box;
                    break;
                }
            }
            if (first < 0) continue;  // nothing in use takes it: it stays where it is
            const bool takes = problem.fits(p, opening);
            if (takes && ranking_->rankOf(group, opening) < ranking_->rankOf(group, first)) {
                continue;  // it moves to the new size
            }
            double next = std::numeric_limits<double>::infinity();
            if (second >= 0) next = ranking_->priceOf(group, second);
            if (takes) next = std::min(next, ranking_->priceOf(group, opening));
            loss_[first] += static_cast<double>(ranking_->groupQuantity[g]) *
                            (next - ranking_->priceOf(group, first));
        }
        // If every loss is infinite the first one is returned; commit() then brings in the size its
        // parcels need or makes no move.
        int best = closable_.front();
        for (int box : closable_) {
            if (loss_[box] < loss_[best]) best = box;
        }
        return best;
    }

    std::vector<int> inUse_;    // the sizes in use, cheapest first
    std::vector<double> loss_;  // per size: what closing it costs its parcels
};

}  // namespace bs

#endif  // BS_MOVE_CUSTOM_SWAP_BOX_MOVE_HPP
