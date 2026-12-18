#include "vrp/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "vrp/constraints.hpp"
#include "vrp/search/moves/group_moves.hpp"
#include "vrp/score/incremental_calculator.hpp"
#include "vrp/score/score_calculator.hpp"
#include "vrp/search/moves/visit_insertion.hpp"
#include "vrp/model/nearby.hpp"

// A build's own moves (docs/extending.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("vrp/ext/moves.hpp")
#include "vrp/ext/moves.hpp"
#endif

namespace vrp {

// What a plan may say about groups and order (see solver.hpp). Anything else
// could never be served, and the result would be hard-infeasible without a
// word of why.
void checkVisitGroups(const VehicleRoutePlan& plan) {
    const int count = static_cast<int>(plan.visits.size());
    std::vector<int> waitingFor(plan.visits.size(), 0);
    std::vector<std::vector<int>> followers(plan.visits.size());
    for (int v = 0; v < count; ++v) {
        const Visit& visit = plan.visits[static_cast<std::size_t>(v)];
        if (visit.groupIndex < -1) {
            throw std::invalid_argument("visit " + visit.id + ": groupIndex " +
                                        std::to_string(visit.groupIndex) + " is below -1");
        }
        for (int earlier : visit.afterVisitIndices) {
            if (earlier < 0 || earlier >= count) {
                throw std::invalid_argument("visit " + visit.id + ": afterVisitIndices holds " +
                                            std::to_string(earlier) + ", out of range 0.." +
                                            std::to_string(count - 1));
            }
            const Visit& other = plan.visits[static_cast<std::size_t>(earlier)];
            if (earlier == v) {
                throw std::invalid_argument("visit " + visit.id + " comes after itself");
            }
            if (visit.groupIndex < 0 || other.groupIndex != visit.groupIndex) {
                throw std::invalid_argument("visit " + visit.id + " comes after visit " + other.id +
                                            ", which is not in its group");
            }
            // Named twice, the pair would be counted twice by visitOrderCost.
            if (std::count(visit.afterVisitIndices.begin(), visit.afterVisitIndices.end(),
                           earlier) > 1) {
                throw std::invalid_argument("visit " + visit.id + " names visit " + other.id +
                                            " twice among the visits it comes after");
            }
            ++waitingFor[static_cast<std::size_t>(v)];
            followers[static_cast<std::size_t>(earlier)].push_back(v);
        }
        // The load is picked up at a visit this one comes after, so the order
        // keeps the pickup first and the group keeps both on one vehicle.
        if (visit.pickupVisitIndex != -1 &&
            std::find(visit.afterVisitIndices.begin(), visit.afterVisitIndices.end(),
                      visit.pickupVisitIndex) == visit.afterVisitIndices.end()) {
            throw std::invalid_argument("visit " + visit.id + ": pickupVisitIndex " +
                                        std::to_string(visit.pickupVisitIndex) +
                                        " is not one of the visits it comes after");
        }
    }
    // Every visit can be listed behind the ones it comes after, or there is a
    // cycle.
    std::vector<int> ready;
    for (int v = 0; v < count; ++v) {
        if (waitingFor[static_cast<std::size_t>(v)] == 0) ready.push_back(v);
    }
    int listed = 0;
    while (!ready.empty()) {
        const int v = ready.back();
        ready.pop_back();
        ++listed;
        for (int follower : followers[static_cast<std::size_t>(v)]) {
            if (--waitingFor[static_cast<std::size_t>(follower)] == 0) ready.push_back(follower);
        }
    }
    if (listed < count) {
        for (int v = 0; v < count; ++v) {
            if (waitingFor[static_cast<std::size_t>(v)] > 0) {
                throw std::invalid_argument("the order of the visits has a cycle through visit " +
                                            plan.visits[static_cast<std::size_t>(v)].id);
            }
        }
    }
}

void checkProfileVisits(const VehicleRoutePlan& plan) {
    const int entries = static_cast<int>(plan.profileVisits.size());
    const int visits = static_cast<int>(plan.visits.size());
    for (const Vehicle& vehicle : plan.vehicles) {
        if (vehicle.profileVisitsIndex < -1 || vehicle.profileVisitsIndex >= entries) {
            throw std::invalid_argument("vehicle " + vehicle.id + ": profileVisitsIndex " +
                                        std::to_string(vehicle.profileVisitsIndex) +
                                        " is out of range -1.." + std::to_string(entries - 1));
        }
    }
    for (int e = 0; e < entries; ++e) {
        const ProfileVisits& entry = plan.profileVisits[static_cast<std::size_t>(e)];
        const auto check = [&](const std::vector<int>& list, const char* what) {
            for (std::size_t k = 0; k < list.size(); ++k) {
                if (list[k] < 0 || list[k] >= visits) {
                    throw std::invalid_argument("profile visits " + std::to_string(e) + ": " +
                                                what + " holds " + std::to_string(list[k]) +
                                                ", out of range 0.." + std::to_string(visits - 1));
                }
                if (k > 0 && list[k] <= list[k - 1]) {
                    throw std::invalid_argument("profile visits " + std::to_string(e) + ": " +
                                                what + " is not in strictly increasing order");
                }
            }
        };
        check(entry.forbiddenVisitIndices, "forbiddenVisitIndices");
        check(entry.preferredVisitIndices, "preferredVisitIndices");
        std::vector<int> both;
        std::set_intersection(entry.forbiddenVisitIndices.begin(),
                              entry.forbiddenVisitIndices.end(),
                              entry.preferredVisitIndices.begin(),
                              entry.preferredVisitIndices.end(), std::back_inserter(both));
        if (!both.empty()) {
            throw std::invalid_argument("profile visits " + std::to_string(e) + ": visit " +
                                        plan.visits[static_cast<std::size_t>(both.front())].id +
                                        " is both forbidden and preferred");
        }
    }
}

void checkIndicesAndQuantities(const VehicleRoutePlan& plan) {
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
    const int visits = static_cast<int>(plan.visits.size());
    const auto checkVisitIndices = [visits](const std::vector<int>& list, const std::string& of) {
        for (int index : list) {
            if (index < 0 || index >= visits) {
                throw std::invalid_argument(of + " holds visit index " + std::to_string(index) +
                                            ", out of range 0.." + std::to_string(visits - 1));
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
        if (vehicle.capacity < 0 || std::any_of(
                                            vehicle.capacities.begin(), vehicle.capacities.end(),
                                            [](int capacity) { return capacity < 0; })) {
            throw std::invalid_argument("vehicle " + vehicle.id + ": a capacity is below 0");
        }
        checkVisitIndices(vehicle.visitIndices, "the route of vehicle " + vehicle.id);
    }
    checkVisitIndices(plan.unassignedVisitIndices, "the unassigned pool");
    for (const Visit& visit : plan.visits) {
        if (!isLocation(visit.locationIndex)) {
            throw std::invalid_argument("visit " + visit.id + ": location_index " +
                                        std::to_string(visit.locationIndex) +
                                        " is out of range 0.." +
                                        std::to_string(static_cast<int>(locations) - 1));
        }
        if (visit.demand < 0 || std::any_of(
                                        visit.demands.begin(), visit.demands.end(),
                                        [](int demand) { return demand < 0; })) {
            throw std::invalid_argument("visit " + visit.id + ": a demand is below 0");
        }
        if (visit.serviceDuration < 0) {
            throw std::invalid_argument("visit " + visit.id + ": service_duration " +
                                        std::to_string(visit.serviceDuration) + " is below 0");
        }
        if (visit.unassignedPenaltyMinutes < Visit::kUnassignedPenaltyAuto) {
            throw std::invalid_argument("visit " + visit.id + ": unassigned_penalty_minutes " +
                                        std::to_string(visit.unassignedPenaltyMinutes) +
                                        " is below -1");
        }
    }
}

void checkSchedulesAndLoads(VehicleRoutePlan& plan) {
    checkIndicesAndQuantities(plan);
    plan.oneWindowEach = !plan.hasTimeWindows();
    plan.loadProfiles = plan.hasLoadProfiles();
    for (Visit& visit : plan.visits) {
        const std::vector<TimeWindow>& windows = visit.timeWindows;
        for (std::size_t k = 0; k < windows.size(); ++k) {
            if (windows[k].start > windows[k].end) {
                throw std::invalid_argument("visit " + visit.id + ": time window " +
                                            std::to_string(k) + " ends before it starts");
            }
            if (k > 0 && windows[k].start < windows[k - 1].end) {
                throw std::invalid_argument("visit " + visit.id + ": time window " +
                                            std::to_string(k) +
                                            " starts before the one before it ends");
            }
        }
        if (!windows.empty()) {
            visit.minStartTime = windows.front().start;
            visit.maxEndTime = windows.back().end;
        }
    }
    std::size_t dimensions = 0;
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const Vehicle& vehicle = plan.vehicles[v];
        if (v == 0) dimensions = vehicle.capacities.size();
        if (vehicle.capacities.size() != dimensions) {
            throw std::invalid_argument("vehicle " + vehicle.id + " lists " +
                                        std::to_string(vehicle.capacities.size()) +
                                        " capacities, vehicle " + plan.vehicles.front().id +
                                        " lists " + std::to_string(dimensions) +
                                        ": every vehicle lists the same dimensions");
        }
        for (std::size_t k = 0; k < vehicle.breaks.size(); ++k) {
            const Break& pause = vehicle.breaks[k];
            if (pause.earliestStart > pause.latestStart || pause.duration < 0) {
                throw std::invalid_argument("vehicle " + vehicle.id + ": break " +
                                            std::to_string(k) +
                                            " has latestStart before earliestStart or a "
                                            "negative duration");
            }
            if (k > 0 && pause.earliestStart < vehicle.breaks[k - 1].earliestStart) {
                throw std::invalid_argument("vehicle " + vehicle.id + ": break " +
                                            std::to_string(k) +
                                            " starts earlier than the break before it: list the "
                                            "breaks in the order they are taken");
            }
        }
    }
    for (const Visit& visit : plan.visits) {
        if (visit.reload) {
            const bool loaded =
                    visit.demand != 0 || std::any_of(visit.demands.begin(), visit.demands.end(),
                                                     [](int d) { return d != 0; });
            if (loaded || visit.groupIndex >= 0 || !visit.afterVisitIndices.empty() ||
                visit.pickupVisitIndex >= 0) {
                throw std::invalid_argument(
                        "visit " + visit.id +
                        ": a reload stop has no demand, no demands, no group, no visits it "
                        "comes after and no pickup");
            }
        }
        if (visit.backhaul && (visit.reload || visit.pickupVisitIndex >= 0)) {
            throw std::invalid_argument("visit " + visit.id +
                                        ": a backhaul visit is no reload stop and has no pickup");
        }
        if (visit.pickupVisitIndex >= 0 &&
            static_cast<std::size_t>(visit.pickupVisitIndex) < plan.visits.size() &&
            plan.visits[static_cast<std::size_t>(visit.pickupVisitIndex)].backhaul) {
            throw std::invalid_argument(
                    "visit " + visit.id + ": its pickup visit " +
                    plan.visits[static_cast<std::size_t>(visit.pickupVisitIndex)].id +
                    " is a backhaul visit, whose load rides to the end of its trip");
        }
        if (visit.demands.size() > dimensions) {
            throw std::invalid_argument("visit " + visit.id + " lists " +
                                        std::to_string(visit.demands.size()) +
                                        " demands, more than the " + std::to_string(dimensions) +
                                        " capacities of the vehicles");
        }
    }
}

namespace {

// Which visits travel together, worked out once for the solve: construction
// and the group operators read the same object.
std::shared_ptr<const VisitGroups> visitGroupsOf(VehicleRoutePlan& plan) {
    checkVisitGroups(plan);
    checkProfileVisits(plan);
    checkSchedulesAndLoads(plan);
    auto groups = std::make_shared<VisitGroups>();
    groups->build(plan);
    return groups;
}

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/search/move_table.hpp). To add a move:
// write it in search/moves/ and register it here, behind a switch of the Config.
// Here: the group operators of a solve on a constraint assembly (none for a plan
// without groups). They read the plan, never the calculator, so a caller's
// assembly keeps them.
void registerMoves(optimaru::Solver<VehicleRoutePlan>& engine, const Solver::Config& config,
                   const std::shared_ptr<const VisitGroups>& groups) {
    GroupMoveSettings moves;
    moves.ruinRecreate = config.group_ruin_recreate;
    moves.ruinMaxVisits = config.group_ruin_max_visits;
    for (auto& move : makeGroupMoves(moves, groups)) engine.add_move_operator(std::move(move));
}

// Shared engine wiring for both solve() overloads: what settings_from() takes
// off the Config's bases (the limits, the acceptance rule, the ALNS knobs),
// then, among others, the target score, the construction order, the
// automatic late-acceptance size, the sequence move mix and the driving-time
// nearby selection (all pure problem-fact lookups, so they apply to the plugin
// path too).
optimaru::Settings buildEngineConfig(const Solver::Config& config, const VehicleRoutePlan& plan) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;
    if (config.on_new_best) {
        auto callback = config.on_new_best;
        engineConfig.run.on_new_best = [callback](std::int64_t step, const optimaru::Score& score) {
            callback(step, fromEngineScore(score));
        };
    }

    // The "never fires" sentinel is int64 max on every level, which would
    // overflow the medium*10^9 packing; leave the engine's own never-fires
    // default in place instead.
    if (config.target_score.medium != std::numeric_limits<std::int64_t>::max()) {
        engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);
    }

