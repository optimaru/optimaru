#include "bp/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

#include "bp/constraints.hpp"
#include "bp/construct/construction.hpp"
#include "bp/accept/fill_late_acceptance.hpp"
#include "bp/move/custom/moves.hpp"
#include "bp/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("bp/ext/moves.hpp")
#include "bp/ext/moves.hpp"
#endif

namespace bp {

namespace {

void validate(const BinPackingProblem& problem) {
    if (problem.binCapacity <= 0) throw std::invalid_argument("bin_capacity must be positive");
    std::unordered_set<std::string> ids;
    for (const Item& item : problem.items) {
        if (!ids.insert(item.id).second) throw std::invalid_argument("item ids must be unique");
    }
    for (const Item& item : problem.items) {
        if (item.weight <= 0) throw std::invalid_argument("item weights must be positive");
    }
}

// Checks the problem, clears the input bins unless it is a warm start and builds the lookups.
void prepareSolve(BinPackingProblem& problem) {
    validate(problem);
    if (!problem.warmStart) {
        for (Item& item : problem.items) item.bin = -1;  // a plain solve ignores the input bins
    }
    ScoreCalculator::prepare(problem);
}

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<BinPackingProblem>& engine, const Solver::Config& config,
                   const BinPackingProblem& problem) {
    if (config.empty_bin_moves && problem.itemCount() >= 2)
        engine.add_move_operator(std::make_unique<EmptyBinMove>(config.empty_bin_candidates));
    if (config.repack_moves && problem.itemCount() >= 2) {
        engine.add_move_operator(std::make_unique<RepackMove>(config.empty_bin_candidates,
                                                              config.repack_partner_bins));
    }
    if (config.trade_moves && problem.itemCount() >= 2)
        engine.add_move_operator(std::make_unique<TradeMove>(config.empty_bin_candidates));
    if (config.separate_moves && problem.itemCount() >= 2)
        engine.add_move_operator(std::make_unique<SeparateMove>());
}

// The search of both solve() overloads, on the default assembly or the caller's. The construction
// has already placed every item.
void runEngine(const Solver::Config& config, BinPackingProblem& problem,
               optimaru::Objective<BinPackingProblem>& calculator, bool built) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Built by constructBins, so the construction portfolio (construct/construction_extension.hpp)
    // may replace it.
    engineConfig.construction.prebuilt = built;
    // 0 = scaled with the instance.
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.items.size(), 400, 3200);
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    engineConfig.strategies.descent_weight = config.descent_weight;

    // A change move draws the bin of a random other item (-1 = the engine's uniform draw over all n
    // bins). The engine solves in place, so `problem` is the working solution here.
    if (config.value_recommender_probability > 0.0 && problem.itemCount() >= 2) {
        const BinPackingProblem& live = problem;
        const double p = config.value_recommender_probability;
        engineConfig.selection.value_hint = [&live, p](std::mt19937_64& rng, int item) -> int {
            if (optimaru::random_unit(rng) >= p) return -1;
            const auto n = static_cast<std::uint64_t>(live.items.size());
            int other = static_cast<int>(rng() % (n - 1));
            if (other >= item) ++other;    // never the item itself
            return live.items[other].bin;  // may be -1 inside a ruin: uniform
        };
    }

    const std::size_t historyLength = engineConfig.acceptance.history_length;
    optimaru::Solver<BinPackingProblem> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    // Reads this start's own problem, so every start needs its own engine (solve_parallel_starts
    // below); the engine's multi-start would give all its copies this one. It takes the place of
    // the configured acceptance and history_growth, neither of which a caller can choose here.
    if (config.fill_tie_break) {
        const BinPackingProblem& live = problem;
        engine.set_acceptor_factory([&live, historyLength](const Score& initial) {
            return std::make_unique<FillLateAcceptance>(historyLength, initial, live);
        });
    }
    registerMoves(engine, config, problem);
    engine.solve(problem, calculator);
}

// Relabels the bins 0..k-1, unless a constraint compares bin numbers (disruption_cost) and the
// score would change. The tolerance is for fractions summed in another order.
void compactIfNeutral(BinPackingProblem& problem,
                      optimaru::Objective<BinPackingProblem>& calculator) {
    calculator.rebuild(problem);
    const Score before = calculator.score();
    const std::vector<int> labels = problem.assignment();
    compactBins(problem);
    calculator.rebuild(problem);
    const Score after = calculator.score();
    const double tolerance = 1e-9 * std::max(1.0, std::abs(before.soft));
    if (after.hard != before.hard || std::abs(after.soft - before.soft) > tolerance)
        problem.setAssignment(labels);
}

// Heaviest first. Start i > 0 shuffles the items of equal weight, unless the run is seeded.
std::vector<int> constructionOrder(const Solver::Config& config, const BinPackingProblem& problem) {
    if (config.start_index == 0 || !optimaru::nothing_placed(problem))
        return descendingOrder(problem);
    std::mt19937_64 rng(config.seed);
    return tieShuffledOrder(problem, rng);
}

// One start on a prepared problem, for both solve() overloads.
void searchOneStart(const Solver::Config& config, BinPackingProblem& problem,
                    optimaru::Objective<BinPackingProblem>& calculator) {
    const bool built = optimaru::nothing_placed(problem);
    constructBins(problem, constructionOrder(config, problem));
    const std::vector<int> start = problem.assignment();
    runEngine(config, problem, calculator, built);
    // A caller's start keeps its bin numbers, and so does a construction the search did not
    // improve.
    if (built && problem.assignment() != start) compactIfNeutral(problem, calculator);
}

}  // namespace

void Solver::solve(BinPackingProblem& problem) {
    optimaru::check_config(config_);
    prepareSolve(problem);
    problem.warmStart = false;  // a seed is used once
    if (problem.items.empty()) {
        ScoreCalculator::score(problem);
        return;
    }

    // Parallel starts of this solver, not the engine's: the custom moves have state and are
    // registered per engine, so the engine's worker threads would not have them.
    optimaru::solve_parallel_starts(config_, problem,
                                    [](const Config& config, BinPackingProblem& candidate, int) {
                                        DecomposedCalculator calculator;
                                        addDefaultConstraints(calculator);
                                        searchOneStart(config, candidate, calculator);
                                        // The final score: a full recompute, equal to the default
                                        // assembly's.
                                        candidate.score = ScoreCalculator::score(candidate);
                                    });
}

void Solver::solve(BinPackingProblem& problem,
                   optimaru::DecomposedObjective<BinPackingProblem>& calculator) {
    optimaru::check_config(config_);
    prepareSolve(problem);
    problem.warmStart = false;  // a seed is used once
    if (!problem.items.empty()) searchOneStart(config_, problem, calculator);

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace bp
