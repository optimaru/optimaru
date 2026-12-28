#include "bs/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "bs/accept/reheating_late_acceptance.hpp"
#include "bs/constraints.hpp"
#include "bs/construct/construction.hpp"
#include "bs/model/pricing.hpp"
#include "bs/score/calculation/score_calculator.hpp"
#include "bs/move/custom/close_box_move.hpp"
#include "bs/move/custom/open_box_move.hpp"
#include "bs/move/custom/swap_box_move.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("bs/ext/moves.hpp")
#include "bs/ext/moves.hpp"
#endif

namespace bs {

namespace {

// Checks the problem, clears the boxes unless it is a warm start, and refuses what no assignment
// can make feasible.
void prepareSolve(BoxSizingProblem& problem) {
    ScoreCalculator::prepare(problem);
    ScoreCalculator::requireSolvable(problem);
    if (!problem.warmStart) {
        for (Parcel& parcel : problem.parcels) parcel.box = -1;  // a plain solve ignores them
    }
    problem.warmStart = false;  // a seed is used once
}

// The prices of the caller's assembly: the weights of its voidVolumeCost, boxCost, boardAreaCost,
// shippingCost and boxTypeCost, summed over repeated picks. Level, exponent and offset are ignored:
// they change how a step is judged, not which one is proposed. With none of the first four picked,
// the smaller box comes first.
Pricing pricingOf(const optimaru::DecomposedObjective<BoxSizingProblem>& calculator,
                  const BoxSizingProblem& problem) {
    Pricing pricing{0.0, 0.0, 0.0, 0.0, 0.0};
    for (const auto& constraint : calculator.unit_constraint_list()) {
        if (constraint->name == "voidVolumeCost") pricing.voidWeight += constraint->weight;
        if (constraint->name == "boxCost") pricing.costWeight += constraint->weight;
        if (constraint->name == "boardAreaCost") pricing.boardWeight += constraint->weight;
        if (constraint->name == "shippingCost") pricing.shippingWeight += constraint->weight;
    }
    for (const auto& constraint : calculator.global_constraint_list()) {
        if (constraint->name == "boxTypeCost") pricing.typeWeight += constraint->weight;
    }
    const bool shipping = pricing.shippingWeight != 0.0 && !problem.rateTables.empty();
    if (pricing.voidWeight == 0.0 && pricing.costWeight == 0.0 && pricing.boardWeight == 0.0 &&
        !shipping) {
        pricing.voidWeight = 1.0;
    }
    return pricing;
}

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<BoxSizingProblem>& engine, const Solver::Config& config,
                   const BoxSizingProblem& problem,
                   const std::shared_ptr<const BoxRanking>& ranking) {
    if (problem.boxCount() < 2) return;  // one candidate: nothing to decide
    if (config.close_box_moves) engine.add_move_operator(std::make_unique<CloseBoxMove>(ranking));
    if (config.open_box_moves) engine.add_move_operator(std::make_unique<OpenBoxMove>(ranking));
    if (config.swap_box_moves) engine.add_move_operator(std::make_unique<SwapBoxMove>(ranking));
}

// The search of both solve() overloads, on the default assembly or the caller's. constructGreedy
// has already placed every parcel.
void runEngine(const Solver::Config& config, BoxSizingProblem& problem,
               optimaru::Objective<BoxSizingProblem>& calculator,
               const std::shared_ptr<const BoxRanking>& ranking, bool built) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Built by constructGreedy, not given by the caller, so the construction portfolio
    // (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = built;
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.boxes.size(), 100, 800);
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    // The ruin operators take turns evenly; the defaults were tuned with this.
    engineConfig.ruin_recreate.selection_type = optimaru::SelectionScheme::Uniform;

    const std::size_t historyLength = engineConfig.acceptance.history_length;
    optimaru::Solver<BoxSizingProblem> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    // From the greedy construction, plain late acceptance only descends.
    if (config.reheat) {
        engine.set_acceptor_factory([historyLength](const Score& initial) {
            return std::make_unique<ReheatingLateAcceptance>(historyLength, initial);
        });
    }
    registerMoves(engine, config, problem, ranking);
    engine.solve(problem, calculator);
}

// One start on a prepared problem, on the default assembly.
void searchOneStart(const Solver::Config& config, BoxSizingProblem& problem) {
    const auto ranking = std::make_shared<const BoxRanking>(BoxRanking::of(problem, Pricing{}));
    const bool built = optimaru::nothing_placed(problem);
    constructGreedy(problem, *ranking);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    runEngine(config, problem, calculator, ranking, built);
    // The final score: a full recompute, equal to the default assembly's.
    problem.score = ScoreCalculator::score(problem);
}

}  // namespace

void Solver::solve(BoxSizingProblem& problem) {
    optimaru::check_config(config_);
    prepareSolve(problem);
    if (problem.parcels.empty()) {
        ScoreCalculator::score(problem);
        return;
    }

    // Parallel starts of this solver, not the engine's: CloseBoxMove and the others have state and
    // are registered per engine, so the engine's worker threads would not have them. Every start
    // has the same construction and its own seed.
    optimaru::solve_parallel_starts(config_, problem,
                                    [](const Config& config, BoxSizingProblem& candidate, int) {
                                        searchOneStart(config, candidate);
                                    });
}

void Solver::solve(BoxSizingProblem& problem,
                   optimaru::DecomposedObjective<BoxSizingProblem>& calculator) {
    optimaru::check_config(config_);
    prepareSolve(problem);
    if (!problem.parcels.empty()) {
        const auto ranking = std::make_shared<const BoxRanking>(
                BoxRanking::of(problem, pricingOf(calculator, problem)));
        const bool built = optimaru::nothing_placed(problem);
        constructGreedy(problem, *ranking);
        runEngine(config_, problem, calculator, ranking, built);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace bs