    // First Fit Decreasing: place the hardest visits while the routes are
    // still empty enough to accommodate them. "Hardest" is the tightest time
    // window first, with demand as the tie-break — a narrow window is what
    // actually rules placements out, and a visit inserted late into a full
    // route is the one that ends up in the unassigned pool.
    if (config.first_fit_decreasing) {
        const VehicleRoutePlan* facts = &plan;
        engineConfig.construction.difficulty = [facts](int visitIndex) {
            const Visit& visit = facts->visits[static_cast<std::size_t>(visitIndex)];
            const double window = static_cast<double>(
                    std::max<Seconds>(visit.maxEndTime - visit.minStartTime, 1));
            return static_cast<double>(visit.demand) + 1e6 / window;
        };
    }

    auto& acceptor = engineConfig.acceptance;
    // history_length 0 = auto-scale with the instance (see Config). The
    // horizon shrinks as the instance grows: steps get slower with route
    // count/length, and what matters is the horizon in wall-time, not in
    // steps. Measured on CVRPLIB Set X (10s, 6 seeds, all paired wins 6-0 vs
    // the old clamp(4*visits, 200, 1600)): n=288 wants ~200 (14.3% vs 32.5%
    // mean gap), n=491 is flat across 50-200 (6.8% vs 40.7%), n=700 wants
    // ~100 (8.3% vs 42.5%). The old grow-with-n rule pushed 300+ customer
    // instances 18-34pp off the pace at fixed budget.
    acceptor.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(60000 / std::max<std::size_t>(plan.visits.size(), 1),
                                              100, 400);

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
    engineConfig.strategies.granular_descent = config.granular_descent;
    engineConfig.strategies.granular_descent_max_segment = config.granular_descent_max_segment;
    engineConfig.strategies.granular_descent_candidate_routes =
            config.granular_descent_candidate_routes;
    engineConfig.strategies.route_elimination_weight = config.route_elimination_weight;
    engineConfig.strategies.route_elimination_max_size = config.route_elimination_max_size;
    engineConfig.strategies.ejection_chain_weight = config.ejection_chain_weight;
    // The virtual unassigned pool is the list after the vehicles: the chains
    // seed from it, and no repair or descent ever parks a visit in it (on a
    // tightly loaded fleet that is where a ruin's leftover would go, and the
    // kick that makes it the incumbent then stalls the search; see
    // Settings::unassigned_list).
    engineConfig.unassigned_list =
            optimaru::SolutionTraits<VehicleRoutePlan>::unassigned_list(plan);
    // The step's move table learns here (MoveSelectionSettings::adaptation
    // has the measurements): a move's share follows what it earns per unit
    // of work, by a factor of a half to two before the shares are brought
    // back to a sum of 1.
    engineConfig.move_selection.adaptation = 2.0;
    engineConfig.strategies.ejection_chain_max_steps = config.ejection_chain_max_steps;
    engineConfig.strategies.ejection_chain_candidate_lists = config.ejection_chain_candidate_lists;
    engineConfig.strategies.iterated_local_search_weight = config.iterated_local_search_weight;
    engineConfig.strategies.iterated_local_search_min_ruin = config.iterated_local_search_min_ruin;
    engineConfig.strategies.iterated_local_search_max_ruin = config.iterated_local_search_max_ruin;
    engineConfig.strategies.iterated_local_search_max_segment =
            config.iterated_local_search_max_segment;
    engineConfig.strategies.iterated_local_search_max_evaluations =
            config.iterated_local_search_max_evaluations;
    engineConfig.strategies.iterated_local_search_near = config.iterated_local_search_near;
    engineConfig.strategies.ejection_chain_max_evaluations = config.ejection_chain_max_evaluations;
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

