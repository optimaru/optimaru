#ifndef FP_SOLVER_HPP
#define FP_SOLVER_HPP

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "fp/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace fp {

// Construction for the operator variable (Line::operator_index): every line
// without an operator gets the least-used operator so far (ties: lowest index) —
// injective whenever operators >= lines. No-op when there are no operators.
void assignMissingOperators(PackagingSchedule& schedule);

// One hill-climbing pass over the Line.operator assignment with the job
// lists FIXED: repeatedly moves single lines to the operator that most
// reduces the total same-operator cleaning-window overlap (the only
// constraint that reads operators), until no move improves. Returns whether
// anything changed. Exact when operators >= lines (any injective assignment
// zeroes the conflict).
bool improveOperatorAssignment(PackagingSchedule& schedule);

// Thin domain-side wrapper around the generic engine in core/optimaru/. It
// scores on the default constraint assembly and delegates the job-list
// variable to optimaru::Solver<PackagingSchedule> with the engine's sequence
// moves (relocate/swap/2-opt/or-opt/tail-swap) and adaptive
// ruin-and-recreate (ALNS) enabled.
//
// The model has a SECOND decision variable, Line::operator_index, which the
// single-variable-model engine cannot search jointly. The wrapper handles it
// apart: assignMissingOperators seeds the assignment, the engine searches the
// job lists for it, and improveOperatorAssignment moves lines to operators with
// fewer cleaning conflicts afterwards. Config::operator_rounds repeats the two,
// each search on its share of the time budget. Where every line has an operator
// of its own the conflict constraint is always 0 and nothing is reassigned.
class Solver {
public:
    // Only the ruin & recreate knobs are the shared ones of
    // optimaru/solver_config.hpp (RuinRecreateConfig); the kicks are
    // auto-disabled for tiny instances (< 4 movable jobs). The limits, the seed
    // and the callback stay declared here, because SolverConfigBase<S> gives
    // target_score and on_new_best the same score type S and here they differ:
    // target_score is the ENGINE score, on_new_best reports this use case's
    // three-level Score.
    struct Config : optimaru::RuinRecreateConfig {
        // Wall-clock budget (default 30s), counted from started_at. Shared
        // across all engine legs.
        std::chrono::milliseconds time_limit{std::chrono::seconds(30)};
        // When time_limit started counting (optimaru::SolverConfigBase::started_at).
        std::chrono::steady_clock::time_point started_at{};

        // Stop early once bestScore >= target_score, as the ENGINE score
        // (hard = hard; soft = medium * kMediumUnit + soft). E.g.
        // {0, -inf} stops at the first hard-feasible solution. The default
        // never fires.
        optimaru::Score target_score = optimaru::Score::unreachable();
        // Optional early exits per engine leg; 0 disables each criterion.
        std::chrono::milliseconds stall_time_limit{0};
        std::int64_t step_limit = 0;
        std::int64_t stall_step_limit = 0;

        // Late-acceptance history length. 0 (the default) = auto:
        // clamp(8 * unpinned job count, 400, 3200). It is the first stage's
        // length: the search restarts with a doubled history when it stalls
        // (the engine's history_growth). A solve that starts from a given
        // plan keeps this one length.
        std::size_t history_length = 0;
        std::uint64_t seed = 0;

        // The construction portfolio (core/optimaru/construct/construction_extension.hpp):
        // settings_from() reads these two as it does on SolverConfigBase.
        optimaru::ConstructionPortfolioMode construction_portfolio =
                optimaru::ConstructionPortfolioMode::Off;
        double construction_portfolio_seconds = 0.0;

        // The caller's move libraries and their share of all steps
        // (core/optimaru/move/custom/move_library.hpp), read by
        // settings_from() the same way.
        std::vector<const optimaru::MoveLibrary*> move_libraries;
        double move_library_share = 0.1;

#ifdef OPTIMARU_EXT_RUN
        // The build's own run settings (SolverConfigBase::extension), which
        // settings_from() passes on to every leg.
        optimaru::ext::RunExtension extension;
#endif

        // Independent parallel starts (the engine's multi-start) per leg:
        // each worker receives seed + i and the leg's full budget; the
        // best solution wins, and the next leg's starts all go on from it (on
        // plants of 60 to 700 jobs that ended better than four independent
        // runs of five legs in 16 of 24 pairs, and worse in 7).
        int parallel_solver_count = 1;

