#ifndef PDP_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_PAIR_RUIN_HPP
#define PDP_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_PAIR_RUIN_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"
#include "pdp/model/domain.hpp"
#include "pdp/move/custom/request_insertion.hpp"

namespace pdp {

// ---------------------------------------------------------------------------
// PairRuin
// ---------------------------------------------------------------------------
// Ruins whole requests. The built-in ruins pick individual stops, which leaves
// half of a request routed and half in limbo — hard-infeasible states the
// recreate then has to guess its way out of. Selecting both stops of each
// chosen request keeps every kick coupling-clean by construction.
//
// The seed request is random and the rest are its nearest neighbours (by the
// configured driving-time meter), so the kick tears out a spatially coherent
// cluster of requests rather than a scatter — the same rationale as the
// related ruin, lifted to request granularity. The requests of a group
// (Delivery::groupIndex) are ruined together, so the recreate may take the
// whole group to another vehicle.
class PairRuin final : public optimaru::RuinOperator<PdpRoutePlan> {
public:
    explicit PairRuin(std::shared_ptr<const RequestGroups> groups) : groups_(std::move(groups)) {}

    const char* name() const override { return "pairRuin"; }

    std::vector<int> select_ruin_set(optimaru::OperatorContext<PdpRoutePlan>& ctx, int ruinCount,
                                     std::mt19937_64& rng) override {
        const PdpRoutePlan& plan = ctx.editor.solution();
        const int nodeCount = static_cast<int>(plan.nodes.size());
        if (nodeCount == 0) return {};

        std::vector<char> taken(plan.deliveries.size(), 0);
        std::vector<int> ruined;
        ruined.reserve(static_cast<std::size_t>(ruinCount));

        const int seed = static_cast<int>(rng() % static_cast<std::uint64_t>(nodeCount));
        addRequestOf(plan, seed, taken, ruined, ruinCount);

        if (ctx.nearby.enabled()) {
            for (int neighbor : ctx.nearby.of(seed)) {
                if (static_cast<int>(ruined.size()) >= ruinCount) break;
                addRequestOf(plan, neighbor, taken, ruined, ruinCount);
            }
        }
        // Top up randomly when the neighbour list runs out before the budget.
        for (int attempt = 0;
             attempt < 4 * ruinCount && static_cast<int>(ruined.size()) < ruinCount; ++attempt) {
            const int node = static_cast<int>(rng() % static_cast<std::uint64_t>(nodeCount));
            addRequestOf(plan, node, taken, ruined, ruinCount);
        }
        return ruined;
    }

private:
    // Adds both stops of the request owning `node`, and of the requests that
    // travel with it, unless already taken. All go in together or not at all —
    // a partial add would defeat the point, so a group larger than what is
    // left of the budget is passed over (the request moves still take it).
    void addRequestOf(const PdpRoutePlan& plan, int node, std::vector<char>& taken,
                      std::vector<int>& ruined, int ruinCount) const {
        const int unit =
                groups_->leaderOf(plan.nodes[static_cast<std::size_t>(node)].deliveryIndex);
        if (taken[static_cast<std::size_t>(unit)]) return;
        if (static_cast<int>(ruined.size()) + 2 * groups_->sizeOf(unit) > ruinCount) return;
        taken[static_cast<std::size_t>(unit)] = 1;
        for (int d = unit; d >= 0; d = groups_->nextOf(d)) {
            ruined.push_back(plan.deliveries[static_cast<std::size_t>(d)].pickupNodeIndex);
            ruined.push_back(plan.deliveries[static_cast<std::size_t>(d)].dropoffNodeIndex);
        }
    }

    std::shared_ptr<const RequestGroups> groups_;  // which requests travel together
};

}  // namespace pdp

#endif  // PDP_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_PAIR_RUIN_HPP
