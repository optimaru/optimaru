#ifndef PDP_MOVE_CUSTOM_PAIR_EXCHANGE_MOVE_HPP
#define PDP_MOVE_CUSTOM_PAIR_EXCHANGE_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/utils/random.hpp"
#include "pdp/model/domain.hpp"
#include "pdp/move/custom/pair_intact.hpp"
#include "pdp/move/custom/request_insertion.hpp"

namespace pdp {

// Swaps two whole requests between two routes, pickup before dropoff on both.
class PairExchangeMove final : public optimaru::MoveOperator<PdpRoutePlan> {
    using Descriptor = optimaru::SolutionTraits<PdpRoutePlan>;

public:
    static constexpr const char* kSetting = "pair_exchange";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "Swap two whole requests of different routes. Only with at least "
            "pair_exchange_min_nodes stops.";

    template <typename Context>
    static std::unique_ptr<PairExchangeMove> from(const Context& context) {
        if (static_cast<int>(context.plan.nodes.size()) < context.config.pair_exchange_min_nodes)
            return nullptr;
        return std::make_unique<PairExchangeMove>(context.groups);
    }

    explicit PairExchangeMove(std::shared_ptr<const RequestGroups> groups)
        : groups_(std::move(groups)) {}

    const char* name() const override { return "pairExchange"; }

    bool apply(optimaru::OperatorContext<PdpRoutePlan>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        PdpRoutePlan& plan = ctx.editor.solution();
        if (plan.deliveries.size() < 2) return false;
        const int pool = Descriptor::unassigned_list(plan);
        for (int attempt = 0; attempt < 12; ++attempt) {
            const int a = static_cast<int>(rng() % plan.deliveries.size());
            const int b = static_cast<int>(rng() % plan.deliveries.size());
            if (a == b) continue;
            const Delivery& da = plan.deliveries[static_cast<std::size_t>(a)];
            const Delivery& db = plan.deliveries[static_cast<std::size_t>(b)];
            // A group changes vehicle as one, in the request moves.
            if (groups_->peersOf(a) > 0 || groups_->peersOf(b) > 0) continue;
            const int listA = ctx.element_list[da.pickupNodeIndex];
            const int listB = ctx.element_list[db.pickupNodeIndex];
            if (listA < 0 || listB < 0 || listA == listB || listA == pool || listB == pool ||
                !pairIntact(plan, ctx, da) || !pairIntact(plan, ctx, db))
                continue;

            saved_.clear();
            saved_.emplace_back(listA, Descriptor::list_of(plan, listA));
            saved_.emplace_back(listB, Descriptor::list_of(plan, listB));
            const int pickupPosA = ctx.element_position[da.pickupNodeIndex];
            const int dropoffPosA = ctx.element_position[da.dropoffNodeIndex];
            const int pickupPosB = ctx.element_position[db.pickupNodeIndex];
            const int dropoffPosB = ctx.element_position[db.dropoffNodeIndex];

            erasePair(ctx, plan, listA, da);
            erasePair(ctx, plan, listB, db);
            insertPair(ctx, plan, listA, db, pickupPosA, dropoffPosA);
            insertPair(ctx, plan, listB, da, pickupPosB, dropoffPosB);
            entities.insert(entities.end(), {da.pickupNodeIndex, da.dropoffNodeIndex,
                                             db.pickupNodeIndex, db.dropoffNodeIndex});
            return true;
        }
        return false;
    }

    void undo_last(optimaru::OperatorContext<PdpRoutePlan>& ctx) override {
        PdpRoutePlan& plan = ctx.editor.solution();
        for (const auto& [list, contents] : saved_) {
            ctx.editor.begin_list_edit(list);
            Descriptor::list_of(plan, list) = contents;
            ctx.editor.end_list_edit(list);
        }
        saved_.clear();
    }

private:
    static void erasePair(optimaru::OperatorContext<PdpRoutePlan>& ctx, PdpRoutePlan& plan,
                          int list, const Delivery& delivery) {
        ctx.editor.begin_list_edit(list);
        auto& route = Descriptor::list_of(plan, list);
        route.erase(std::remove(route.begin(), route.end(), delivery.pickupNodeIndex), route.end());
        route.erase(std::remove(route.begin(), route.end(), delivery.dropoffNodeIndex),
                    route.end());
        ctx.editor.end_list_edit(list);
    }

    static void insertPair(optimaru::OperatorContext<PdpRoutePlan>& ctx, PdpRoutePlan& plan,
                           int list, const Delivery& delivery, int pickupPosition,
                           int dropoffPosition) {
        auto& route = Descriptor::list_of(plan, list);
        const int p = std::clamp(pickupPosition, 0, static_cast<int>(route.size()));
        // About where the replaced dropoff was, and always after the new pickup, whose insertion
        // shifts it.
        const int d = std::clamp(dropoffPosition, p + 1, static_cast<int>(route.size()) + 1);
        ctx.editor.begin_list_edit(list);
        route.insert(route.begin() + p, delivery.pickupNodeIndex);
        route.insert(route.begin() + d, delivery.dropoffNodeIndex);
        ctx.editor.end_list_edit(list);
    }

    std::vector<std::pair<int, std::vector<int>>> saved_;
    std::shared_ptr<const RequestGroups> groups_;  // which requests travel together
};

}  // namespace pdp

#endif  // PDP_MOVE_CUSTOM_PAIR_EXCHANGE_MOVE_HPP
