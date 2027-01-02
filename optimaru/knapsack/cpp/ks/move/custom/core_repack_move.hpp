#ifndef KS_MOVE_CUSTOM_CORE_REPACK_MOVE_HPP
#define KS_MOVE_CUSTOM_CORE_REPACK_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "ks/construct/construction.hpp"
#include "ks/model/domain.hpp"
#include "optimaru/utils/random.hpp"
#include "optimaru/move/custom/operators.hpp"

namespace ks {

// Decides a window of items around the break item anew. In value / weight order a good selection
// takes the items above some break point and leaves those below, so what is left to decide is in a
// narrow band around it. The exchanges there are two items for one or larger; every single flip of
// one is worse or over capacity.
//
// Takes 8 to 64 ranks to each side of a point near the break item (both drawn per move), frees the
// capacity its selected items hold and fills it with the most valuable subset of the window, a
// small knapsack solved by dynamic programming. No move when that subset is worth no more than the
// one in place, when the selection is over capacity or when the table would be too large (the
// window is narrowed first).
//
// Looks at the capacity only; the other constraints are left to the score. A move costs a pass over
// the items plus the table, far more than a flip, so the solver draws it rarely
// (custom_moves.share).
class CoreRepackMove final : public optimaru::MoveOperator<KnapsackProblem> {
public:
    static constexpr const char* kSetting = "core_repack";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "select anew, by dynamic programming over the weight, the best items of a window around "
            "the break item of the value / weight order. It finds the exchanges at the capacity that "
            "no flip or swap reaches, and looks at the capacity only.";

    template <typename Context>
    static std::unique_ptr<CoreRepackMove> from(const Context& context) {
        if (context.problem.itemCount() < 2) return nullptr;
        return std::make_unique<CoreRepackMove>(context.problem);
    }
    explicit CoreRepackMove(const KnapsackProblem& problem) : order_(densityOrder(problem)) {
        // The first rank that no longer fits (the last one when all fit). Looks at the capacity
        // only: mandatory or forbidden items may move the real boundary.
        const int n = problem.itemCount();
        std::int64_t room = problem.capacity;
        breakRank_ = std::max(0, n - 1);
        for (int rank = 0; rank < n; ++rank) {
            const std::int64_t weight = problem.items[order_[rank]].weight;
            if (weight > room) {
                breakRank_ = rank;
                break;
            }
            room -= weight;
        }
    }

    const char* name() const override { return "coreRepack"; }

    bool apply(optimaru::OperatorContext<KnapsackProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const KnapsackProblem& problem = ctx.editor.solution();
        const int n = static_cast<int>(order_.size());
        if (n < 2) return false;

        // The free capacity, counted down so that no sum can overflow.
        std::int64_t slack = problem.capacity;
        for (const Item& item : problem.items) {
            if (!item.isSelected()) continue;
            if (item.weight > slack) return false;
            slack -= item.weight;
        }

        int reach = 8 << optimaru::random_index(rng, 4);  // 8, 16, 32 or 64
        const int centre = breakRank_ - reach / 2 + optimaru::random_index(rng, reach + 1);
        for (; reach >= 2; reach /= 2) {
            const int low = std::clamp(centre - reach, 0, n - 1);
            const int high = std::clamp(centre + reach, 0, n - 1);
            window_.assign(order_.begin() + low, order_.begin() + high + 1);
            // What the window may weigh: the free capacity plus its selected items.
            std::int64_t room = slack;
            std::int64_t valueInPlace = 0;
            for (int item : window_) {
                if (problem.items[item].isSelected()) {
                    room += problem.items[item].weight;
                    valueInPlace += problem.items[item].value;
                }
            }
            // The table has window x (room + 1) cells. Divided, because a capacity may be near the
            // int64 limit.
            if (room >= kMaxCells / static_cast<std::int64_t>(window_.size())) continue;
            if (!repack(problem, room, valueInPlace)) return false;
            ctx.editor.begin_batch();
            for (int item : flipped_) ctx.editor.assign(item, flippedValue(problem, item));
            ctx.editor.end_batch();
            entities = flipped_;
            return true;
        }
        return false;
    }

    // A flip is its own inverse.
    void undo_last(optimaru::OperatorContext<KnapsackProblem>& ctx) override {
        const KnapsackProblem& problem = ctx.editor.solution();
        ctx.editor.begin_batch();
        for (int item : flipped_) ctx.editor.assign(item, flippedValue(problem, item));
        ctx.editor.end_batch();
    }

private:
    // Largest table of one move, in cells.
    static constexpr std::int64_t kMaxCells = 1'000'000;

    static int flippedValue(const KnapsackProblem& problem, int item) {
        return problem.items[item].isSelected() ? kNotSelected : kSelected;
    }

    // Finds the most valuable subset of the window within `room` and puts the items it changes in
    // flipped_. False when it is worth no more than the one in place.
    bool repack(const KnapsackProblem& problem, std::int64_t room, std::int64_t valueInPlace) {
        const std::size_t loads = static_cast<std::size_t>(room) + 1;
        best_.assign(loads, 0);
        taken_.assign(window_.size() * loads, 0);
        for (std::size_t k = 0; k < window_.size(); ++k) {
            const Item& item = problem.items[window_[k]];
            if (item.weight > room) continue;
            const std::size_t weight = static_cast<std::size_t>(item.weight);
            for (std::size_t at = loads - 1; at >= weight; --at) {
                const std::int64_t with = best_[at - weight] + item.value;
                if (with > best_[at]) {
                    best_[at] = with;
                    taken_[k * loads + at] = 1;
                }
                if (at == 0) break;  // unsigned: only reachable with a zero weight
            }
        }
        if (best_[loads - 1] <= valueInPlace) return false;

        flipped_.clear();
        std::size_t at = loads - 1;
        for (std::size_t k = window_.size(); k-- > 0;) {
            const Item& item = problem.items[window_[k]];
            const bool take = taken_[k * loads + at] != 0;
            if (take) at -= static_cast<std::size_t>(item.weight);
            if (take != item.isSelected()) flipped_.push_back(window_[k]);
        }
        return !flipped_.empty();
    }

    std::vector<int> order_;  // item indices by descending density
    int breakRank_ = 0;

    // Scratch, reused across moves.
    std::vector<int> window_;
    std::vector<std::int64_t> best_;
    std::vector<char> taken_;
    std::vector<int> flipped_;  // the last move's items
};

}  // namespace ks

#endif  // KS_MOVE_CUSTOM_CORE_REPACK_MOVE_HPP
