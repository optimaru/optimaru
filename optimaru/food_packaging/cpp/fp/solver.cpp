#include "fp/solver.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include "fp/constraints.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("fp/ext/moves.hpp")
#include "fp/ext/moves.hpp"
#endif

namespace fp {

namespace {

// Late acceptance with the automatic history length. A stalled search restarts with twice the
// history (AcceptanceSettings::history_growth), but only when it started from the construction with
// no unpinned job placed: for a solve that starts from a given plan, or from the best of the leg
// before, a stage would take the place of the kicks.
void setLateAcceptance(optimaru::AcceptanceSettings& acceptance, std::size_t historyLength,
                       int movableJobs, const PackagingSchedule& schedule) {
    optimaru::set_late_acceptance(
            acceptance, historyLength,
            std::clamp<std::size_t>(8 * static_cast<std::size_t>(movableJobs), 400, 3200));
    if (optimaru::nothing_placed(schedule)) acceptance.history_growth = 2.0;
}

// Overlapping cleaning minutes between every pair of lines, whoever operates them: [i][j] is what
// operatorCleaningConflictCost would charge if lines i and j shared an operator.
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

// Config::operator_rounds = 0. One search of the whole budget is best for a solve that constructs
// its plan. One that goes on from a given plan has little left to descend and gains from restarting
// the acceptance and the kicks, so it gets five. Tuned on plants of 40 to 700 jobs.
int automaticRounds(const PackagingSchedule& schedule) {
    return !schedule.operators.empty() && anySharedOperator(schedule) &&
                           !optimaru::nothing_placed(schedule)
                   ? 5
                   : 1;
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
        // Reads only problem facts, so it stays valid in the engine's worker copies. A pair without
        // a cleanup entry ranks as very far; it must not throw here.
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

// The settings of one leg, with the two fields optimaru::solve_parallel_starts() sets on every
// start.
struct Leg : Solver::Config {
    explicit Leg(const Solver::Config& config) : Solver::Config(config) {}

    std::shared_ptr<std::atomic<bool>> stop_flag;
    int start_index = 0;
};

// One start of one leg, on a prepared schedule. Returns the engine's score of the plan it leaves.
optimaru::Score runEngine(const Leg& config, PackagingSchedule& schedule,
                          optimaru::DecomposedObjective<PackagingSchedule>& calculator) {
    optimaru::Settings engineConfig = buildEngineConfig(config, schedule);
    engineConfig.construction.start = config.start_index;
    if (config.on_new_best) {
        // The engine calls this right after the working solution became the new best, so the
        // calculator holds that solution.
        engineConfig.run.on_new_best = [&config, &calculator](std::int64_t step,
                                                              const optimaru::Score&) {
            config.on_new_best(step, levelScoreOf(calculator));
        };
    }
    optimaru::Solver<PackagingSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config);
    return engine.solve(schedule, calculator);
}

// improveOperatorAssignment() for any assembly. It may not score the conflicts or may read the
// operators for something else, so an assignment that does not score better is taken back.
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

namespace {

// What optimaru::solve_parallel_starts() copies for every start and compares at the end.
struct Plan {
    PackagingSchedule schedule;
    optimaru::Score score;
};

// The search of every solve() overload, with one start per calculator: Config::operator_rounds
// legs, one after the other, and the operators improved after each. The starts of a leg all go on
// from the best plan of the leg before.
void solveOn(const Solver::Config& config, PackagingSchedule& schedule,
             const std::vector<optimaru::DecomposedObjective<PackagingSchedule>*>& calculators) {
    ScoreCalculator::refresh(schedule);  // the inputs may have changed since the last solve
    ScoreCalculator::requireCleanupForSearch(schedule);
    optimaru::check_config(config);
    assignMissingOperators(schedule);

    // Start 0's calculator also scores the operators between the legs, and holds the result.
    optimaru::DecomposedObjective<PackagingSchedule>& calculator = *calculators.front();
    if (!schedule.lines.empty() && !schedule.engineToJob.empty()) {
        // A time limit of 0 asks for the construction alone.
        const int rounds = config.time_limit.count() == 0 ? 1
                           : config.operator_rounds > 0   ? config.operator_rounds
                                                          : automaticRounds(schedule);
        const auto deadline = optimaru::solve_started_at(config) + config.time_limit;
        for (int round = 0; round < rounds; ++round) {
            Leg leg(config);
            leg.parallel_solver_count = static_cast<int>(calculators.size());
            if (rounds > 1) {
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                        deadline - std::chrono::steady_clock::now());
                if (round > 0 && remaining.count() <= 0) break;
                // An equal share of what is left, and never the 0 that asks for the construction
                // alone.
                leg.time_limit =
                        std::max(std::chrono::milliseconds(1), remaining / (rounds - round));
                leg.started_at = {};
                // Far away from the seeds of the parallel starts.
                leg.seed += static_cast<std::uint64_t>(round) * 0x9E3779B97F4A7C15ULL;
            }
            Plan plan{schedule, {}};
            optimaru::solve_parallel_starts(
                    leg, plan, [&](const Leg& start, Plan& candidate, int index) {
                        candidate.score = runEngine(start, candidate.schedule,
                                                    *calculators[static_cast<std::size_t>(index)]);
                    });
            schedule = plan.schedule;
            if (plan.score >= config.target_score) break;
            // The next leg runs even when no operator changes: it still searches the job lists.
            if (round < rounds - 1) improveOperatorsFor(calculator, schedule);
        }
        // With the job lists fixed this can only lower the conflicts.
        improveOperatorsFor(calculator, schedule);
    }

    // The components never write the jobs' derived fields. The calculator stays on the result, so
    // constraint_totals() explains the score.
    ScoreCalculator::updateShadowVariables(schedule);
    calculator.rebuild(schedule);
    schedule.score = levelScoreOf(calculator);
}

}  // namespace

void Solver::solve(PackagingSchedule& schedule) {
    std::vector<std::unique_ptr<optimaru::DecomposedObjective<PackagingSchedule>>> calculators;
    for (int start = 0; start < std::max(1, config_.parallel_solver_count); ++start) {
        auto calculator = std::make_unique<DecomposedCalculator>();
        addDefaultConstraints(*calculator);
        calculators.push_back(std::move(calculator));
    }
    solve(schedule, calculators);
}

void Solver::solve(PackagingSchedule& schedule,
                   optimaru::DecomposedObjective<PackagingSchedule>& calculator) {
    solveOn(config_, schedule, {&calculator});
}

void Solver::solve(
        PackagingSchedule& schedule,
        const std::vector<std::unique_ptr<optimaru::DecomposedObjective<PackagingSchedule>>>&
                calculators) {
    std::vector<optimaru::DecomposedObjective<PackagingSchedule>*> starts;
    starts.reserve(calculators.size());
    for (const auto& calculator : calculators) starts.push_back(calculator.get());
    solveOn(config_, schedule, starts);
}

}  // namespace fp
