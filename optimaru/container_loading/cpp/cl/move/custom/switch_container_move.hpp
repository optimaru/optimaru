#ifndef CL_MOVE_CUSTOM_SWITCH_CONTAINER_MOVE_HPP
#define CL_MOVE_CUSTOM_SWITCH_CONTAINER_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "cl/model/domain.hpp"
#include "cl/score/calculation/packing.hpp"
#include "cl/move/custom/list_edit.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace cl {

// Moves the load of one container into empty containers of another size or cost that cost no more
// (ContainerPricing). Moves of one item do not get there: the first item to go over opens a
// container, which costs more before it can cost less. Two forms, drawn evenly:
//
//   whole  the loading order goes, as it is, to one container with the volume
//          and the weight limit for it. The score judges what finds no place.
//   split  the items go, in their order, into containers opened cheapest
//          first: each into the first opened one that takes it, else into the
//          next cheapest that does. Together they cost no more than the one
//          that is left.
//
// When the drawn form finds nothing, the other is tried, then the next container in use; when none
// works, one random item is relocated.
class SwitchContainerMove final : public optimaru::MoveOperator<ContainerLoadingProblem> {
public:
    static constexpr const char* kSetting = "switch_container";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "move the load of one container into empty containers of another size or cost that "
            "cost no "
            "more, as it is or split over several. Used only when the containers differ.";

    // Null unless two containers differ in size, cost, weight limit or shipping terms.
    template <typename Context>
    static std::unique_ptr<SwitchContainerMove> from(const Context& context) {
        const ContainerLoadingProblem& problem = context.problem;
        for (const Container& container : problem.containers) {
            if (differ(problem, container, problem.containers.front()))
                return std::make_unique<SwitchContainerMove>(problem);
        }
        return nullptr;
    }

    explicit SwitchContainerMove(const ContainerLoadingProblem& problem) { cache_.reset(problem); }

    const char* name() const override { return "switchContainer"; }

    bool apply(optimaru::OperatorContext<ContainerLoadingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        ContainerLoadingProblem& problem = ctx.editor.solution();
        saved_.clear();
        used_.clear();
        empty_.clear();
        for (std::size_t c = 0; c < problem.containers.size(); ++c) {
            (problem.containers[c].items.empty() ? empty_ : used_).push_back(static_cast<int>(c));
        }
        const auto start = static_cast<std::size_t>(
                optimaru::random_index(rng, static_cast<int>(used_.size())));
        for (std::size_t tried = 0; tried < used_.size() && !empty_.empty(); ++tried) {
            const int source = used_[(start + tried) % used_.size()];
            const Container& from = problem.containers[static_cast<std::size_t>(source)];
            const std::int64_t weight = pricedWeight(problem, from.items);
            const double price = problem.containerPrice(source, weight);
            targets_.clear();
            for (int target : empty_) {
                const Container& to = problem.containers[static_cast<std::size_t>(target)];
                if (problem.containerPrice(target, weight) <= price && differ(problem, from, to))
                    targets_.push_back(target);
            }
            if (targets_.empty()) continue;
            const bool wholeFirst = optimaru::random_bool(rng, 0.5);
            const bool moved = wholeFirst ? (whole(ctx, rng, source) || split(ctx, rng, source))
                                          : (split(ctx, rng, source) || whole(ctx, rng, source));
            if (!moved) continue;
            const std::vector<int>& list = saved_.first();
            entities.insert(entities.end(), list.begin(), list.end());
            return true;
        }
        return relocateOneItem(ctx, rng, entities, saved_);
    }

    void undo_last(optimaru::OperatorContext<ContainerLoadingProblem>& ctx) override {
        saved_.restore(ctx);
    }

private:
    // The tare counts only with shipping prices, where it changes what they bill.
    static bool differ(const ContainerLoadingProblem& problem, const Container& a,
                       const Container& b) {
        return a.length != b.length || a.width != b.width || a.height != b.height ||
               a.cost != b.cost || a.maxWeight != b.maxWeight || a.dimDivisor != b.dimDivisor ||
               a.zone != b.zone || (problem.pricesShipping() && a.tareWeight != b.tareWeight);
    }

    // The weight a list is priced at: all its items, placed or not. shippingCost bills only the
    // placed ones, so this may be a little high. 0 without shipping prices.
    static std::int64_t pricedWeight(const ContainerLoadingProblem& problem,
                                     const std::vector<int>& list) {
        if (!problem.pricesShipping()) return 0;
        std::int64_t weight = 0;
        for (int item : list) weight += problem.items[static_cast<std::size_t>(item)].weight;
        return weight;
    }

