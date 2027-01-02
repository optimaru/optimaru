#ifndef PDP_MOVE_CUSTOM_PAIR_RELOCATE_MOVE_HPP
#define PDP_MOVE_CUSTOM_PAIR_RELOCATE_MOVE_HPP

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

// Moves one whole request, in one of three ways:
//
//  1. Repair: take a broken request (split over vehicles, dropoff before pickup, or half routed)
//     and place both stops together again. The engine's moves and its recreate place one stop at a
//     time and leave such requests behind.
//  2. Assign: unassign a request, or route an unassigned one.
//  3. Relocate: place any request next to nearby stops, pickup first. The cheapest slot is the
//     business of the request moves (request_moves.hpp).
//
// A request of a group (Delivery::groupIndex) only joins the vehicle that already has others of its
// group, and is unassigned only when none of them is routed. The request moves move whole groups.
class PairRelocateMove final : public optimaru::MoveOperator<PdpRoutePlan> {
    using Descriptor = optimaru::SolutionTraits<PdpRoutePlan>;

public:
    static constexpr const char* kSetting = "pair";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "Move a whole request: repair one whose stops are apart or in the wrong order, "
            "unassign "
            "one or route an unassigned one, or place one next to nearby stops. "
            "pair_repair_probability and pair_assignment_probability are the shares of the first "
            "two.";

    template <typename Context>
    static std::unique_ptr<PairRelocateMove> from(const Context& context) {
        return std::make_unique<PairRelocateMove>(context.config.pair_repair_probability,
                                                  context.config.pair_assignment_probability,
                                                  context.groups);
    }

    PairRelocateMove(double repairProbability, double assignmentProbability,
                     std::shared_ptr<const RequestGroups> groups)
        : repairProbability_(repairProbability),
          assignmentProbability_(assignmentProbability),
          groups_(std::move(groups)) {}

    const char* name() const override { return "pairRelocate"; }

