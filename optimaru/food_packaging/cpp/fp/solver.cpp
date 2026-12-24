#include "fp/solver.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "fp/constraints.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/extending.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("fp/ext/moves.hpp")
#include "fp/ext/moves.hpp"
#endif

namespace fp {

namespace {

// Late acceptance of both solve() overloads: the automatic history length,
// and a restart with a doubled history when the search stalls (see
// AcceptanceSettings::history_growth; measured on every instance of
// benchmarks/food-packaging, none worse at 30 s on three seeds). Only for a
// search that starts from the construction, with no unpinned job on a line
// or in the pool yet: one that starts from a plan the caller gave, or from
// the round before's best, has no lower score to start over from, and a
// stage would take the place of the kicks that find something there.
void setLateAcceptance(optimaru::AcceptanceSettings& acceptance, std::size_t historyLength,
                       int movableJobs, const PackagingSchedule& schedule) {
    acceptance.history_length =
            historyLength != 0
                    ? historyLength
                    : std::clamp<std::size_t>(8 * static_cast<std::size_t>(movableJobs), 400, 3200);
    if (optimaru::nothing_placed(schedule)) acceptance.history_growth = 2.0;
}

// Raw cleaning-window overlap minutes between every pair of lines (operator
// agnostic), from the current job lists. overlap[i][j] is what the
// operatorCleaningConflictCost constraint would charge if lines i and j
// shared an operator.
std::vector<std::vector<std::int64_t>> lineOverlapMatrix(PackagingSchedule& schedule) {
    ScoreCalculator::updateShadowVariables(schedule);
    const int lineCount = schedule.lineCount();
    std::vector<std::vector<std::pair<Minutes, Minutes>>> windows(lineCount);
    for (int l = 0; l < lineCount; ++l) {
        for (const int j : schedule.lines[l].jobs) {
            const Job& job = schedule.jobs[j];
            if (job.startCleaningDateTime < job.startProductionDateTime)
                windows[l].emplace_back(job.startCleaningDateTime, job.startProductionDateTime);
        }
    }
    std::vector<std::vector<std::int64_t>> overlap(lineCount,
                                                   std::vector<std::int64_t>(lineCount, 0));
    for (int a = 0; a < lineCount; ++a) {
        for (int b = a + 1; b < lineCount; ++b) {
            std::int64_t total = 0;
            for (const auto& [aStart, aEnd] : windows[a]) {
                for (const auto& [bStart, bEnd] : windows[b]) {
                    const Minutes start = std::max(aStart, bStart);
                    const Minutes end = std::min(aEnd, bEnd);
                    if (start < end) total += end - start;
                }
            }
            overlap[a][b] = total;
            overlap[b][a] = total;
        }
    }
    return overlap;
}

bool anySharedOperator(const PackagingSchedule& schedule) {
    const int lineCount = schedule.lineCount();
    for (int a = 0; a < lineCount; ++a) {
        for (int b = a + 1; b < lineCount; ++b) {
            if (schedule.lines[a].operator_index == schedule.lines[b].operator_index) return true;
        }
    }
    return false;
}

// The Score of a caller's assembly: the calculator's three accumulators before the
// medium fold (level_scores()), each level rounded on its own. Decoding the
// folded engine soft instead would file a soft total of 10^10 or more under
// medium.
Score levelScoreOf(const optimaru::DecomposedObjective<PackagingSchedule>& calculator) {
    const auto levels = calculator.level_scores();
    return Score{static_cast<std::int64_t>(levels.hard),
                 optimaru::round_score_level(levels.medium, "medium"),
                 optimaru::round_score_level(levels.soft, "soft")};
}

}  // namespace

void assignMissingOperators(PackagingSchedule& schedule) {
    const int operatorCount = static_cast<int>(schedule.operators.size());
    if (operatorCount == 0) return;
    std::vector<int> used(operatorCount, 0);
    for (const Line& line : schedule.lines) {
        if (line.operator_index >= 0) ++used[line.operator_index];
    }
    for (Line& line : schedule.lines) {
        if (line.operator_index >= 0) continue;
        int best = 0;
        for (int o = 1; o < operatorCount; ++o) {
            if (used[o] < used[best]) best = o;
        }
        line.operator_index = best;
        ++used[best];
    }
}

bool improveOperatorAssignment(PackagingSchedule& schedule) {
    const int operatorCount = static_cast<int>(schedule.operators.size());
    const int lineCount = schedule.lineCount();
    if (operatorCount == 0 || lineCount < 2) return false;

    const auto overlap = lineOverlapMatrix(schedule);
    // Conflict charged to line l against the other lines under `assign`.
    auto lineCost = [&](const std::vector<int>& assign, int l, int op) {
        std::int64_t cost = 0;
        for (int m = 0; m < lineCount; ++m) {
            if (m != l && assign[m] == op) cost += overlap[l][m];
        }
        return cost;
    };

    std::vector<int> assign(lineCount);
    for (int l = 0; l < lineCount; ++l) assign[l] = schedule.lines[l].operator_index;

    bool changedAny = false;
    for (bool improved = true; improved;) {
        improved = false;
        for (int l = 0; l < lineCount; ++l) {
            if (assign[l] < 0) continue;  // no operators were ever assigned to this line
            const std::int64_t current = lineCost(assign, l, assign[l]);
            int bestOp = assign[l];
            std::int64_t bestCost = current;
            for (int o = 0; o < operatorCount; ++o) {
                if (o == assign[l]) continue;
                const std::int64_t cost = lineCost(assign, l, o);
                if (cost < bestCost) {
                    bestCost = cost;
                    bestOp = o;
                }
            }
            if (bestOp != assign[l]) {
                assign[l] = bestOp;
                improved = true;
                changedAny = true;
            }
        }
    }
    for (int l = 0; l < lineCount; ++l) schedule.lines[l].operator_index = assign[l];
    return changedAny;
}

namespace {

// The acceptance, the move mix, the changeover-nearby selection and the ALNS
// kicks of both solve() overloads. The shared fields come from settings_from();
// a leg's seed, starts and time limit are set in searchLegs().
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const PackagingSchedule& schedule) {
    const int movableJobs = static_cast<int>(schedule.engineToJob.size());
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.stop.target_score = config.target_score;
    setLateAcceptance(engineConfig.acceptance, config.history_length, movableJobs, schedule);
    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;
    if (config.nearby_probability > 0 && movableJobs >= 2) {
        engineConfig.selection.nearby.probability = config.nearby_probability;
        engineConfig.selection.nearby.size = config.nearby_size;
        // Element ids are engine ids; the meter reads only immutable
        // problem facts (products, cleanup matrix, id mapping), so the
        // lambda stays valid across the engine's worker copies. Missing
        // cleanup pairs rank as "very far" instead of throwing (the
        // meter must never evaluate score semantics).
        engineConfig.selection.nearby.distance = [&schedule](int a, int b) {
            const Job& jobA = schedule.jobs[schedule.engineToJob[a]];
            const Job& jobB = schedule.jobs[schedule.engineToJob[b]];
            const Minutes ab = schedule.cleanup(jobA.productIndex, jobB.productIndex);
            const Minutes ba = schedule.cleanup(jobB.productIndex, jobA.productIndex);
            const double changeover = (ab == kMissingCleanup || ba == kMissingCleanup)
                                              ? 1e9
                                              : static_cast<double>(ab + ba);
            const double idealGap =
                    static_cast<double>(std::llabs(jobA.idealEndTime - jobB.idealEndTime));
            return changeover * 1e6 + idealGap;
        };
    }
    engineConfig.perturbation.enabled = config.ruin_recreate && movableJobs >= 4;
    return engineConfig;
}

// The search of both solve() overloads: the legs of the budget, one after the
// other, with a better operator assignment between them. `search(engine)` runs
// one leg on `schedule`, from the plan the last one left, and returns its
// score; `improveOperators()` moves lines to operators with fewer cleaning
// conflicts; `onNewBest` is the engine's callback. `starts` is how many starts
// a leg runs.
template <typename Search, typename ImproveOperators>
void searchLegs(const Solver::Config& config, PackagingSchedule& schedule, int starts,
                const std::function<void(std::int64_t, const optimaru::Score&)>& onNewBest,
                const Search& search, const ImproveOperators& improveOperators) {
    // Auto rounds (R4): on the shared-operator bench 5 legs beat 3 (mean
    // medium -350 -> -163, 5W/1L over 6 seeds) and 2 (head-to-head 4/6) —
    // more alternations mean more operator re-optimizations and more
    // acceptor restarts within the same wall budget.
    const int rounds =
            config.operator_rounds > 0
                    ? config.operator_rounds
                    : (anySharedOperator(schedule) && !schedule.operators.empty() ? 5 : 1);
    const auto deadline = optimaru::solve_started_at(config) + config.time_limit;

    for (int round = 0; round < rounds; ++round) {
        const auto remaining = std::max(std::chrono::milliseconds(0),
                                        std::chrono::duration_cast<std::chrono::milliseconds>(
                                                deadline - std::chrono::steady_clock::now()));
        // The first leg always runs: without time it returns the construction.
        if (round > 0 && remaining == std::chrono::milliseconds(0)) break;

        optimaru::Settings engineConfig = buildEngineConfig(config, schedule);
        engineConfig.run.seed = config.seed + static_cast<std::uint64_t>(round) *
                                                      static_cast<std::uint64_t>(starts);
        engineConfig.run.parallel_starts = starts;
        engineConfig.run.on_new_best = onNewBest;
        // A leg's limit is its share of what is left, counted from now.
        engineConfig.stop.time_limit = remaining / (rounds - round);
        engineConfig.stop.started_at = {};

        auto engine = optimaru::Solver<PackagingSchedule>(std::move(engineConfig));
        if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
        const optimaru::Score best = search(engine);

        if (best >= config.target_score) {
            // This Config keeps its target outside SolverConfigBase, where
            // solve_parallel_starts would read it: end the sibling starts here.
            if (config.stop_flag) config.stop_flag->store(true);
            break;
        }
        // A sibling start failed or reached the target: no further legs.
        if (config.stop_flag && config.stop_flag->load()) break;
        // Keep running the remaining legs even when the operator assignment
        // reaches a fixed point: a leg still searches the job lists (fresh
        // acceptor + reseeded RNG = a restart-continuation), and breaking
        // here would abandon the remaining wall budget — on a shared-
        // operator instance the alternation hits the fixed point after leg 1
        // and would return with 2/3 of the time limit unused.
        if (round < rounds - 1) improveOperators();
    }

    // Free posterior step: with the job lists fixed, a better operator
    // assignment can only reduce the conflict penalty (no-op when injective).
    improveOperators();
}

// improveOperatorAssignment() for a caller's own calculator, which may not
// score the cleaning conflicts, or read the operators for something else too:
// an assignment that does not score better is taken back.
void improveOperatorsFor(optimaru::DecomposedObjective<PackagingSchedule>& calculator,
                         PackagingSchedule& schedule) {
    std::vector<int> before;
    before.reserve(schedule.lines.size());
    for (const Line& line : schedule.lines) before.push_back(line.operator_index);
    calculator.rebuild(schedule);
    const optimaru::Score score = calculator.score();
    if (!improveOperatorAssignment(schedule)) return;
    calculator.rebuild(schedule);
    if (calculator.score() > score) return;
    for (std::size_t l = 0; l < before.size(); ++l) schedule.lines[l].operator_index = before[l];
}

}  // namespace