    // Driving-time nearby neighborhoods over the visits. The meter reads a
    // snapshot of the visits' location indices plus the precomputed matrix —
    // a pure lookup, safe to share with the engine for the whole solve. With
    // several profiles, two visits are as near as the fastest profile makes them.
    if (config.driving_time_nearby && plan.visits.size() > 1) {
        auto locationOfVisit = std::make_shared<std::vector<int>>();
        locationOfVisit->reserve(plan.visits.size());
        for (const Visit& visit : plan.visits) locationOfVisit->push_back(visit.locationIndex);
        auto matrix = std::make_shared<Matrix>(plan.durationMatrices.front());
        for (std::size_t p = 1; p < plan.durationMatrices.size(); ++p) {
            const Matrix& other = plan.durationMatrices[p];
            for (std::size_t i = 0; i < matrix->size(); ++i) {
                for (std::size_t j = 0; j < (*matrix)[i].size(); ++j) {
                    (*matrix)[i][j] = std::min((*matrix)[i][j], other[i][j]);
                }
            }
        }
        const double waitWeight = config.driving_time_nearby_wait_weight;
        const double lateWeight = config.driving_time_nearby_late_weight;
        if (waitWeight > 0.0 || lateWeight > 0.0) {
            // A copy of the visits' windows, for the same reason as the
            // location indices: the meter outlives this call.
            auto windows = std::make_shared<std::vector<Visit>>();
            windows->reserve(plan.visits.size());
            for (const Visit& visit : plan.visits) {
                Visit window;
                window.minStartTime = visit.minStartTime;
                window.maxEndTime = visit.maxEndTime;
                window.serviceDuration = visit.serviceDuration;
                windows->push_back(std::move(window));
            }
            engineConfig.selection.nearby.distance = [locationOfVisit, matrix, windows, waitWeight,
                                                      lateWeight](int a, int b) {
                auto travel = [&](int from, int to) {
                    return static_cast<double>(
                            (*matrix)[static_cast<std::size_t>((*locationOfVisit)[from])]
                                     [static_cast<std::size_t>((*locationOfVisit)[to])]);
                };
                const Visit& va = (*windows)[static_cast<std::size_t>(a)];
                const Visit& vb = (*windows)[static_cast<std::size_t>(b)];
                return std::min(timeWindowProximity(va, vb, travel(a, b), waitWeight, lateWeight),
                                timeWindowProximity(vb, va, travel(b, a), waitWeight, lateWeight));
            };
        } else {
            engineConfig.selection.nearby.distance = [locationOfVisit, matrix](int a, int b) {
                return static_cast<double>((*matrix)[static_cast<std::size_t>(
                        (*locationOfVisit)[a])][static_cast<std::size_t>((*locationOfVisit)[b])]);
            };
        }
        engineConfig.selection.nearby.size =
                std::max(1, std::min(config.driving_time_nearby_size,
                                     static_cast<int>(plan.visits.size()) - 1));
        engineConfig.selection.nearby.probability = config.driving_time_nearby_probability;
    }
    return engineConfig;
}

