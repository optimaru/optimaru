#include "pdp/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "pdp/constraints.hpp"
#include "pdp/score/calculation/incremental_calculator.hpp"
#include "pdp/move/custom/request_insertion.hpp"
#include "pdp/move/custom/request_moves.hpp"
#include "pdp/move/custom/pair_relocate_move.hpp"
#include "pdp/move/custom/pair_exchange_move.hpp"
#include "pdp/move/strategies/ruin_recreate/ruin/pair_ruin.hpp"
#include "pdp/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/extending.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("pdp/ext/moves.hpp")
#include "pdp/ext/moves.hpp"
#endif

namespace pdp {

namespace {

// Places the requests no route holds yet. Routes already in the plan are the
// starting point of the solve and stay as they are. The requests of a group go
// in together, on one vehicle: the one the group is bound to or already rides,
// else the one that takes all of them for the least driving.
void constructPairs(PdpRoutePlan& plan, bool decreasing, const RequestGroups& groups) {
    std::vector<int> routedOn(plan.nodes.size(), -1);
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        for (int nodeIndex : plan.vehicles[v].nodeIndices)
            routedOn[static_cast<std::size_t>(nodeIndex)] = static_cast<int>(v);
    }
    plan.unassignedNodeIndices.clear();

    std::vector<int> order;
    order.reserve(plan.deliveries.size());
    for (std::size_t i = 0; i < plan.deliveries.size(); ++i) {
        const std::size_t pickup = static_cast<std::size_t>(plan.deliveries[i].pickupNodeIndex);
        if (routedOn[pickup] < 0) order.push_back(static_cast<int>(i));
    }
    if (decreasing) {
        std::stable_sort(order.begin(), order.end(), [&plan](int a, int b) {
            const Delivery& left = plan.deliveries[a];
            const Delivery& right = plan.deliveries[b];
            const Node& lp = plan.nodes[left.pickupNodeIndex];
            const Node& rp = plan.nodes[right.pickupNodeIndex];
            const Seconds lw = lp.maxEndTime - lp.minStartTime;
            const Seconds rw = rp.maxEndTime - rp.minStartTime;
            if (lw != rw) return lw < rw;
            return left.demand > right.demand;
        });
    }
    // The vehicle each unit has to go to, by leader: the one it is bound to,
    // else the one that already carries most of its requests (the first such
    // when they start on several), else -1.
    std::vector<int> boundOf(plan.deliveries.size(), -1);
    std::vector<std::pair<int, int>> riding;  // (vehicle, requests of the unit on it)
    for (int deliveryIndex : order) {
        const int leader = groups.leaderOf(deliveryIndex);
        int& bound = boundOf[static_cast<std::size_t>(leader)];
        bound = groups.vehicleOf(leader);
        if (bound >= 0 || groups.sizeOf(leader) == 1) continue;
        riding.clear();
        for (int d = leader; d >= 0; d = groups.nextOf(d)) {
            const int on = routedOn[static_cast<std::size_t>(
                    plan.deliveries[static_cast<std::size_t>(d)].pickupNodeIndex)];
            if (on < 0) continue;
            const auto at = std::find_if(riding.begin(), riding.end(),
                                         [on](const auto& entry) { return entry.first == on; });
            if (at == riding.end()) {
                riding.emplace_back(on, 1);
            } else {
                ++at->second;
            }
        }
        int most = 0;
        for (const auto& [vehicle, requests] : riding) {
            if (requests > most) {
                most = requests;
                bound = vehicle;
            }
        }
    }
    // A bound request has one vehicle to go to, so it goes first: a free
    // request placed before it could take the only slot that fits. A group
    // needs one vehicle with room for all of its requests, so it goes before
    // the requests that travel alone.
    const auto rank = [&groups, &boundOf](int deliveryIndex) {
        const int leader = groups.leaderOf(deliveryIndex);
        if (boundOf[static_cast<std::size_t>(leader)] >= 0) return 0;
        return groups.sizeOf(leader) > 1 ? 1 : 2;
    };
    std::stable_sort(order.begin(), order.end(),
                     [&rank](int a, int b) { return rank(a) < rank(b); });

