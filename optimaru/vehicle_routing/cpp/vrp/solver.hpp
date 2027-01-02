#ifndef VRP_SOLVER_HPP
#define VRP_SOLVER_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solver_config.hpp"
#include "vrp/catalog/moves.hpp"
#include "vrp/model/domain.hpp"

namespace vrp {

class VisitGroups;

// Solves a route plan with optimaru::Solver: a cheapest insertion, then local search with ruin and
// recreate.
//
// A visit left out of every route is unassigned, an element of the plan's extra list (see
// VehicleRoutePlan). On a plan with visit groups, the groups are placed whole before the engine's
// construction, and group operators move them as one unit (vrp/move/custom/group_moves.hpp); these
// never put a visit on a vehicle that forbids it.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(60000 / visit count,
    // 100, 400). target_score {0, kNoLevelFloor, kNoLevelFloor} stops at the first feasible
    // solution, which may still leave visits unassigned: kNoLevelFloor on medium or soft lifts the
    // floor of both (toEngineScoreLimit). on_new_best gets the same three levels as the final
    // plan.score, read before medium is folded into soft, so that a soft of 10^9 or more stays
    // soft.
    struct Config : optimaru::SolverConfigBase<Score>,
                    optimaru::RuinRecreateConfig,
                    optimaru::AcceptanceConfig {
        // The kick of a stalled search is off: on a tightly loaded fleet the search does not find
        // its way back from the kicked solution. Ruin and recreate still runs as an ordinary move
        // (ruin_recreate_as_move_weight).
        Config() { ruin_recreate = false; }

        // Construct the visits with the tightest window and the largest demand first; false = input
        // order.
        bool first_fit_decreasing = true;

        // Relative weights of the small moves; 0 turns one off.
        double relocate_weight = 0.4;
        double list_swap_weight = 0.2;
        double two_opt_weight = 0.15;
        double or_opt_weight = 0.15;
        // 2-opt* (tail swap): exchanges the tails of two routes, which moves load between vehicles
        // without an infeasible step in between.
        double tail_swap_weight = 0.1;
        // CROSS-exchange: swaps a run of visits in one route with a run in another. Off by default.
        double cross_exchange_weight = 0.0;
        int cross_exchange_max_run = 3;

        // Shares of all steps. They are small because each of these moves costs far more than a
        // small move. The search adapts them within half to twice the value given here
        // (MoveSelectionSettings::adaptation, set in solver.cpp).
        double ruin_recreate_as_move_weight = 0.05;
        int ruin_recreate_as_move_max_ruin = 12;
        // Best-improvement descent over the exchange, 2-opt, 2-opt* and CROSS moves around a nearby
        // route pair (granular search, Toth & Vigo 2003).
        double descent_weight = 0.03;
        int descent_max_sweeps = 4;
        bool granular_descent = true;
        int granular_descent_max_segment = 2;
        int granular_descent_candidate_routes = 4;
        // Empties the smallest route into the others in one move. Single relocations do not get
        // there: the depot legs are saved only when the last visit leaves.
        double route_elimination_weight = 0.10;
        int route_elimination_max_size = 12;
        // Inserts an unassigned visit (or takes the best relocation on soft even if infeasible) and
        // repairs the overload or lateness with relocations and swaps, as one move. It finds the
        // shifts of slack that a tightly loaded fleet needs.
        double ejection_chain_weight = 0.05;
        int ejection_chain_max_steps = 24;
        int ejection_chain_candidate_lists = 4;
        // Score evaluations one chain may use.
        std::int64_t ejection_chain_max_evaluations = 50000;

        // Iterated local search as one move: ruin a few visits, repair, then descend around their
        // nearby neighbors until the touched routes are locally optimal. The acceptance rule
        // judges the result. 0 = off. The defaults are tuned on CVRPLIB Set X.
        double iterated_local_search_weight = 0.05;
        int iterated_local_search_min_ruin = 2;
        int iterated_local_search_max_ruin = 8;
        int iterated_local_search_max_segment = 1;
        std::int64_t iterated_local_search_max_evaluations = 5000000;
        // Examine only the visits next to a change again (StrategySettings).
        bool iterated_local_search_near = true;

        // Takes a visit group out, alone or with up to group_ruin_max_visits more visits (nearby
        // ones or other groups), and puts each unit back whole at its cheapest feasible place. Only
        // registered for a plan with groups.
        bool group_ruin_recreate = true;
        int group_ruin_max_visits = 30;

        // How the search chooses the next ruin operator.
        optimaru::SelectionScheme ruin_recreate_selection_type =
                optimaru::SelectionScheme::RouletteWheel;
        std::int64_t ruin_recreate_selection_segment_length = 100;
        double ruin_recreate_selection_alpha = 0.05;

        // Ruin operators beside random, related and worst.
        bool sisr_ruin = true;
        bool route_ruin = true;
        int sisr_max_string_removals = 3;
        int sisr_max_string_size = 12;

        // Repair: regret-k insertion for k >= 2, else greedy; blink_rate is the probability of
        // skipping a place.
        int regret_k = 3;
        double blink_rate = 0.01;

        // Draw move partners and repair places from the visits nearest by driving time. The
        // ejection chain and the iterated local search need it: without it they decline every draw
        // and waste their share of the steps.
        bool driving_time_nearby = true;
        // The neighbors per visit.
        int driving_time_nearby_size = 25;
        double driving_time_nearby_probability = 1.0;
        // Time windows in the nearby lists (vrp/model/nearby.hpp): neighbors are ranked by driving
        // time + wait_weight * least wait + late_weight * least lateness between the two visits,
        // the nearer of both directions. 0, negative or NaN = that part is off. On instances from
        // 600 visits up, 0.02 and 1 gave better routes.
        double driving_time_nearby_wait_weight = 0.0;
        double driving_time_nearby_late_weight = 0.0;

        // Let the search pass through plans that break a hard constraint, at an adaptive price
        // (AcceptanceSettings::adaptive_penalty). The best plan is still chosen hard before soft.
        bool adaptive_penalty = false;

        // The moves of move/custom/*_move.hpp, each with its own switch:
        // own_moves.on<SomeMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place on the default constraints: writes the routes, plan.unassignedVisitIndices,
    // the derived fields and plan.score.
    void solve(VehicleRoutePlan& plan);

    // The same solve, scored by the caller's assembly (vrp/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains plan.score. One start only:
    // parallel_solver_count is ignored. A plan with forbidden or preferred visits needs its
    // assembly passed through withAlwaysOnConstraints() first, because only the given components
    // are scored.
    void solve(VehicleRoutePlan& plan, optimaru::DecomposedObjective<VehicleRoutePlan>& calculator);

    // Builds the calculator of one start.
    using CalculatorFactory =
            std::function<std::unique_ptr<optimaru::DecomposedObjective<VehicleRoutePlan>>()>;

    // The solve above on parallel_solver_count independent starts (seeds seed, seed + 1, ...), each
    // with its own calculator. The best plan.score wins, the lowest start on ties. `makeCalculator`
    // runs once per start on the calling thread, before any start, so it may read state that is not
    // thread-safe. on_new_best reports the first start only, and a start that reaches the target
    // stops the others.
    void solve(VehicleRoutePlan& plan, const CalculatorFactory& makeCalculator);

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const VehicleRoutePlan& plan;  // the groups are placed, other visits may wait
    const std::shared_ptr<const VisitGroups>& groups;  // move/custom/visit_insertion.hpp
};

// Checks the groups and orders: no group index below -1, a visit comes after visits of its own
// group only (each named once, never itself), no cycle, and pickupVisitIndex is -1 or one of the
// visits it comes after. Throws std::invalid_argument.
void checkVisitGroups(const VehicleRoutePlan& plan);

// Checks the profile visits: every Vehicle::profileVisitsIndex is -1 or an entry of
// plan.profileVisits, and the entry's two lists hold visit indices in strictly increasing order,
// none in both. Throws std::invalid_argument.
void checkProfileVisits(const VehicleRoutePlan& plan);

// Checks the indices and quantities; checkSchedulesAndLoads runs it first. Throws
// std::invalid_argument unless:
//
// - every profile has one driving-seconds and one driving-meters matrix, square over the locations;
// - every index names something that exists (an endLocationIndex may be -1);
// - no capacity, demand or service duration is below 0 (the lateness previews take a route's finish
//   time as its latest) and no unassignedPenaltyMinutes below -1;
// - every vehicle and every visit has its own id, because results are read by id.
void checkIndicesAndQuantities(const VehicleRoutePlan& plan);

// Checks the time windows, breaks, capacity dimensions, reload stops and backhauls. Throws
// std::invalid_argument unless:
//
// - a visit's windows are in time order without overlap, each starting no later than it ends;
// - a break starts no later than its latestStart, lasts >= 0 s and is no earlier than the break
//   before it;
// - every vehicle lists the same number of capacities, and no visit more demands than that;
// - a reload stop has no demand, demands, group, visits it comes after or pickup;
// - a backhaul is no reload stop, has no pickup and is no other visit's pickup.
//
// Sets oneWindowEach and loadProfiles, and minStartTime and maxEndTime of a visit with windows to
// the first start and the last end.
void checkSchedulesAndLoads(VehicleRoutePlan& plan);

// What every solve and score does first: checkVisitGroups, checkProfileVisits and
// checkSchedulesAndLoads, in this order. So it also sets the derived fields that the last one
// names.
void preparePlan(VehicleRoutePlan& plan);

// Scores the plan as it stands on the default constraints: refreshes the derived fields and stores
// plan.score. Throws std::invalid_argument for what solve() refuses.
Score calculateScore(VehicleRoutePlan& plan);

}  // namespace vrp

#endif  // VRP_SOLVER_HPP