// The plugin path's Score: the calculator's three accumulators before the
// medium fold, each level rounded on its own. Decoding the folded engine soft
// instead would file a soft total of 10^9 or more under medium.
Score levelScore(const optimaru::DecomposedObjective<VehicleRoutePlan>& calculator) {
    const auto levels = calculator.level_scores();
    return Score{static_cast<std::int64_t>(levels.hard),
                 optimaru::round_score_level(levels.medium, "medium"),
                 optimaru::round_score_level(levels.soft, "soft")};
}

}  // namespace

void Solver::solve(VehicleRoutePlan& plan) {
    // Refused before anything in the plan is touched, the pool included: a
    // group index below -1, a visit that comes after one outside its group, an
    // order with a cycle.
    checkVisitGroups(plan);
    checkProfileVisits(plan);
    checkSchedulesAndLoads(plan);
    optimaru::check_config(config_);
    // The four core constraints do not price groups, profile visits, several
    // windows on a visit, breaks or extra capacity dimensions, and on them a
    // split group, a forbidden visit or a late break would end as a feasible
    // plan. Such a plan is scored with the whole default assembly instead,
    // every start on one of its own.
    if (needsConstraintAssembly(plan)) {
        plan.unassignedVisitIndices.clear();
        solve(plan, [] {
            auto calculator = std::make_unique<DecomposedCalculator>();
            addDefaultConstraints(*calculator);
            return calculator;
        });
        return;
    }
    // No group of two visits or more, no profile visit list, no visit with
    // several windows, no break and no capacity dimension from here on, so
    // nothing below places or moves a group or reads one of them.
    // Start with an empty pool so the construction heuristic sees every
    // unrouted visit as uninitialized and places it by cheapest insertion.
    // Leaving a visit unassigned costs medium, so the heuristic prefers the
    // pool when every route would violate a hard constraint. Clearing the
    // pool also lets the heuristic rebuild it from the supplied routes.
    plan.unassignedVisitIndices.clear();

    if (plan.vehicles.empty() || plan.visits.empty()) {
        ScoreCalculator::score(plan);
        return;
    }

    // Multi-start: independent starts on copies of the plan, best final score
    // wins. The engine has its own solve_multistart(), but it runs the threads
    // with the built-in configuration only; going through Solver keeps every
    // start on the exact config the caller asked for. Each start is this whole
    // solve again, on its copy, with one start (so it takes the single-start
    // path below).
    if (config_.parallel_solver_count > 1) {
        const auto solveOne = [](const Config& config, VehicleRoutePlan& candidate, int) {
            Solver(config).solve(candidate);
        };
        optimaru::solve_parallel_starts(config_, plan, solveOne);
        return;
    }

    optimaru::Settings engineConfig = buildEngineConfig(config_, plan);
    VehicleRoutingIncrementalScoreCalculator calculator;
    optimaru::Solver<VehicleRoutePlan> engine(std::move(engineConfig));
    if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
    engine.solve(plan, calculator);

    // The authoritative final score: a full recompute on the best solution.
    // Also refreshes the derived fields (vehicleIndex / arrivalTime).
    plan.score = ScoreCalculator::score(plan);
}