    PlanTimelines timelines;
    timelines.rebuild(plan);
    Blinker every;
    UnitPlanner planner;
    std::vector<char> done(plan.deliveries.size(), 0);  // by unit leader
    std::vector<int> waiting;
    std::vector<int> candidates;
    std::vector<UnitStep> steps;
    std::vector<UnitStep> trial;
    for (int deliveryIndex : order) {
        const int leader = groups.leaderOf(deliveryIndex);
        if (done[static_cast<std::size_t>(leader)]) continue;  // went in with its group
        done[static_cast<std::size_t>(leader)] = 1;

        // The requests of the unit still to place.
        waiting.clear();
        const int bound = boundOf[static_cast<std::size_t>(leader)];
        for (int d = leader; d >= 0; d = groups.nextOf(d)) {
            if (routedOn[static_cast<std::size_t>(
                        plan.deliveries[static_cast<std::size_t>(d)].pickupNodeIndex)] < 0) {
                waiting.push_back(d);
            }
        }

        timelines.candidateVehicles(plan, bound, candidates);
        steps.clear();
        Seconds least = std::numeric_limits<Seconds>::max();
        for (int v : candidates) {
            trial.clear();
            Seconds added = 0;
            if (planner.plan(plan, timelines.of(v),
                             plan.vehicles[static_cast<std::size_t>(v)].nodeIndices, waiting, every,
                             trial, added) &&
                added < least) {
                least = added;
                steps.swap(trial);
            }
        }
        if (steps.empty()) {
            for (int d : waiting) {
                const Delivery& delivery = plan.deliveries[static_cast<std::size_t>(d)];
                plan.unassignedNodeIndices.push_back(delivery.pickupNodeIndex);
                plan.unassignedNodeIndices.push_back(delivery.dropoffNodeIndex);
            }
            continue;
        }
        const int vehicle = steps.front().slot.vehicle;
        std::vector<int>& route = plan.vehicles[static_cast<std::size_t>(vehicle)].nodeIndices;
        for (const UnitStep& step : steps) {
            const Delivery& delivery = plan.deliveries[static_cast<std::size_t>(step.delivery)];
            route.insert(route.begin() + step.slot.pickupPosition, delivery.pickupNodeIndex);
            route.insert(route.begin() + step.slot.dropoffPosition, delivery.dropoffNodeIndex);
        }
        timelines.rebuildRoute(plan, vehicle, route);
    }
}

}  // namespace

namespace {

// A required vehicle is a raw position in plan.vehicles, and the pair move uses
// it as a list index, so a bad one has to stop here.
void checkRequiredVehicles(const PdpRoutePlan& plan) {
    const int vehicleCount = static_cast<int>(plan.vehicles.size());
    for (const Delivery& delivery : plan.deliveries) {
        if (delivery.requiredVehicleIndex < -1 || delivery.requiredVehicleIndex >= vehicleCount) {
            throw std::invalid_argument("request " + delivery.id + ": requiredVehicleIndex " +
                                        std::to_string(delivery.requiredVehicleIndex) +
                                        " is out of range -1.." + std::to_string(vehicleCount - 1));
        }
    }
}

}  // namespace

