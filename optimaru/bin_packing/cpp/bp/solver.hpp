#ifndef BP_SOLVER_HPP
#define BP_SOLVER_HPP

#include <utility>

#include "bp/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace bp {

// Solves a packing with optimaru::Solver: the default constraints, best-fit decreasing
// (construction.hpp), the moves below and a tie-break between equal scores
// (fill_late_acceptance.hpp).
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * itemCount, 400,
    // 3200). Parallel start i > 0 constructs with the items of equal weight shuffled; a seed is
    // completed the same way in every start.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule; one costs
        // ~ruinCount * n evaluations. 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that a change move draws the new bin as the bin of a random other item
        // instead of uniformly over all n bins, most of which are empty in a good packing. 0 = off.
        double value_recommender_probability = 0.5;

        // Weight of the best-improvement descent. 0 = off.
        double descent_weight = 0.0;

        // The share of the steps left by the built-in strategies that the custom moves that are on
        // and the small moves (change, swap) divide equally; the small moves have the rest too. 1:
        // with the three moves on by default, each is drawn on a quarter of those steps.
        double custom_move_probability = 1.0;

        // EmptyBinMove: empty one light bin in a single move.
        bool empty_bin_moves = true;
        // EmptyBinMove and RepackMove empty one of this many lightest non-empty bins (1 = always
        // the lightest); TradeMove takes its first bin from them every second time.
        int empty_bin_candidates = 3;

        // RepackMove: empty a light bin with 1 to repack_partner_bins others and put the items back
        // without a new violation. The move that closes bins on instances with colours or
        // conflicts. repack_partner_bins 0 = the source bin alone.
        bool repack_moves = true;
        int repack_partner_bins = 2;

        // TradeMove: trade up to two items of a bin for up to two of another, so that the fuller
        // one gets fuller. It works towards closing a bin while the score stands still.
        bool trade_moves = true;

        // SeparateMove: take an item out of a bin that holds another of its colour or a conflict
        // partner, into the fullest bin that takes it cleanly. Off by default: the other moves
        // reach packings without a clash, and every move that is on takes an equal part of the
        // steps.
        bool separate_moves = false;

        // Late acceptance takes a step that keeps the score when it does not lower the sum of the
        // squared bin loads, and otherwise one time in eight. False = it takes every such step.
        // Only useful with trade_moves.
        bool fill_tie_break = true;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: sets items[*].bin and problem.score and resets warmStart. Without a warm
    // start the input bins are ignored and the result has bins 0..k-1 by first appearance, unless
    // that changes the score. A warm start keeps its bin numbers, gaps included. Throws
    // std::invalid_argument on an invalid problem (ScoreCalculator::prepare).
    void solve(BinPackingProblem& problem);

    // The same solve, scored by the caller's assembly (bp/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(BinPackingProblem& problem,
               optimaru::DecomposedObjective<BinPackingProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace bp

#endif  // BP_SOLVER_HPP