void Solver::solve(VehicleRoutePlan& plan,
                   optimaru::DecomposedObjective<VehicleRoutePlan>& calculator) {
    const std::shared_ptr<const VisitGroups> groups = visitGroupsOf(plan);
    optimaru::check_config(config_);
    if (!plan.visits.empty() && !plan.vehicles.empty()) {
        constructGroups(plan, *groups);
        optimaru::Settings engineConfig = buildEngineConfig(config_, plan);
        if (config_.on_new_best) {
            // Report the same three levels as the final plan.score below. The
            // engine calls on_new_best right after the working solution became
            // the new best, so the calculator's accumulators hold exactly that
            // solution; the folded engine score it passes is not decoded.
            auto callback = config_.on_new_best;
            engineConfig.run.on_new_best = [callback, &calculator](std::int64_t step,
                                                                   const optimaru::Score&) {
                callback(step, levelScore(calculator));
            };
        }
        optimaru::Solver<VehicleRoutePlan> engine(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, groups);
        engine.solve(plan, calculator);
    }

    // Refresh the derived fields (vehicleIndex / arrivalTime) on the best
    // solution — the plugin components derive their own chain and never write
    // these — then score it with the caller's constraint assembly, leaving the
    // calculator primed on it so constraint_totals() explains exactly this
    // score. The three levels come straight from the calculator's
    // accumulators (levelScore() above), like every on_new_best report.
    ScoreCalculator::updateShadowVariables(plan);
    calculator.rebuild(plan);
    calculator.score();
    plan.score = levelScore(calculator);
}