void checkIndices(const PdpRoutePlan& plan) {
    const std::size_t locations = plan.locations.size();
    const std::size_t profiles = plan.durationMatrices.size();
    if (profiles == 0 || plan.distanceMatrices.size() != profiles) {
        throw std::invalid_argument(
                "the plan needs one duration matrix and one distance matrix per profile (" +
                std::to_string(profiles) + " and " + std::to_string(plan.distanceMatrices.size()) +
                " given)");
    }
    const auto checkSquare = [locations](const Matrix& matrix, const char* what) {
        bool square = matrix.size() == locations;
        for (const auto& row : matrix) square = square && row.size() == locations;
        if (!square) {
            throw std::invalid_argument(std::string(what) +
                                        " must be square matrices over the locations");
        }
    };
    for (const Matrix& matrix : plan.durationMatrices) checkSquare(matrix, "durations");
    for (const Matrix& matrix : plan.distanceMatrices) checkSquare(matrix, "distances");

    const auto isLocation = [locations](int index) {
        return index >= 0 && static_cast<std::size_t>(index) < locations;
    };
    const int nodes = static_cast<int>(plan.nodes.size());
    const int requests = static_cast<int>(plan.deliveries.size());
    const auto checkNodeIndices = [nodes](const std::vector<int>& list, const std::string& of) {
        for (int index : list) {
            if (index < 0 || index >= nodes) {
                throw std::invalid_argument(of + " holds stop index " + std::to_string(index) +
                                            ", out of range 0.." + std::to_string(nodes - 1));
            }
        }
    };
    for (const Vehicle& vehicle : plan.vehicles) {
        if (vehicle.profileIndex < 0 ||
            static_cast<std::size_t>(vehicle.profileIndex) >= profiles) {
            throw std::invalid_argument("vehicle " + vehicle.id + ": profile_index " +
                                        std::to_string(vehicle.profileIndex) +
                                        " is not one of the " + std::to_string(profiles) +
                                        " profiles");
        }
        if (!isLocation(vehicle.startLocationIndex) ||
            (vehicle.endLocationIndex != -1 && !isLocation(vehicle.endLocationIndex))) {
            throw std::invalid_argument("vehicle " + vehicle.id +
                                        ": a depot location index is out of range");
        }
        checkNodeIndices(vehicle.nodeIndices, "the route of vehicle " + vehicle.id);
        checkNodeIndices(vehicle.pinnedNodeIndices, "the pinned stops of vehicle " + vehicle.id);
    }
    checkNodeIndices(plan.unassignedNodeIndices, "the unassigned pool");
    for (const Node& node : plan.nodes) {
        if (!isLocation(node.locationIndex)) {
            throw std::invalid_argument(
                    "stop " + node.id + ": location_index " + std::to_string(node.locationIndex) +
                    " is out of range 0.." + std::to_string(static_cast<int>(locations) - 1));
        }
        if (node.deliveryIndex < 0 || node.deliveryIndex >= requests) {
            throw std::invalid_argument("stop " + node.id + ": deliveryIndex " +
                                        std::to_string(node.deliveryIndex) +
                                        " is out of range 0.." + std::to_string(requests - 1));
        }
    }
    for (const Delivery& delivery : plan.deliveries) {
        if (delivery.pickupNodeIndex < 0 || delivery.pickupNodeIndex >= nodes ||
            delivery.dropoffNodeIndex < 0 || delivery.dropoffNodeIndex >= nodes) {
            throw std::invalid_argument("request " + delivery.id +
                                        ": a stop index is out of range 0.." +
                                        std::to_string(nodes - 1));
        }
    }
}

void checkProfileRequestIndices(const PdpRoutePlan& plan) {
    checkIndices(plan);
    const int entries = static_cast<int>(plan.profileRequests.size());
    const int requests = static_cast<int>(plan.deliveries.size());
    // The profile request table reads each stop's request by its index.
    if (!plan.profileRequests.empty()) {
        for (const Node& node : plan.nodes) {
            if (node.deliveryIndex < 0 || node.deliveryIndex >= requests) {
                throw std::invalid_argument("stop " + node.id + ": deliveryIndex " +
                                            std::to_string(node.deliveryIndex) +
                                            " is out of range 0.." + std::to_string(requests - 1));
            }
        }
    }
    for (const Vehicle& vehicle : plan.vehicles) {
        if (vehicle.profileRequestsIndex < -1 || vehicle.profileRequestsIndex >= entries) {
            throw std::invalid_argument("vehicle " + vehicle.id + ": profileRequestsIndex " +
                                        std::to_string(vehicle.profileRequestsIndex) +
                                        " is out of range -1.." + std::to_string(entries - 1));
        }
    }
    for (int e = 0; e < entries; ++e) {
        const ProfileRequests& entry = plan.profileRequests[static_cast<std::size_t>(e)];
        const auto check = [&](const std::vector<int>& list, const char* what) {
            for (std::size_t k = 0; k < list.size(); ++k) {
                if (list[k] < 0 || list[k] >= requests) {
                    throw std::invalid_argument("profile requests " + std::to_string(e) + ": " +
                                                what + " holds " + std::to_string(list[k]) +
                                                ", out of range 0.." +
                                                std::to_string(requests - 1));
                }
                if (k > 0 && list[k] <= list[k - 1]) {
                    throw std::invalid_argument("profile requests " + std::to_string(e) + ": " +
                                                what + " is not in strictly increasing order");
                }
            }
        };
        check(entry.forbiddenRequestIndices, "forbiddenRequestIndices");
        check(entry.preferredRequestIndices, "preferredRequestIndices");
        std::vector<int> both;
        std::set_intersection(entry.forbiddenRequestIndices.begin(),
                              entry.forbiddenRequestIndices.end(),
                              entry.preferredRequestIndices.begin(),
                              entry.preferredRequestIndices.end(), std::back_inserter(both));
        if (!both.empty()) {
            throw std::invalid_argument("profile requests " + std::to_string(e) + ": request " +
                                        plan.deliveries[static_cast<std::size_t>(both.front())].id +
                                        " is both forbidden and preferred");
        }
    }
}

