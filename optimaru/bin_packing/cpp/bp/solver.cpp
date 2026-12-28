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

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("bp/ext/moves.hpp")
#include "bp/ext/moves.hpp"
#endif

namespace bp {

namespace {

// The problem checks, in a fixed order and wording.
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

// Validates, drops the input bins of a plain solve and builds the derived
// lookups. Leaves the problem ready for constructBins.
void prepareSolve(BinPackingProblem& problem) {
    validate(problem);
    if (!problem.warmStart) {
        for (Item& item : problem.items) item.bin = -1;  // a plain solve ignores the input bins
    }
    ScoreCalculator::prepare(problem);
}

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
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

// Shared engine wiring for both solve() overloads: late-acceptance local
// search (+ ALNS kicks), plus the domain's macro moves (bp/move/custom/moves.hpp), its
// rule for steps that keep the score (bp/accept/fill_late_acceptance.hpp) and
// value recommender, driven by the constraint assembly: the default one or the
// caller's. The engine's construction heuristic
// finds nothing left to place: constructBins assigned every item.
void runEngine(const Solver::Config& config, BinPackingProblem& problem,
               optimaru::Objective<BinPackingProblem>& calculator, bool built) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Built by constructBins, not seeded by the caller: the construction
    // portfolio (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = built;
    // history_length 0 = auto-scale with the instance (see Config).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.items.size(), 400, 3200);
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    engineConfig.strategies.descent_weight = config.descent_weight;

    // Guided change-move targets: the bin of a uniformly drawn other item (a
    // bin in use; -1 falls back to the engine's uniform draw over all n
    // bins). The engine solves in place, so the problem captured here IS the
    // working solution and the recommender reads the live bins.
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
    // Late acceptance that compares equal scores by how full the bins are.
    // The engine solves in place, so the acceptor reads the working solution.
    // A caller's acceptor takes the place of the configured rule and of
    // history_growth: bin packing lets the caller choose neither, and one
    // that ever does has to leave this factory out for any rule but plain
    // late acceptance. The factory reads this start's own problem, which is
    // right as long as every start has its own engine (solve_parallel_starts
    // above): the engine's multi-start would hand one factory to the copies
    // it solves, and every acceptor would read the caller's packing.
    if (config.fill_tie_break) {
        const BinPackingProblem& live = problem;
        engine.set_acceptor_factory([&live, historyLength](const Score& initial) {
            return std::make_unique<FillLateAcceptance>(historyLength, initial, live);
        });
    }
    registerMoves(engine, config, problem);
    engine.solve(problem, calculator);
}

// Relabels the bins 0..k-1, unless a constraint of the caller's compares bin
// numbers (disruption_cost's reference): then the score changes with the
// labels, and the bins keep theirs. The tolerance is for sums of fractions
// added up in another order.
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

// The order the construction takes the items in: the heaviest first. Start
// i > 0 (Config::start_index) shuffles the items of equal weight, with an rng of
// its own seed, unless the run is seeded.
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
    // A caller's start keeps its bin numbers, and so does a start the search left as it was.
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

    // Independent parallel starts of this solver's own construction and
    // search. The engine's multi-start cannot be used: a registered custom
    // operator like EmptyBinMove is per-Solver and stateful, so it would
    // silently vanish in the worker threads.
    optimaru::solve_parallel_starts(config_, problem,
                                    [](const Config& config, BinPackingProblem& candidate, int) {
                                        DecomposedCalculator calculator;
                                        addDefaultConstraints(calculator);
                                        searchOneStart(config, candidate, calculator);
                                        // The final score: the full recompute, which scores the
                                        // default constraints exactly as the default assembly does.
                                        candidate.score = ScoreCalculator::score(candidate);
                                    });
}

void Solver::solve(BinPackingProblem& problem,
                   optimaru::DecomposedObjective<BinPackingProblem>& calculator) {
    optimaru::check_config(config_);
    prepareSolve(problem);
    problem.warmStart = false;  // a seed is used once
    if (!problem.items.empty()) searchOneStart(config_, problem, calculator);

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace bp
