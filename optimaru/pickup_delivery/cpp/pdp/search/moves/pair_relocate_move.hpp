#ifndef PDP_SEARCH_MOVES_PAIR_RELOCATE_MOVE_HPP
#define PDP_SEARCH_MOVES_PAIR_RELOCATE_MOVE_HPP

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
#include "pdp/search/moves/pair_intact.hpp"
#include "pdp/search/moves/request_insertion.hpp"

namespace pdp {

// ---------------------------------------------------------------------------
// PairRelocateMove
// ---------------------------------------------------------------------------
// Moves one whole request. Three tiers, in the order they matter:
//
//  1. Repair — pick a request whose pair is currently broken (split across
//     vehicles, or dropoff before pickup, or only half routed) and re-lay it
//     as a proper pair. This is what lets the search recover from the
//     element-granular built-in moves and from an LNS kick: the engine's
//     recreate places stops one at a time and has no notion of a pair, so
//     after every kick some requests come back broken.
//  2. Assignment — move a whole request to or from the unassigned pool. The
//     medium level (maximizeRequestsAssigned) is otherwise unreachable, since
//     moving a single stop into the pool only ever creates a half-assigned
//     request, which is hard-infeasible and always rejected.
//  3. Relocate — the ordinary move: take an arbitrary request and re-insert
//     it into a random vehicle at random positions with the pickup first.
//
// A relocate takes its positions from nearby stops rather than from a scan of
// every slot pair: placing a request at its cheapest slot is what the request
// moves (pdp/search/moves/request_moves.hpp) do. This move is here for the first two tiers.
//
// It moves one request, so a request of a group (Delivery::groupIndex) only
// goes where another request of its group rides: it leaves the pool to join
// them, never to ride alone, and it is dropped only when none of them rides.
// Taking a whole group to another vehicle, or in from the pool, is the request
// moves' work.
class PairRelocateMove final : public optimaru::MoveOperator<PdpRoutePlan> {
    using Descriptor = optimaru::SolutionTraits<PdpRoutePlan>;

public:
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

        // Tier 1: prefer a broken request when there is one.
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
        // Whether the request travels with others, the vehicle one of them
        // rides, and the one vehicle the request may ride.
        const bool grouped = groups_->peersOf(deliveryIndex) > 0;
        const int riding = grouped ? vehicleOfPeer(plan, ctx, deliveryIndex) : -1;
        const int required = groups_->vehicleOf(deliveryIndex);
        const int bound = required >= 0 ? required : riding;

        // Tier 2 vs 3: where does the request go?
        //
        // The target is chosen through an ANCHOR — a stop already routed near
        // the pickup — rather than uniformly at random, mirroring the engine's
        // nearby-biased relocate. Dropping a request next to a spatial
        // neighbour is the only version of this move with a real chance of
        // being accepted; a uniformly random vehicle and position is rejected
        // almost every time and just burns the step budget. Anchors are
        // resolved to positions AFTER the detach below, because the engine's
        // element index goes stale the moment a custom operator mutates a list.
        int target = -1;
        int pickupAnchor = -1;
        int dropoffAnchor = -1;
        int greedyPickupPos = -1;
        int greedyDropoffPos = -1;
        const bool currentlyPooled =
                ctx.element_list[pickup] == pool && ctx.element_list[dropoff] == pool;

        if (currentlyPooled) {
            // Assignment is the lexicographically important move. Random
            // insertion misses almost every feasible pickup/dropoff slot on
            // large PDPTW routes, so scan the pair slots and take the least
            // added travel among capacity/time-window-feasible candidates.
            // The first request of a group to leave the pool would ride
            // alone, a required vehicle or not: the request moves route the
            // group whole.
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
            // Not a request whose group rides on; one that rides alone while
            // the rest of its group waits may join them.
            target = pool;  // drop the request
        } else {
            // A bound request only moves along its own route, which is also
            // where a repair has to put it back.
            if (ctx.nearby.enabled()) {
                pickupAnchor = bound >= 0 ? routedNeighborIn(ctx, plan, pickup, bound, rng)
                                          : routedNeighbor(ctx, plan, pickup, pool, rng);
                if (pickupAnchor >= 0) {
                    target = ctx.element_list[pickupAnchor];
                    // A neighbour of the dropoff sitting in the SAME route is
                    // the natural place for the second stop.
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

        // Save every list we are about to touch, for the undo.
        saved_.clear();
        save(plan, ctx.element_list[pickup]);
        save(plan, ctx.element_list[dropoff]);
        save(plan, target);

        // Detach both stops, then re-insert them together.
        removeNode(ctx, plan, pickup);
        removeNode(ctx, plan, dropoff);

        const std::vector<int>& targetList = Descriptor::list_of(plan, target);
        const int targetSize = static_cast<int>(targetList.size());
        if (target == pool) {
            // Order is meaningless in the pool; append both.
            ctx.editor.begin_list_edit(target);
            Descriptor::insert_element(plan, target, targetSize, pickup);
            Descriptor::insert_element(plan, target, targetSize + 1, dropoff);
            ctx.editor.end_list_edit(target);
        } else {
            // Positions are resolved against the post-detach list, so the
            // anchors are located by value rather than by their stale index.
            int pickupPos = greedyPickupPos >= 0 ? greedyPickupPos
                                                 : positionAfter(targetList, pickupAnchor);
            // Pinned stops stay in front: a slot among them is no slot at all.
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
            // The dropoff must land strictly after the pickup for the pair to
            // be legal; an anchor that would put it earlier is discarded.
            if (dropoffPos <= pickupPos) {
                dropoffPos = pickupPos + 1 +
                             static_cast<int>(rng() % static_cast<std::uint64_t>(targetSize -
                                                                                 pickupPos + 1));
            } else if (greedyDropoffPos < 0) {
                // +1 because inserting the pickup first shifts everything
                // at or after pickupPos one place to the right.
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
    // A random nearby stop of `node` that is currently on some vehicle.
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

    // The same, restricted to one route.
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

    // Where `anchor` currently sits in `list`, plus one — i.e. the slot right
    // after it. -1 when there is no anchor or it is no longer in the list.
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

    // Removes a node from whichever list holds it, through the editor so the
    // calculator sees the change.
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

    // The vehicle the other requests of the request's group ride, or -1 when
    // none of them is routed: the vehicle of a pinned one (it stays there),
    // else the one that carries most of them, which is where requestGroupCost
    // wants the request. On a tie the request's own vehicle wins, then the
    // first found.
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
    PlanTimelines timelines_;                      // for routing a request that waits in the pool
    std::vector<std::pair<int, int>> peersOn_;     // scratch: (vehicle, peers riding it)
    std::shared_ptr<const RequestGroups> groups_;  // which requests travel together
};

}  // namespace pdp

#endif  // PDP_SEARCH_MOVES_PAIR_RELOCATE_MOVE_HPP
