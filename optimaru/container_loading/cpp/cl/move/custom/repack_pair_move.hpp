#ifndef CL_MOVE_CUSTOM_REPACK_PAIR_MOVE_HPP
#define CL_MOVE_CUSTOM_REPACK_PAIR_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <vector>

#include "cl/model/domain.hpp"
#include "cl/score/calculation/packing.hpp"
#include "cl/move/custom/list_edit.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace cl {

// Loads the items of two containers in use again, every second time with an empty container as a
// third. It gathers a group that two containers share, and rebuilds loading orders that grew by
// single moves. Three times out of four the second container shares a group with the first, where
// one does.
//
//   1. The items are dealt out group by group, the group with the most
//      volume first. A group goes whole to the first container with room for
//      it: a drawn share of its volume (70 to 100%) and its weight limit. A
//      group that fits nowhere is dealt item by item.
//   2. Each container's items are put in the construction's order
//      (loadsBefore) and decoded. What finds no place goes on to the next
//      container.
//
// The move is made only when everything is placed within the weight limits and without a stacking,
// unloading or segregation violation. Otherwise one random item is relocated.
class RepackPairMove final : public optimaru::MoveOperator<ContainerLoadingProblem> {
public:
    static constexpr const char* kSetting = "repack";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "load the items of two containers in use again, group by group, every second time with "
            "an "
            "empty container as a third. A group stays whole wherever a container has room for it. "
            "Made only when every load comes out without a violation.";

    // Null with one container: no second one to load.
    template <typename Context>
    static std::unique_ptr<RepackPairMove> from(const Context& context) {
        if (context.problem.containers.size() < 2) return nullptr;
        return std::make_unique<RepackPairMove>(context.problem);
    }

    explicit RepackPairMove(const ContainerLoadingProblem& problem) { cache_.reset(problem); }

    const char* name() const override { return "repackPair"; }

    bool apply(optimaru::OperatorContext<ContainerLoadingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        ContainerLoadingProblem& problem = ctx.editor.solution();
        saved_.clear();
        used_.clear();
        for (std::size_t c = 0; c < problem.containers.size(); ++c) {
            if (!problem.containers[c].items.empty()) used_.push_back(static_cast<int>(c));
        }
        if (used_.size() < 2) return relocateOneItem(ctx, rng, entities, saved_);

        int target[3];
        target[0] = randomOf(used_, rng);
        target[1] = partnerOf(problem, target[0], rng);
        if (optimaru::random_bool(rng, 0.5)) std::swap(target[0], target[1]);
        int targets = 2;
        if (optimaru::random_bool(rng, 0.5)) {
            spare_.clear();
            for (std::size_t c = 0; c < problem.containers.size(); ++c) {
                if (problem.containers[c].items.empty()) spare_.push_back(static_cast<int>(c));
            }
            if (!spare_.empty()) target[targets++] = randomOf(spare_, rng);
        }

        pool_.clear();
        for (int side = 0; side < 2; ++side) {
            const std::vector<int>& list =
                    problem.containers[static_cast<std::size_t>(target[side])].items;
            pool_.insert(pool_.end(), list.begin(), list.end());
        }
        optimaru::random_shuffle(pool_.begin(), pool_.end(), rng);  // random among equals
        groupVolume_.assign(static_cast<std::size_t>(problem.groupCount), 0.0);
        for (int item : pool_) {
            const int group = problem.groupOf[static_cast<std::size_t>(item)];
            if (group >= 0)
                groupVolume_[static_cast<std::size_t>(group)] +=
                        static_cast<double>(problem.items[static_cast<std::size_t>(item)].volume());
        }
        const auto together = [this, &problem](int item) {
            const int group = problem.groupOf[static_cast<std::size_t>(item)];
            return group >= 0 ? groupVolume_[static_cast<std::size_t>(group)]
                              : static_cast<double>(
                                        problem.items[static_cast<std::size_t>(item)].volume());
        };
        std::stable_sort(pool_.begin(), pool_.end(), [&problem, &together](int a, int b) {
            if (together(a) != together(b)) return together(a) > together(b);
            const int groupA = problem.groupOf[static_cast<std::size_t>(a)];
            const int groupB = problem.groupOf[static_cast<std::size_t>(b)];
            if (groupA != groupB) return groupA < groupB;
            return problem.items[static_cast<std::size_t>(a)].volume() >
                   problem.items[static_cast<std::size_t>(b)].volume();
        });

        // 1. Deal the items out.
        double room[3];
        std::int64_t weight[3] = {0, 0, 0};
        for (int t = 0; t < targets; ++t) {
            const double share = optimaru::random_real(rng, 0.70, 1.0);
            room[t] = share *
                      static_cast<double>(
                              problem.containers[static_cast<std::size_t>(target[t])].volume());
            plan_[t].clear();
        }
        const auto takes = [&](int t, double volume, std::int64_t load) {
            const Container& to = problem.containers[static_cast<std::size_t>(target[t])];
            return volume <= room[t] && (!to.maxWeight || weight[t] + load <= *to.maxWeight);
        };
        const auto allowsAll = [&](int t, std::size_t from, std::size_t to) {
            for (std::size_t i = from; i < to; ++i) {
                if (!problem.allowed(pool_[i], target[t])) return false;
            }
            return true;
        };
        const auto give = [&](int t, std::size_t from, std::size_t to) {
            for (std::size_t i = from; i < to; ++i) {
                const Item& box = problem.items[static_cast<std::size_t>(pool_[i])];
                plan_[t].push_back(pool_[i]);
                room[t] -= static_cast<double>(box.volume());
                weight[t] += box.weight;
            }
        };
        for (std::size_t first = 0; first < pool_.size();) {
            const int group = problem.groupOf[static_cast<std::size_t>(pool_[first])];
            std::size_t last = first + 1;
            while (group >= 0 && last < pool_.size() &&
                   problem.groupOf[static_cast<std::size_t>(pool_[last])] == group)
                ++last;
            double volume = 0.0;
            std::int64_t load = 0;
            for (std::size_t i = first; i < last; ++i) {
                volume += static_cast<double>(
                        problem.items[static_cast<std::size_t>(pool_[i])].volume());
                load += problem.items[static_cast<std::size_t>(pool_[i])].weight;
            }
            int whole = -1;
            for (int t = 0; t < targets && whole < 0; ++t) {
                if (takes(t, volume, load) && allowsAll(t, first, last)) whole = t;
            }
            if (whole >= 0) {
                give(whole, first, last);
            } else {
                for (std::size_t i = first; i < last; ++i) {
                    const Item& box = problem.items[static_cast<std::size_t>(pool_[i])];
                    // The first that has room and may take it, else the last it may go in, else the
                    // last.
                    int single = targets - 1;
                    for (int t = targets - 1; t >= 0; --t) {
                        if (problem.allowed(pool_[i], target[t])) {
                            single = t;
                            break;
                        }
                    }
                    for (int t = 0; t < targets - 1; ++t) {
                        if (problem.allowed(pool_[i], target[t]) &&
                            takes(t, static_cast<double>(box.volume()), box.weight)) {
                            single = t;
                            break;
                        }
                    }
                    give(single, i, i + 1);
                }
            }
            first = last;
        }

        // 2. Load each; what one cannot place goes on to the next.
        for (int t = 0; t < targets; ++t) {
            const Container& to = problem.containers[static_cast<std::size_t>(target[t])];
            if (to.maxWeight && weight[t] > *to.maxWeight)
                return relocateOneItem(ctx, rng, entities, saved_);
            if (plan_[t].empty()) continue;
            inLoadingOrder(problem, plan_[t]);
            const Packing& packing = cache_.packing(problem, target[t], plan_[t]);
            if (stackingExcess(problem, packing) + unloadingBlocks(problem, packing) +
                        stackingViolations(problem, packing) + segregationPairs(problem, packing) >
                0)
                return relocateOneItem(ctx, rng, entities, saved_);
            if (packing.unplaced() == 0) continue;
            if (t + 1 == targets) return relocateOneItem(ctx, rng, entities, saved_);
            trial_.clear();
            for (std::size_t position = 0; position < plan_[t].size(); ++position) {
                const int item = plan_[t][position];
                if (packing.boxOf[position] >= 0) {
                    trial_.push_back(item);
                } else {
                    plan_[t + 1].push_back(item);
                    weight[t + 1] += problem.items[static_cast<std::size_t>(item)].weight;
                }
            }
            plan_[t].swap(trial_);
        }
        for (int t = 0; t < targets; ++t) {
            if (plan_[t] != problem.containers[static_cast<std::size_t>(target[t])].items)
                saved_.replace(ctx, target[t], plan_[t]);
        }
        if (saved_.empty()) return relocateOneItem(ctx, rng, entities, saved_);
        entities.insert(entities.end(), pool_.begin(), pool_.end());
        return true;
    }