    bool apply(optimaru::OperatorContext<PdpRoutePlan>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        PdpRoutePlan& plan = ctx.editor.solution();
        const int deliveryCount = static_cast<int>(plan.deliveries.size());
        const int vehicleCount = static_cast<int>(plan.vehicles.size());
        if (deliveryCount == 0 || vehicleCount == 0) return false;
        const int pool = Descriptor::unassigned_list(plan);

        // Prefer a broken request when there is one.
        int deliveryIndex = -1;
        if (optimaru::random_unit(rng) < repairProbability_) {
            for (int attempt = 0; attempt < 8; ++attempt) {
                const int candidate =
                        static_cast<int>(rng() % static_cast<std::uint64_t>(deliveryCount));
                if (!pairIntact(plan, ctx, plan.deliveries[static_cast<std::size_t>(candidate)])) {
                    deliveryIndex = candidate;
                    break;
                }
            }
        }
        if (deliveryIndex < 0) {
            deliveryIndex = static_cast<int>(rng() % static_cast<std::uint64_t>(deliveryCount));
        }

        const Delivery& delivery = plan.deliveries[static_cast<std::size_t>(deliveryIndex)];
        const int pickup = delivery.pickupNodeIndex;
        const int dropoff = delivery.dropoffNodeIndex;
        // Whether the request has others in its group, the vehicle they are on, and the one vehicle
        // the request may ride.
        const bool grouped = groups_->peersOf(deliveryIndex) > 0;
        const int riding = grouped ? vehicleOfPeer(plan, ctx, deliveryIndex) : -1;
        const int required = groups_->vehicleOf(deliveryIndex);
        const int bound = required >= 0 ? required : riding;

        // The target route is that of an anchor, a routed stop near the pickup: a random vehicle
        // and position is almost always rejected. Anchors become positions only after the stops are
        // taken out, because the element index is stale once a list has changed.
        int target = -1;
        int pickupAnchor = -1;
        int dropoffAnchor = -1;
        int greedyPickupPos = -1;
        int greedyDropoffPos = -1;
        const bool currentlyPooled =
                ctx.element_list[pickup] == pool && ctx.element_list[dropoff] == pool;

        if (currentlyPooled) {
            // Random slots almost never fit on long routes, so routing an unassigned request scans
            // the slot pairs and takes the least added driving among those within the capacity and
            // the time windows. The first request of a group is left to the request moves, which
            // route the group whole.
            if (grouped && riding < 0) return false;
            timelines_.rebuild(plan);
            Blinker every;
            RequestInsertion insertion;
            if (bound >= 0) {
                timelines_.of(bound).improve(plan, delivery, every, insertion);
            } else {
                insertion = timelines_.best(plan, delivery, every);
            }
            if (!insertion.found()) return false;
            target = insertion.vehicle;
            greedyPickupPos = insertion.pickupPosition;
            greedyDropoffPos = insertion.dropoffPosition;
        } else if (optimaru::random_unit(rng) < assignmentProbability_ &&
                   (!grouped || riding < 0)) {
            // Unassign it, unless others of its group are routed.
            target = pool;  // drop the request
        } else {
            // A bound request only moves along its own route, and a repair puts it back there.
            if (ctx.nearby.enabled()) {
                pickupAnchor = bound >= 0 ? routedNeighborIn(ctx, plan, pickup, bound, rng)
                                          : routedNeighbor(ctx, plan, pickup, pool, rng);
                if (pickupAnchor >= 0) {
                    target = ctx.element_list[pickupAnchor];
                    // A neighbor of the dropoff on the same route is a likely place for the second
                    // stop.
                    const int candidate = routedNeighborIn(ctx, plan, dropoff, target, rng);
                    dropoffAnchor = candidate;
                }
            }
            if (target < 0) {
                target = bound >= 0 ? bound
                                    : static_cast<int>(rng() %
                                                       static_cast<std::uint64_t>(vehicleCount));
            }
        }

        // For the undo.
        saved_.clear();
        save(plan, ctx.element_list[pickup]);
        save(plan, ctx.element_list[dropoff]);
        save(plan, target);

        removeNode(ctx, plan, pickup);
        removeNode(ctx, plan, dropoff);

        const std::vector<int>& targetList = Descriptor::list_of(plan, target);
        const int targetSize = static_cast<int>(targetList.size());
        if (target == pool) {
            // The order in the unassigned list does not matter.
            ctx.editor.begin_list_edit(target);
            Descriptor::insert_element(plan, target, targetSize, pickup);
            Descriptor::insert_element(plan, target, targetSize + 1, dropoff);
            ctx.editor.end_list_edit(target);
        } else {
            // Anchors are found by value: their old positions are stale now.
            int pickupPos = greedyPickupPos >= 0 ? greedyPickupPos
                                                 : positionAfter(targetList, pickupAnchor);
            // Never before a pinned stop.
            const int firstFree =
                    std::min(static_cast<int>(plan.vehicles[static_cast<std::size_t>(target)]
                                                      .pinnedNodeIndices.size()),
                             targetSize);
            if (pickupPos < 0 || pickupPos < firstFree) {
                pickupPos = firstFree +
                            static_cast<int>(
                                    rng() % static_cast<std::uint64_t>(targetSize - firstFree + 1));
            }
            int dropoffPos = greedyDropoffPos >= 0 ? greedyDropoffPos
                                                   : positionAfter(targetList, dropoffAnchor);
            // An anchor that would put the dropoff before the pickup is dropped.
            if (dropoffPos <= pickupPos) {
                dropoffPos = pickupPos + 1 +
                             static_cast<int>(rng() % static_cast<std::uint64_t>(targetSize -
                                                                                 pickupPos + 1));
            } else if (greedyDropoffPos < 0) {
                // Inserting the pickup shifts everything from pickupPos on by one.
                ++dropoffPos;
            }
            ctx.editor.begin_list_edit(target);
            Descriptor::insert_element(plan, target, pickupPos, pickup);
            Descriptor::insert_element(plan, target, dropoffPos, dropoff);
            ctx.editor.end_list_edit(target);
        }

        entities.push_back(pickup);
        entities.push_back(dropoff);
        return true;
    }

    void undo_last(optimaru::OperatorContext<PdpRoutePlan>& ctx) override {
        PdpRoutePlan& plan = ctx.editor.solution();
        for (const auto& [listIndex, contents] : saved_) {
            ctx.editor.begin_list_edit(listIndex);
            Descriptor::list_of(plan, listIndex) = contents;
            ctx.editor.end_list_edit(listIndex);
        }
        saved_.clear();
    }

private:
    // A random routed stop near `node`.
    static int routedNeighbor(const optimaru::OperatorContext<PdpRoutePlan>& ctx,
                              const PdpRoutePlan& plan, int node, int pool, std::mt19937_64& rng) {
        const std::vector<int>& neighbors = ctx.nearby.of(node);
        if (neighbors.empty()) return -1;
        const auto start = rng() % static_cast<std::uint64_t>(neighbors.size());
        for (std::size_t i = 0; i < neighbors.size(); ++i) {
            const int candidate = neighbors[(start + i) % neighbors.size()];
            const int list = ctx.element_list[candidate];
            if (list < 0 || list == pool) continue;
            if (candidate == node || candidate == plan.partnerOf(node))
                continue;  // the pair itself is about to be detached
            return candidate;
        }
        return -1;
    }