void checkProfileRequests(const PdpRoutePlan& plan) {
    checkProfileRequestIndices(plan);
    const int requests = static_cast<int>(plan.deliveries.size());
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        for (int node : plan.vehicles[v].pinnedNodeIndices) {
            if (node < 0 || node >= static_cast<int>(plan.nodes.size())) continue;
            const int request = plan.nodes[static_cast<std::size_t>(node)].deliveryIndex;
            if (request >= 0 && request < requests && plan.forbids(static_cast<int>(v), request)) {
                throw std::invalid_argument("vehicle " + plan.vehicles[v].id +
                                            " pins a stop of request " +
                                            plan.deliveries[static_cast<std::size_t>(request)].id +
                                            ", which its profile forbids");
            }
        }
    }
    for (std::size_t d = 0; d < plan.deliveries.size(); ++d) {
        const int required = plan.deliveries[d].requiredVehicleIndex;
        if (required >= 0 && required < static_cast<int>(plan.vehicles.size()) &&
            plan.forbids(required, static_cast<int>(d))) {
            throw std::invalid_argument("request " + plan.deliveries[d].id + " must ride vehicle " +
                                        plan.vehicles[static_cast<std::size_t>(required)].id +
                                        ", whose profile forbids it");
        }
    }
}

namespace {

// A request bound to one vehicle (requiredVehicleIndex) is not pinned on
// another. The requests of a group ride one vehicle, so two of them cannot be bound to
// different ones. A request is bound by its required vehicle, else by the
// vehicle that pins one of its stops. Such a group could never be whole, and
// the result would be hard-infeasible without a word of why.
void checkRequestGroups(const PdpRoutePlan& plan, const RequestGroups& groups) {
    std::unordered_map<int, std::pair<int, const Delivery*>> boundBy;  // group -> (vehicle, by)
    for (std::size_t d = 0; d < plan.deliveries.size(); ++d) {
        const Delivery& delivery = plan.deliveries[d];
        if (delivery.groupIndex < -1) {
            throw std::invalid_argument("request " + delivery.id + ": groupIndex " +
                                        std::to_string(delivery.groupIndex) + " is below -1");
        }
        // A pinned stop never moves, so a request that must ride another
        // vehicle than the one that pins it could never be served as asked:
        // requiredVehicleCost would be paid for the whole solve.
        const int pinnedOn = groups.pinnedOn(static_cast<int>(d));
        if (delivery.requiredVehicleIndex >= 0 && pinnedOn >= 0 &&
            delivery.requiredVehicleIndex != pinnedOn) {
            throw std::invalid_argument(
                    "request " + delivery.id + " must ride vehicle " +
                    plan.vehicles[static_cast<std::size_t>(delivery.requiredVehicleIndex)].id +
                    ", but vehicle " + plan.vehicles[static_cast<std::size_t>(pinnedOn)].id +
                    " pins one of its stops");
        }
        if (delivery.groupIndex < 0) continue;
        const int vehicle = delivery.requiredVehicleIndex >= 0
                                    ? delivery.requiredVehicleIndex
                                    : groups.pinnedOn(static_cast<int>(d));
        if (vehicle < 0) continue;
        const auto& first = boundBy.emplace(delivery.groupIndex, std::make_pair(vehicle, &delivery))
                                    .first->second;
        if (first.first != vehicle) {
            throw std::invalid_argument("requests " + first.second->id + " and " + delivery.id +
                                        " share a group but are bound to different vehicles (" +
                                        std::to_string(first.first) + " and " +
                                        std::to_string(vehicle) + ")");
        }
    }
}

// Shared engine wiring for both solve() overloads: what settings_from() takes
// off the Config's bases (the limits, the acceptance rule, the ALNS knobs),
// then, among others, the target score, the construction order, the
// automatic late-acceptance size, the sequence move mix and the driving-time
// nearby selection (all pure problem-fact lookups, so they apply to the plugin
// path too).
optimaru::Settings buildEngineConfig(const Solver::Config& config, const PdpRoutePlan& plan) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;
    if (config.on_new_best) {
        auto callback = config.on_new_best;
        engineConfig.run.on_new_best = [callback](std::int64_t step, const optimaru::Score& score) {
            callback(step, fromEngineScore(score));
        };
    }