void Solver::solve(PackagingSchedule& schedule) {
    ScoreCalculator::refresh(schedule);  // the inputs may have changed since the last solve
    ScoreCalculator::requireCleanupForSearch(schedule);
    optimaru::check_config(config_);
    assignMissingOperators(schedule);

    const int movableJobs = static_cast<int>(schedule.engineToJob.size());
    if (schedule.jobs.empty() || schedule.lines.empty() || movableJobs == 0) {
        // Nothing searchable: score the instance as-is (with no
        // lines the jobs stay unassigned).
        ScoreCalculator::score(schedule);
        return;
    }

    std::function<void(std::int64_t, const optimaru::Score&)> onNewBest;
    if (config_.on_new_best) {
        onNewBest = [callback = config_.on_new_best](std::int64_t step,
                                                     const optimaru::Score& score) {
            callback(step, fromEngineScore(score));
        };
    }
    // Construction heuristic (cheapest insertion over lines + the
    // unassigned pool) + late-acceptance local search with ALNS kicks;
    // each start gets its own calculator instance (they are stateful).
    searchLegs(
            config_, schedule, std::max(1, config_.parallel_solver_count), onNewBest,
            [&schedule](auto& engine) {
                return engine.solve_multistart(schedule, [] {
                    auto calculator = std::make_unique<DecomposedCalculator>();
                    addDefaultConstraints(*calculator);
                    return calculator;
                });
            },
            [&schedule] { improveOperatorAssignment(schedule); });

    // The authoritative final score: a full recompute on the best solution
    // (also refreshes the jobs' derived fields for the caller).
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(PackagingSchedule& schedule,
                   optimaru::DecomposedObjective<PackagingSchedule>& calculator) {
    ScoreCalculator::refresh(schedule);  // the inputs may have changed since the last solve
    ScoreCalculator::requireCleanupForSearch(schedule);
    optimaru::check_config(config_);
    assignMissingOperators(schedule);

    const int movableJobs = static_cast<int>(schedule.engineToJob.size());
    if (!schedule.jobs.empty() && !schedule.lines.empty() && movableJobs != 0) {
        std::function<void(std::int64_t, const optimaru::Score&)> onNewBest;
        if (config_.on_new_best) {
            // Report the same three levels as the final schedule.score below.
            // The engine calls on_new_best right after the working solution
            // became the new best, so the calculator's accumulators hold
            // exactly that solution; the folded engine score it passes is not
            // decoded.
            onNewBest = [callback = config_.on_new_best, &calculator](std::int64_t step,
                                                                      const optimaru::Score&) {
                callback(step, levelScoreOf(calculator));
            };
        }
        // One start (a caller's calculator cannot be cloned), the same legs.
        searchLegs(
                config_, schedule, 1, onNewBest,
                [&](auto& engine) { return engine.solve(schedule, calculator); },
                [&] { improveOperatorsFor(calculator, schedule); });
    }

    // Refresh the jobs' derived fields on the best solution (the plugin
    // components derive their own chain and never write these), then score it
    // with the caller's constraint assembly (custom weights and levels
    // included), leaving the calculator primed on it so constraint_totals()
    // explains exactly this score. The three levels come straight from the
    // calculator's accumulators (levelScoreOf() above, like every on_new_best
    // report) rather than from decoding the folded engine score, so a demoted
    // or re-weighted term lands on the level the assembly gave it.
    ScoreCalculator::updateShadowVariables(schedule);
    calculator.rebuild(schedule);
    schedule.score = levelScoreOf(calculator);
}

}  // namespace fp