        // ScoreChecks::Full re-verifies the incremental score against a full
        // recompute after every move (debugging aid; orders of magnitude
        // slower).
        optimaru::ScoreChecks score_checks = optimaru::ScoreChecks::Off;

        // How many searches (legs) share the time budget. The lines' operators
        // are reassigned after each, and the next goes on from its plan. 0 =
        // auto: 1, and 5 for a solve that goes on from a plan the caller gave
        // on a plant whose lines share operators.
        int operator_rounds = 0;

        // Sequence move mix. Weights are relative; 0 disables a move. Or-opt
        // (segment relocate) and tail swap (2-opt*) are enabled here on top
        // of the engine defaults: sequences of consecutive jobs matter in
        // this domain (cleanup chains). Adopted (R2): the relocate-heavy mix
        // below beat the old .4/.25/.15/.1/.1 on every instance (demo +0.2%,
        // 3x +0.35%, shared-operator +32% engine-soft; 6 seeds, hard never
        // worse) — relocate both feeds the nearby bias (cheap-changeover
        // insertions) and is the only move that empties/fills the unassigned
        // pool; swap-heavy and segment-heavy mixes lost on the shared
        // instance.
        double relocate_weight = 0.55;
        double list_swap_weight = 0.25;
        double two_opt_weight = 0.08;
        double or_opt_weight = 0.07;
        double tail_swap_weight = 0.05;

        // Nearby selection over the cleanup matrix: distance(a, b) =
        // cleanup(a -> b) + cleanup(b -> a), tie-broken by |idealEnd
        // difference|. Same product = 0, same product family ~ 2x10 minutes,
        // unrelated ~ 60-120 minutes, so swap partners / relocate insertion
        // points are biased toward cheap-changeover neighbors (same-family
        // adjacency); the same lists drive the LNS related ruin and the
        // nearby-restricted repair. probability 0 disables (uniform
        // selection). Adopted (R1): 10s/1-thread interleaved A/B vs the
        // no-nearby baseline on demo (5x100) / 3x-scaled (10x300) / shared-
        // operator (10x300, 5 ops) gave +0.1% / +1.9% / +38.8% engine-soft
        // (6 seeds, hard never worse); size 10 beat 20 and 40, probability
        // 0.8 beat 0.5.
        double nearby_probability = 0.8;
        int nearby_size = 10;

        // New-best callback with the hard/medium/soft score, in the same levels
        // as the final schedule.score of the solve() overload in use: the
        // default solve decodes the engine score (exact while |soft| < 10^10,
        // the range in which the fold keeps the level order); a solve with an assembly of the
        // caller's reads the calculator's three levels before the medium fold, so a
        // soft total of 10^10 or more stays on soft there. With multiple
        // legs/starts, step counts restart per leg and only worker 0 reports.
        std::function<void(std::int64_t, const Score&)> on_new_best;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: mutates lines[*].jobs / unassignedJobs (and
    // lines[*].operator_index where lines share operators), refreshes
    // every job's derived fields and stores the best score found in
    // schedule.score. Pinned jobs keep their exact position (or stay
    // unassigned).
    void solve(PackagingSchedule& schedule);

    // Solves with a caller-assembled plugin calculator (see
    // fp/constraints.hpp): pick components and weights, then pass the
    // assembly here. Weights and levels come from the assembly (the
    // components' kDefaultWeight / kDefaultLevel unless the caller changed
    // them). The final schedule.score and every on_new_best score are computed
    // by THIS calculator (its three level accumulators,
    // calculator.level_scores(), before the medium fold) and the calculator is
    // left primed on the final solution, so constraint_totals() explains
    // exactly that score.
    //
    // One start: parallel_solver_count does not apply on this path, since the
    // starts need a calculator each and a caller-owned assembly cannot be
    // cloned. The legs, the move mix, the nearby selection and the ALNS kicks
    // are the same as above; an operator assignment that does not score better
    // on `calculator` is taken back.
    void solve(PackagingSchedule& schedule,
               optimaru::DecomposedObjective<PackagingSchedule>& calculator);

    // The same on as many starts as there are calculators (at least one), all
    // of the same assembly: start i scores on calculators[i], and the first one
    // is left primed on the final solution.
    void solve(PackagingSchedule& schedule,
               const std::vector<std::unique_ptr<optimaru::DecomposedObjective<PackagingSchedule>>>&
                       calculators);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace fp

#endif  // FP_SOLVER_HPP