    if (config.target_score.medium != std::numeric_limits<std::int64_t>::max())
        engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);

    // Construction order: place a request's pickup right before its dropoff by
    // giving the pair adjacent difficulty, tightest window first. The stops are
    // still placed one at a time (the engine's CH is element-granular), but
    // consecutive placement means the dropoff is inserted while its pickup is
    // the freshest thing in the route.
    if (config.first_fit_decreasing) {
        const PdpRoutePlan* facts = &plan;
        engineConfig.construction.difficulty = [facts](int nodeIndex) {
            const Node& node = facts->nodes[static_cast<std::size_t>(nodeIndex)];
            const Delivery& delivery =
                    facts->deliveries[static_cast<std::size_t>(node.deliveryIndex)];
            const double window =
                    static_cast<double>(std::max<Seconds>(node.maxEndTime - node.minStartTime, 1));
            // Pickups rank marginally above their dropoff so the pair is laid
            // down in the legal order.
            return static_cast<double>(delivery.demand) + 1e6 / window + (node.pickup ? 1e-3 : 0.0);
        };
    }

    auto& acceptor = engineConfig.acceptance;
    acceptor.history_length =
            config.history_length != 0
                    ? config.history_length
                    : (plan.nodes.size() > 60
                               ? 5
                               : std::clamp<std::size_t>(4 * plan.nodes.size(), 200, 1600));

    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;
    moves.cross_exchange_weight = config.cross_exchange_weight;
    moves.cross_exchange_max_run = config.cross_exchange_max_run;

    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.strategies.descent_max_sweeps = config.descent_max_sweeps;
    engineConfig.strategies.route_elimination_weight = config.route_elimination_weight;
    engineConfig.strategies.route_elimination_max_size = config.route_elimination_max_size;
    // The ruin & recreate knobs that are this use case's own (settings_from
    // set the shared ones).
    auto& lns = engineConfig.ruin_recreate;
    lns.selection_type = config.ruin_recreate_selection_type;
    lns.selection_segment_length = config.ruin_recreate_selection_segment_length;
    lns.selection_alpha = config.ruin_recreate_selection_alpha;
    lns.sisr_ruin = config.sisr_ruin;
    lns.route_ruin = config.route_ruin;
    lns.sisr_max_string_removals = config.sisr_max_string_removals;
    lns.sisr_max_string_size = config.sisr_max_string_size;
    lns.regret_k = config.regret_k;
    lns.blink_rate = config.blink_rate;

    if (config.driving_time_nearby && plan.nodes.size() > 1) {
        auto locationOfNode = std::make_shared<std::vector<int>>();
        locationOfNode->reserve(plan.nodes.size());
        for (const Node& node : plan.nodes) locationOfNode->push_back(node.locationIndex);
        // With several profiles, two stops are as near as the fastest profile makes them.
        auto matrix = std::make_shared<Matrix>(plan.durationMatrices.front());
        for (std::size_t p = 1; p < plan.durationMatrices.size(); ++p) {
            const Matrix& other = plan.durationMatrices[p];
            for (std::size_t i = 0; i < matrix->size(); ++i) {
                for (std::size_t j = 0; j < (*matrix)[i].size(); ++j) {
                    (*matrix)[i][j] = std::min((*matrix)[i][j], other[i][j]);
                }
            }
        }
        engineConfig.selection.nearby.distance = [locationOfNode, matrix](int a, int b) {
            return static_cast<double>((*matrix)[static_cast<std::size_t>((*locationOfNode)[a])]
                                                [static_cast<std::size_t>((*locationOfNode)[b])]);
        };
        engineConfig.selection.nearby.size = std::max(
                1,
                std::min(config.driving_time_nearby_size, static_cast<int>(plan.nodes.size()) - 1));
        engineConfig.selection.nearby.probability = config.driving_time_nearby_probability;
    }

    return engineConfig;
}