void Solver::solve(VehicleRoutePlan& plan, const CalculatorFactory& makeCalculator) {
    // Refused before a calculator is made or a start runs.
    checkVisitGroups(plan);
    checkProfileVisits(plan);
    checkSchedulesAndLoads(plan);
    optimaru::check_config(config_);
    // Nothing to search in an empty plan: one start scores it.
    const bool empty = plan.visits.empty() || plan.vehicles.empty();
    const int starts = empty ? 1 : std::max(1, config_.parallel_solver_count);
    std::vector<std::unique_ptr<optimaru::DecomposedObjective<VehicleRoutePlan>>> calculators;
    calculators.reserve(static_cast<std::size_t>(starts));
    for (int start = 0; start < starts; ++start) {
        calculators.push_back(makeCalculator());
        if (!calculators.back())
            throw std::invalid_argument("makeCalculator returned no calculator");
    }
    // Each start is the single-start solve on its copy of the plan and its own
    // calculator; solve_parallel_starts keeps the copy with the best
    // plan.score, which that solve stores from its calculator's three levels.
    const auto solveOne = [&calculators](const Config& config, VehicleRoutePlan& candidate,
                                         int start) {
        Solver(config).solve(candidate, *calculators[static_cast<std::size_t>(start)]);
    };
    if (starts == 1) {
        solveOne(config_, plan, 0);
        return;
    }
    optimaru::solve_parallel_starts(config_, plan, solveOne);
}

Score calculateScore(VehicleRoutePlan& plan) {
    checkVisitGroups(plan);
    checkProfileVisits(plan);
    checkSchedulesAndLoads(plan);
    if (!needsConstraintAssembly(plan)) return ScoreCalculator::score(plan);
    // As solve(plan) ends on a plan the core constraints do not price: the derived fields, then the
    // three levels of the default assembly.
    ScoreCalculator::updateShadowVariables(plan);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    calculator.score();
    plan.score = levelScore(calculator);
    return plan.score;
}

}  // namespace vrp
