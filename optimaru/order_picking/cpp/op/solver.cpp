#include "op/solver.hpp"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "op/model/layout.hpp"
#include "op/constraints.hpp"
#include "op/move/custom/order_consolidate_move.hpp"
#include "op/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("op/ext/moves.hpp")
#include "op/ext/moves.hpp"
#endif

namespace op {

namespace {

// The engine's settings for a solve, for both solve() overloads.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const OrderPickingSolution& solution) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;
    optimaru::set_late_acceptance(
            engineConfig.acceptance, config.history_length,
            std::clamp<std::size_t>(4 * solution.pickTasks.size(), 200, 1600));
    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;

    // Move partners by walking distance (Config::distance_nearby), read from a snapshot of the
    // layout and the pick locations.
    if (config.distance_nearby) {
        // The copy shares the solve's distance table and keeps it alive as long as these settings.
        auto warehouse = std::make_shared<const Warehouse>(solution.warehouse);
        auto locations = std::make_shared<std::vector<WarehouseLocation>>();
        locations->reserve(solution.pickTasks.size());
        for (const PickTask& task : solution.pickTasks) locations->push_back(task.location);
        engineConfig.selection.nearby.distance = [warehouse, locations](int a, int b) {
            return static_cast<double>(
                    calculateDistance(*warehouse, (*locations)[a], (*locations)[b]));
        };
        engineConfig.selection.nearby.size =
                std::max(1, std::min(config.distance_nearby_size,
                                     static_cast<int>(solution.pickTasks.size()) - 1));
        engineConfig.selection.nearby.probability = config.distance_nearby_probability;
    }

    return engineConfig;
}

}  // namespace

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
static void registerMoves(optimaru::Solver<OrderPickingSolution>& engine,
                          const Solver::Config& config, const DecomposedCalculator& calculator) {
    // Null when the caller's assembly has none of the four components that keep the tables.
    const auto* loads = calculator.shared_context<detail::TrolleyLoads>();
    if (config.order_consolidate_moves && loads != nullptr) {
        engine.add_move_operator(std::make_unique<OrderConsolidateMove>(loads));
    }
}

void Solver::solve(OrderPickingSolution& solution) {
    checkLayout(solution);
    if (solution.trolleys.empty() || solution.pickTasks.empty()) {
        ScoreCalculator::score(solution);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: the order-consolidation move reads its own
    // start's calculator.
    if (config_.parallel_solver_count > 1) {
        {
            // One distance table for every start; the candidates are copies that share it.
            const ActiveDistances distances(solution);
            optimaru::solve_parallel_starts(
                    config_, solution,
                    [](const Config& config, OrderPickingSolution& candidate, int) {
                        Solver worker(config);
                        worker.solve(candidate);
                    });
        }
        // As below: a full recompute off the layout.
        solution.score = ScoreCalculator::score(solution);
        return;
    }

    {
        // Every distance of the search is a lookup in the solve's table.
        const ActiveDistances distances(solution);
        optimaru::Settings engineConfig = buildEngineConfig(config_, solution);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        optimaru::Solver<OrderPickingSolution> engine(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, calculator);
        engine.solve(solution, calculator);
    }

    // The final score: a full recompute on the best solution, off the layout and not the solve's
    // table. It also refreshes the derived fields.
    solution.score = ScoreCalculator::score(solution);
}

void Solver::solve(OrderPickingSolution& solution,
                   optimaru::DecomposedObjective<OrderPickingSolution>& calculator) {
    optimaru::check_config(config_);
    checkLayout(solution);
    if (!solution.pickTasks.empty() && !solution.trolleys.empty()) {
        const ActiveDistances distances(solution);
        optimaru::Solver<OrderPickingSolution> engine(buildEngineConfig(config_, solution));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, calculator);
        engine.solve(solution, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    ScoreCalculator::updateShadowVariables(solution);
    calculator.rebuild(solution);
    solution.score = calculator.score();
}

}  // namespace op