// Which requests travel together, worked out once for the solve: the checks,
// construction and every request-level operator read the same object.
std::shared_ptr<const RequestGroups> requestGroupsOf(const PdpRoutePlan& plan) {
    auto groups = std::make_shared<RequestGroups>();
    groups->build(plan);
    return groups;
}

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
// Here: the request-level operators both solve() overloads register. They read the
// plan (which request a stop belongs to, the windows, the vehicle limits),
// never the calculator, so a caller's constraint assembly keeps them.
void registerMoves(optimaru::Solver<PdpRoutePlan>& engine, const Solver::Config& config,
                   const PdpRoutePlan& plan, const std::shared_ptr<const RequestGroups>& groups) {
    if (config.pair_moves) {
        engine.add_move_operator(std::make_unique<PairRelocateMove>(
                config.pair_repair_probability, config.pair_assignment_probability, groups));
    }
    if (config.pair_exchange_moves &&
        static_cast<int>(plan.nodes.size()) >= config.pair_exchange_min_nodes) {
        engine.add_move_operator(std::make_unique<PairExchangeMove>(groups));
    }
    RequestMoveSettings moves;
    moves.ruinRecreate = config.request_ruin_recreate;
    moves.ruinMaxRequests = config.request_ruin_max_requests;
    moves.regretK = config.regret_k;
    moves.blinkRate = config.blink_rate;
    moves.bundleMoves = config.bundle_moves;
    moves.bundleMaxRequests = config.bundle_max_requests;
    for (auto& move : makeRequestMoves(moves, groups)) engine.add_move_operator(std::move(move));
    if (config.pair_ruin) engine.add_ruin_operator(std::make_unique<PairRuin>(groups));
}

// The domain Score of a plugin calculator, read from its three accumulators
// (level_scores(), before the medium fold) rather than decoded from the folded
// engine soft, which would file a soft total of 10^9 or more under medium.
Score levelScoreOf(const optimaru::DecomposedObjective<PdpRoutePlan>& calculator) {
    const auto levels = calculator.level_scores();
    return {static_cast<std::int64_t>(levels.hard),
            optimaru::round_score_level(levels.medium, "medium"),
            optimaru::round_score_level(levels.soft, "soft")};
}

}  // namespace

void Solver::solve(PdpRoutePlan& plan) {
    // Refused before anything in the plan is touched, the pool included.
    checkRequiredVehicles(plan);
    checkProfileRequests(plan);
    const std::shared_ptr<const RequestGroups> groups = requestGroupsOf(plan);
    checkRequestGroups(plan, *groups);
    optimaru::check_config(config_);
    // The seven core constraints do not price groups or profile requests, and
    // on them a split group or a forbidden request would end as a feasible
    // plan. Such a plan is scored with the whole default assembly instead,
    // every start on one of its own.
    if (needsConstraintAssembly(plan)) {
        // The same pool handling as the core path below: without the pair
        // construction, the engine's own construction places every stop.
        if (!config_.pair_construction_heuristic || plan.vehicles.empty())
            plan.unassignedNodeIndices.clear();
        solve(plan, [] {
            auto calculator = std::make_unique<DecomposedCalculator>();
            addDefaultConstraints(*calculator);
            return calculator;
        });
        return;
    }
    // The pair construction's start is this solver's own unless the caller
    // routed something: the construction portfolio
    // (construct/construction_extension.hpp) may replace it.
    Config own = config_;
    own.construction_prebuilt =
            config_.construction_prebuilt ||
            std::all_of(plan.vehicles.begin(), plan.vehicles.end(),
                        [](const Vehicle& vehicle) { return vehicle.nodeIndices.empty(); });
    // Empty pool so the construction heuristic places every stop itself.
    if (config_.pair_construction_heuristic && !plan.vehicles.empty())
        constructPairs(plan, config_.first_fit_decreasing, *groups);
    else
        plan.unassignedNodeIndices.clear();

    if (plan.vehicles.empty() || plan.nodes.empty()) {
        ScoreCalculator::score(plan);
        return;
    }

    // Parallel starts of this solver's own search: the request-level operators
    // are registered per engine, so the engine's multi-start would run without
    // them. Each start is this whole solve again, on its copy, with one start
    // (so it takes the single-start path below).
    if (config_.parallel_solver_count > 1) {
        const auto solveOne = [](const Config& config, PdpRoutePlan& candidate, int) {
            Solver(config).solve(candidate);
        };
        optimaru::solve_parallel_starts(own, plan, solveOne);
        return;
    }

    optimaru::Settings engineConfig = buildEngineConfig(own, plan);
    PdpIncrementalScoreCalculator calculator;
    optimaru::Solver<PdpRoutePlan> engine(std::move(engineConfig));
    if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
    registerMoves(engine, config_, plan, groups);
    engine.solve(plan, calculator);

    plan.score = ScoreCalculator::score(plan);
}