    // The same, on one route only.
    static int routedNeighborIn(const optimaru::OperatorContext<PdpRoutePlan>& ctx,
                                const PdpRoutePlan& plan, int node, int list,
                                std::mt19937_64& rng) {
        const std::vector<int>& neighbors = ctx.nearby.of(node);
        if (neighbors.empty()) return -1;
        const auto start = rng() % static_cast<std::uint64_t>(neighbors.size());
        for (std::size_t i = 0; i < neighbors.size(); ++i) {
            const int candidate = neighbors[(start + i) % neighbors.size()];
            if (ctx.element_list[candidate] != list) continue;
            if (candidate == node || candidate == plan.partnerOf(node)) continue;
            return candidate;
        }
        return -1;
    }

    // The slot right after `anchor` in `list`; -1 without an anchor or when it is not in the list.
    static int positionAfter(const std::vector<int>& list, int anchor) {
        if (anchor < 0) return -1;
        const auto at = std::find(list.begin(), list.end(), anchor);
        if (at == list.end()) return -1;
        return static_cast<int>(at - list.begin()) + 1;
    }

    void save(const PdpRoutePlan& plan, int listIndex) {
        for (const auto& entry : saved_) {
            if (entry.first == listIndex) return;  // already saved
        }
        saved_.emplace_back(listIndex, Descriptor::list_of(plan, listIndex));
    }

    // Takes a stop out of its list through the editor, so that the calculator sees the change.
    static void removeNode(optimaru::OperatorContext<PdpRoutePlan>& ctx, PdpRoutePlan& plan,
                           int node) {
        const int listIndex = ctx.element_list[node];
        if (listIndex < 0) return;
        std::vector<int>& list = Descriptor::list_of(plan, listIndex);
        const auto at = std::find(list.begin(), list.end(), node);
        if (at == list.end()) return;  // already removed (pickup and dropoff share a list)
        ctx.editor.begin_list_edit(listIndex);
        list.erase(at);
        ctx.editor.end_list_edit(listIndex);
    }

    // The vehicle of the rest of the request's group, -1 when none of it is routed: the vehicle of
    // a pinned one, else the one with most of them (what requestGroupCost counts from). On a tie
    // the request's own vehicle wins, then the first found.
    int vehicleOfPeer(const PdpRoutePlan& plan, const optimaru::OperatorContext<PdpRoutePlan>& ctx,
                      int deliveryIndex) {
        if (!groups_->pinned(deliveryIndex) && groups_->groupPinnedOn(deliveryIndex) >= 0) {
            return groups_->groupPinnedOn(deliveryIndex);
        }
        const int pool = Descriptor::unassigned_list(plan);
        const int own = ctx.element_list[plan.deliveries[static_cast<std::size_t>(deliveryIndex)]
                                                 .pickupNodeIndex];
        peersOn_.clear();
        for (int d = groups_->leaderOf(deliveryIndex); d >= 0; d = groups_->nextOf(d)) {
            if (d == deliveryIndex) continue;
            const int list =
                    ctx.element_list[plan.deliveries[static_cast<std::size_t>(d)].pickupNodeIndex];
            if (list < 0 || list == pool) continue;
            const auto at = std::find_if(peersOn_.begin(), peersOn_.end(),
                                         [list](const auto& entry) { return entry.first == list; });
            if (at == peersOn_.end()) {
                peersOn_.emplace_back(list, 1);
            } else {
                ++at->second;
            }
        }
        int vehicle = -1;
        int most = 0;
        for (const auto& [list, peers] : peersOn_) {
            if (peers > most || (peers == most && list == own)) {
                most = peers;
                vehicle = list;
            }
        }
        return vehicle;
    }

    double repairProbability_;
    double assignmentProbability_;
    std::vector<std::pair<int, std::vector<int>>> saved_;
    PlanTimelines timelines_;                      // for routing an unassigned request
    std::vector<std::pair<int, int>> peersOn_;     // scratch: (vehicle, peers riding it)
    std::shared_ptr<const RequestGroups> groups_;  // which requests travel together
};

}  // namespace pdp

#endif  // PDP_MOVE_CUSTOM_PAIR_RELOCATE_MOVE_HPP