    void undo_last(optimaru::OperatorContext<ContainerLoadingProblem>& ctx) override {
        saved_.restore(ctx);
    }

private:
    static void inLoadingOrder(const ContainerLoadingProblem& problem, std::vector<int>& list) {
        std::stable_sort(list.begin(), list.end(),
                         [&problem](int a, int b) { return loadsBefore(problem, a, b); });
    }

    // Three times out of four a container that shares a group with `first`, where there is one;
    // else any other in use.
    int partnerOf(const ContainerLoadingProblem& problem, int first, std::mt19937_64& rng) {
        sharing_.clear();
        if (problem.groupCount > 0 && optimaru::random_index(rng, 4) != 0) {
            inFirst_.assign(static_cast<std::size_t>(problem.groupCount), 0);
            for (int item : problem.containers[static_cast<std::size_t>(first)].items) {
                const int group = problem.groupOf[static_cast<std::size_t>(item)];
                if (group >= 0) inFirst_[static_cast<std::size_t>(group)] = 1;
            }
            for (int c : used_) {
                if (c == first) continue;
                for (int item : problem.containers[static_cast<std::size_t>(c)].items) {
                    const int group = problem.groupOf[static_cast<std::size_t>(item)];
                    if (group >= 0 && inFirst_[static_cast<std::size_t>(group)]) {
                        sharing_.push_back(c);
                        break;
                    }
                }
            }
        }
        if (!sharing_.empty()) return randomOf(sharing_, rng);
        int partner = used_[static_cast<std::size_t>(
                optimaru::random_index(rng, static_cast<int>(used_.size()) - 1))];
        if (partner == first) partner = used_.back();
        return partner;
    }

    PackingCache cache_;
    SavedLists saved_;
    std::vector<int> used_;
    std::vector<int> sharing_;
    std::vector<char> inFirst_;
    std::vector<int> pool_;
    std::vector<double> groupVolume_;  // a sum over many items: double, no int64 overflow
    std::vector<int> spare_;
    std::vector<int> plan_[3];
    std::vector<int> trial_;
};

}  // namespace cl

#endif  // CL_MOVE_CUSTOM_REPACK_PAIR_MOVE_HPP