    bool whole(optimaru::OperatorContext<ContainerLoadingProblem>& ctx, std::mt19937_64& rng,
               int source) {
        ContainerLoadingProblem& problem = ctx.editor.solution();
        const std::vector<int> list = problem.containers[static_cast<std::size_t>(source)].items;
        double volume = 0.0;  // unplaced items included, so in double (no int64 overflow)
        std::int64_t weight = 0;
        for (int item : list) {
            volume += static_cast<double>(problem.items[static_cast<std::size_t>(item)].volume());
            weight += problem.items[static_cast<std::size_t>(item)].weight;
        }
        fitting_.clear();
        for (int target : targets_) {
            const Container& to = problem.containers[static_cast<std::size_t>(target)];
            if (static_cast<double>(to.volume()) < volume ||
                (to.maxWeight && weight > *to.maxWeight))
                continue;
            fitting_.push_back(target);
        }
        if (fitting_.empty()) return false;
        const int target = randomOf(fitting_, rng);
        saved_.replace(ctx, source, {});
        saved_.replace(ctx, target, list);
        return true;
    }

    // The items, in their order, into targets_ opened cheapest first.
    bool split(optimaru::OperatorContext<ContainerLoadingProblem>& ctx, std::mt19937_64& rng,
               int source) {
        ContainerLoadingProblem& problem = ctx.editor.solution();
        const Container& from = problem.containers[static_cast<std::size_t>(source)];
        const std::vector<int> list = from.items;
        const double fromPrice = problem.containerPrice(source, pricedWeight(problem, list));
        optimaru::random_shuffle(targets_.begin(), targets_.end(), rng);
        std::stable_sort(targets_.begin(), targets_.end(), [&problem](int a, int b) {
            return problem.containerPrice(a, 0) < problem.containerPrice(b, 0);
        });
        opened_.clear();
        std::size_t next = 0;  // the first of targets_ not opened or passed over yet
        double openedCost = 0.0;
        for (int item : list) {
            const Item& box = problem.items[static_cast<std::size_t>(item)];
            bool placed = false;
            for (Opened& open : opened_) {
                const Container& to = problem.containers[static_cast<std::size_t>(open.container)];
                if (to.maxWeight && open.weight + box.weight > *to.maxWeight) continue;
                // With shipping prices a heavier load may cost more. Without them the price is left
                // as it is: subtracting and adding it again would round.
                const double grown =
                        problem.pricesShipping()
                                ? openedCost - problem.containerPrice(open.container, open.weight) +
                                          problem.containerPrice(open.container,
                                                                 open.weight + box.weight)
                                : openedCost;
                if (grown > fromPrice) continue;
                trial_ = open.list;
                trial_.push_back(item);
                if (cache_.packing(problem, open.container, trial_).unplaced() > 0) continue;
                open.list.swap(trial_);
                open.weight += box.weight;
                openedCost = grown;
                placed = true;
                break;
            }
            // `next` moves on past a container that is opened here too, so none is opened twice.
            for (; !placed && next < targets_.size(); ++next) {
                const int target = targets_[next];
                const Container& to = problem.containers[static_cast<std::size_t>(target)];
                const double price = problem.containerPrice(target, box.weight);
                if (openedCost + price > fromPrice) return false;  // dearer than what is left
                if (to.maxWeight && box.weight > *to.maxWeight) continue;
                trial_.assign(1, item);
                if (cache_.packing(problem, target, trial_).unplaced() > 0) continue;
                opened_.push_back({target, box.weight, trial_});
                openedCost += price;
                placed = true;
            }
            if (!placed) return false;
        }
        saved_.replace(ctx, source, {});
        for (const Opened& open : opened_) saved_.replace(ctx, open.container, open.list);
        return true;
    }

    struct Opened {
        int container;
        std::int64_t weight;
        std::vector<int> list;
    };

    PackingCache cache_;
    SavedLists saved_;
    std::vector<int> used_;
    std::vector<int> empty_;
    std::vector<int> targets_;
    std::vector<int> fitting_;
    std::vector<int> trial_;
    std::vector<Opened> opened_;
};

}  // namespace cl

#endif  // CL_MOVE_CUSTOM_SWITCH_CONTAINER_MOVE_HPP
