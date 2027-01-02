#ifndef PDP_SOLVER_HPP
#define PDP_SOLVER_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

#include "pdp/catalog/moves.hpp"
#include "pdp/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/solver_config.hpp"

namespace pdp {

class RequestGroups;

// Solves a pickup-and-delivery plan with optimaru::Solver, with operators whose unit is the request
// instead of the stop:
//
//   * request moves (pdp/move/custom/request_moves.hpp): requestRuinRecreate takes requests out and
//     puts each back at its cheapest feasible pair of slots; bundleRelocate and bundleExchange
//     carry several requests between two routes. They do most of the improving.
//   * PairRelocateMove: repairs requests with a broken pair, which the engine's moves of single
//     stops leave behind, and routes or unassigns a whole request.
//   * PairRuin: ruins whole requests in the kick.
//
// The construction and the request moves place a group (Delivery::groupIndex) as one unit. No
// request operator places a request on a vehicle that forbids it.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(4 * stop count, 200,
    // 1600) up to 60 stops, 5 above. on_new_best gets the same three levels as the final
    // plan.score.
    struct Config : optimaru::SolverConfigBase<Score>,
                    optimaru::RuinRecreateConfig,
                    optimaru::AcceptanceConfig {
        // Different from the shared defaults: a kick ruins up to 40% (shared: 30%), and the rewards
        // are {3, 2, 1, 0.5} (shared: {33, 9, 3, 0}).
        Config() {
            ruin_recreate_max_ruin_fraction = 0.40;
            ruin_recreate_rewards = {3.0, 2.0, 1.0, 0.5};
        }

        // Construct the requests with the tightest window and the largest demand first; false =
        // input order.
        bool first_fit_decreasing = true;
        // Construct whole requests by cheapest feasible insertion. The engine's own construction
        // places single stops and leaves broken pairs on larger instances.
        bool pair_construction_heuristic = true;

        // Relative weights of the small moves. Most moves of a single stop break a pair, so
        // relocate and swap have less weight than in vehicle routing; 2-opt and or-opt improve the
        // order within a route.
        double relocate_weight = 0.15;
        double list_swap_weight = 0.1;
        double two_opt_weight = 0.35;
        double or_opt_weight = 0.3;
        double tail_swap_weight = 0.1;
        double cross_exchange_weight = 0.0;
        int cross_exchange_max_run = 3;

        // PairExchangeMove takes too many steps on small instances. Only with at least this many
        // stops; 0 = always.
        int pair_exchange_min_nodes = 300;
        // PairRelocateMove: the share of its moves that repair a broken request, when one is
        // found.
        double pair_repair_probability = 0.7;
        // The share of its other moves that unassign the request.
        double pair_assignment_probability = 0.1;

        // requestRuinRecreate: takes up to request_ruin_max_requests requests out and puts each
        // back at its cheapest feasible pair of slots, in random order or by regret_k, with
        // blink_rate. A request brings its whole group, which can take the count past the setting.
        bool request_ruin_recreate = true;
        int request_ruin_max_requests = 20;
        // bundleRelocate and bundleExchange: move up to bundle_max_requests requests of one route
        // to another together, or swap two such bundles. A group counts as one request.
        bool bundle_moves = true;
        int bundle_max_requests = 3;

        // Ruin whole requests in the kick.
        bool pair_ruin = true;
        // Shares of all steps, 0 = off: these strategies of the engine move single stops, so they
        // are off here.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;
        double descent_weight = 0.0;
        int descent_max_sweeps = 4;
        double route_elimination_weight = 0.0;
        int route_elimination_max_size = 12;
        optimaru::SelectionScheme ruin_recreate_selection_type =
                optimaru::SelectionScheme::RouletteWheel;
        std::int64_t ruin_recreate_selection_segment_length = 100;
        double ruin_recreate_selection_alpha = 0.05;
        bool sisr_ruin = true;
        bool route_ruin = true;
        int sisr_max_string_removals = 3;
        int sisr_max_string_size = 12;
        int regret_k = 3;
        double blink_rate = 0.01;

        bool driving_time_nearby = true;
        int driving_time_nearby_size = 20;
        double driving_time_nearby_probability = 0.8;

        // The moves of move/custom/*_move.hpp, each with its own switch:
        // own_moves.on<PairRelocateMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place on the default constraints: writes the routes, plan.unassignedNodeIndices,
    // the derived fields and plan.score.
    void solve(PdpRoutePlan& plan);

    // The same solve, scored by the caller's assembly (pdp/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains plan.score. One start only:
    // parallel_solver_count is ignored. A plan with forbidden or preferred requests needs its
    // assembly passed through withAlwaysOnConstraints() first, because only the given components
    // are scored.
    void solve(PdpRoutePlan& plan, optimaru::DecomposedObjective<PdpRoutePlan>& calculator);

    // Builds the calculator of one start.
    using CalculatorFactory =
            std::function<std::unique_ptr<optimaru::DecomposedObjective<PdpRoutePlan>>()>;

    // The solve above on parallel_solver_count independent starts (seeds seed, seed + 1, ...), each
    // with its own calculator. The best plan.score wins, the lowest start on ties. `makeCalculator`
    // runs once per start on the calling thread, before any start, so it may read state that is not
    // thread-safe. on_new_best reports the first start only, and a start that reaches the target
    // stops the others.
    void solve(PdpRoutePlan& plan, const CalculatorFactory& makeCalculator);

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const PdpRoutePlan& plan;                            // after the construction
    const std::shared_ptr<const RequestGroups>& groups;  // move/custom/request_insertion.hpp
};

// Checks the indices; checkProfileRequestIndices runs it first. Throws std::invalid_argument
// unless:
//
// - every profile has one driving-seconds and one driving-meters matrix, square over the locations;
// - every index names something that exists (an endLocationIndex may be -1), in the vehicles,
//   stops, requests, routes, pinned stops and unassigned stops;
// - every vehicle, request and stop has its own id, because results are read by id.
void checkIndices(const PdpRoutePlan& plan);

// The index part of checkProfileRequests below, after checkIndices. calculateScore runs only this
// part.
void checkProfileRequestIndices(const PdpRoutePlan& plan);

// Checks the profile requests: every Vehicle::profileRequestsIndex is -1 or an entry of
// plan.profileRequests, the entry's two lists hold request indices in strictly increasing order,
// none in both, and no request is bound (requiredVehicleIndex) or pinned to a vehicle that forbids
// it. Throws std::invalid_argument. Every solve runs it.
void checkProfileRequests(const PdpRoutePlan& plan);

// Scores the plan as it stands on the default constraints: refreshes the derived fields and stores
// plan.score. Throws std::invalid_argument for bad indices (checkProfileRequestIndices). Everything
// else that solve() refuses is scored as it stands: a required vehicle out of range, a group bound
// to two vehicles, a request bound to a vehicle that forbids it.
Score calculateScore(PdpRoutePlan& plan);

}  // namespace pdp

#endif  // PDP_SOLVER_HPP