void Solver::solve(PdpRoutePlan& plan, optimaru::DecomposedObjective<PdpRoutePlan>& calculator) {
    checkRequiredVehicles(plan);
    checkProfileRequests(plan);
    const std::shared_ptr<const RequestGroups> groups = requestGroupsOf(plan);
    checkRequestGroups(plan, *groups);
    optimaru::check_config(config_);
    if (config_.pair_construction_heuristic && !plan.vehicles.empty())
        constructPairs(plan, config_.first_fit_decreasing, *groups);
    if (!plan.nodes.empty() && !plan.vehicles.empty()) {
        optimaru::Settings engineConfig = buildEngineConfig(config_, plan);
        if (config_.on_new_best) {
            // The engine reports a new best right after the working solution
            // became it, so the calculator's accumulators hold exactly that
            // solution: report its levels the same way as the final
            // plan.score below, not the decoded engine fold.
            auto callback = config_.on_new_best;
            engineConfig.run.on_new_best = [callback, &calculator](std::int64_t step,
                                                                   const optimaru::Score&) {
                callback(step, levelScoreOf(calculator));
            };
        }
        // The request-level operators only read the plan (which request a
        // node belongs to, the windows, the vehicle limits), never the
        // calculator, so the plugin path keeps them — they are what makes a
        // PDP search work.
        optimaru::Solver<PdpRoutePlan> engine(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, plan, groups);
        engine.solve(plan, calculator);
    }

    // Refresh the node derived fields (vehicleIndex / arrivalTime) on the
    // best solution — the plugin components derive their own chain and never
    // write these — then score it with the caller's constraint assembly,
    // leaving the calculator primed on it so constraint_totals() explains
    // exactly this score.
    ScoreCalculator::updateShadowVariables(plan);
    calculator.rebuild(plan);
    plan.score = levelScoreOf(calculator);
}

void Solver::solve(PdpRoutePlan& plan, const CalculatorFactory& makeCalculator) {
    // Refused before a calculator is made or a start runs.
    checkRequiredVehicles(plan);
    checkProfileRequests(plan);
    checkRequestGroups(plan, *requestGroupsOf(plan));
    optimaru::check_config(config_);
    // Nothing to search in an empty plan: one start scores it.
    const bool empty = plan.nodes.empty() || plan.vehicles.empty();
    const int starts = empty ? 1 : std::max(1, config_.parallel_solver_count);
    std::vector<std::unique_ptr<optimaru::DecomposedObjective<PdpRoutePlan>>> calculators;
    calculators.reserve(static_cast<std::size_t>(starts));
    for (int start = 0; start < starts; ++start) {
        calculators.push_back(makeCalculator());
        if (!calculators.back())
            throw std::invalid_argument("makeCalculator returned no calculator");
    }
    // Each start is the single-start solve on its copy of the plan and its own
    // calculator; solve_parallel_starts keeps the copy with the best
    // plan.score, which that solve stores from its calculator's three levels.
    const auto solveOne = [&calculators](const Config& config, PdpRoutePlan& candidate, int start) {
        Solver(config).solve(candidate, *calculators[static_cast<std::size_t>(start)]);
    };
    if (starts == 1) {
        solveOne(config_, plan, 0);
        return;
    }
    optimaru::solve_parallel_starts(config_, plan, solveOne);
}

Score calculateScore(PdpRoutePlan& plan) {
    // The profile request indices are read as indices before anything else;
    // a binding the profile forbids is scored as it stands, like the rest.
    checkProfileRequestIndices(plan);
    if (!needsConstraintAssembly(plan)) return ScoreCalculator::score(plan);
    // As solve(plan) ends on a plan with groups or profile requests: the derived fields, then the
    // three levels of the default assembly.
    ScoreCalculator::updateShadowVariables(plan);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    plan.score = levelScoreOf(calculator);
    return plan.score;
}

}  // namespace pdp
