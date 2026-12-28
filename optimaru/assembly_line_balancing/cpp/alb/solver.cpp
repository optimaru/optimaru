#include "alb/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "alb/constraints.hpp"
#include "alb/construct/construction.hpp"
#include "alb/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("alb/ext/moves.hpp")
#include "alb/ext/moves.hpp"
#endif

namespace alb {

namespace {

// The stations a task may move to without breaking a precedence or its own limits: from its latest
// predecessor to its earliest successor, within [min_station, max_station] and below max_stations.
// Unassigned neighbours do not narrow it. Empty when lo > hi.
struct Window {
    int lo;
    int hi;
};

Window windowOf(const AssemblyLineBalancingProblem& problem, int task) {
    const Task& t = problem.tasks[task];
    int lo = std::max(0, t.minStation);
    int hi = problem.stationCount - 1;
    if (t.maxStation) hi = std::min(hi, *t.maxStation);
    if (problem.maxStations) hi = std::min(hi, *problem.maxStations - 1);
    for (int arc : problem.arcsIn[task]) {
        const int before = problem.tasks[problem.precedences[arc].before].station;
        if (before >= 0) lo = std::max(lo, before);
    }
    for (int arc : problem.arcsOut[task]) {
        const int after = problem.tasks[problem.precedences[arc].after].station;
        if (after >= 0) hi = std::min(hi, after);
    }
    return {lo, hi};
}

// Empties one used station in a single move. usedStationsCost falls only when the last task of a
// station leaves, so no change of one task gets there. Picks the lighter of two random stations and
// moves its tasks in topological order, each to the nearest used station of its window with room,
// else the nearest one with room, else the less loaded neighbour. O(tasks + stations) per move.
class CloseStationMove final : public optimaru::MoveOperator<AssemblyLineBalancingProblem> {
public:
    explicit CloseStationMove(std::shared_ptr<const std::vector<int>> rank)
        : rank_(std::move(rank)) {}

    const char* name() const override { return "closeStation"; }

    bool apply(optimaru::OperatorContext<AssemblyLineBalancingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        AssemblyLineBalancingProblem& problem = ctx.editor.solution();
        const int stationCount = problem.stationCount;
        const int taskCount = problem.taskCount();

        load_.assign(stationCount, 0);
        count_.assign(stationCount, 0);
        for (const Task& task : problem.tasks) {
            if (task.station >= 0) {
                load_[task.station] += task.duration;
                ++count_[task.station];
            }
        }
        used_.clear();
        for (int s = 0; s < stationCount; ++s) {
            if (count_[s] > 0) used_.push_back(s);
        }
        if (used_.size() < 2) return false;  // nowhere to move the tasks to

        int victim = used_[rng() % used_.size()];
        const int rival = used_[rng() % used_.size()];
        if (load_[rival] < load_[victim]) victim = rival;

        members_.clear();
        for (int t = 0; t < taskCount; ++t) {
            if (problem.tasks[t].station == victim) members_.push_back(t);
        }
        const std::vector<int>& rank = *rank_;
        std::sort(members_.begin(), members_.end(),
                  [&rank](int a, int b) { return rank[a] < rank[b]; });

        // Being emptied, so never a target.
        load_[victim] = 0;
        count_[victim] = 0;
        lastVictim_ = victim;

        ctx.editor.begin_batch();
        for (int t : members_) {
            const int target = pickTarget(problem, t, victim);
            ctx.editor.assign(t, target);
            load_[target] += problem.tasks[t].duration;
            ++count_[target];
            entities.push_back(t);
        }
        ctx.editor.end_batch();
        return true;
    }

    void undo_last(optimaru::OperatorContext<AssemblyLineBalancingProblem>& ctx) override {
        ctx.editor.begin_batch();
        for (int t : members_) ctx.editor.assign(t, lastVictim_);
        ctx.editor.end_batch();
    }

private:
    int pickTarget(const AssemblyLineBalancingProblem& problem, int task, int victim) const {
        const int stationCount = problem.stationCount;
        const std::int64_t duration = problem.tasks[task].duration;
        const Window window = windowOf(problem, task);
        auto fits = [&](int s) { return load_[s] + duration <= problem.cycleTime; };
        int roomy = -1;  // nearest station in the window with room (maybe unused)
        for (int k = 1; k < stationCount; ++k) {
            const int below = victim - k;
            const int above = victim + k;
            const bool belowIn = below >= window.lo && below <= window.hi && below >= 0;
            const bool aboveIn = above >= window.lo && above <= window.hi && above < stationCount;
            if (belowIn && fits(below)) {
                if (count_[below] > 0) return below;
                if (roomy < 0) roomy = below;
            }
            if (aboveIn && fits(above)) {
                if (count_[above] > 0) return above;
                if (roomy < 0) roomy = above;
            }
            if (below < window.lo && above > window.hi) break;
        }
        if (roomy >= 0) return roomy;
        // Nothing fits in the window: the less loaded neighbour.
        const int below = victim - 1;
        const int above = victim + 1;
        if (below < 0) return above < stationCount ? above : victim;
        if (above >= stationCount) return below;
        return load_[above] < load_[below] ? above : below;
    }

    std::shared_ptr<const std::vector<int>> rank_;  // topological rank per task

    // Scratch, reused across moves.
    std::vector<std::int64_t> load_;
    std::vector<int> count_;
    std::vector<int> used_;
    std::vector<int> members_;
    int lastVictim_ = -1;
};

// Prepares the problem, runs the construction and fixes the number of stations. Returns every
// task's rank in topological order.
std::shared_ptr<const std::vector<int>> construct(AssemblyLineBalancingProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts and the stations
    // Always computed, so that a cycle is refused even for a complete start.
    const std::vector<int> order = topologicalOrder(problem);
    if (!problem.warmStart) {
        for (Task& task : problem.tasks) task.station = -1;
    }
    constructStations(problem, order);
    ScoreCalculator::prepare(problem);  // V = max(n, 1 + max station), frozen
    auto rank = std::make_shared<std::vector<int>>(problem.tasks.size(), 0);
    for (std::size_t position = 0; position < order.size(); ++position)
        (*rank)[order[position]] = static_cast<int>(position);
    return rank;
}

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<AssemblyLineBalancingProblem>& engine,
                   const Solver::Config& config, const AssemblyLineBalancingProblem& problem,
                   const std::shared_ptr<const std::vector<int>>& rank) {
    if (config.close_station_moves && problem.stationCount >= 2)
        engine.add_move_operator(std::make_unique<CloseStationMove>(rank));
}

// The search of both solve() overloads, on the default assembly or the caller's. The construction
// has already placed every task.
void runEngine(const Solver::Config& config, AssemblyLineBalancingProblem& problem,
               const std::shared_ptr<const std::vector<int>>& rank,
               optimaru::Objective<AssemblyLineBalancingProblem>& calculator, bool built) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Built by the domain construction, not given by the caller, so the construction portfolio
    // (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = built;
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.tasks.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    engineConfig.strategies.descent_weight = config.descent_weight;

    // A change move draws the task's new station from its window (-1 = the engine's uniform draw).
    // The engine solves in place, so `problem` is the working solution here.
    if (config.value_recommender_probability > 0.0) {
        const AssemblyLineBalancingProblem& live = problem;
        const double p = config.value_recommender_probability;
        engineConfig.selection.value_hint = [&live, p](std::mt19937_64& rng, int task) -> int {
            if (optimaru::random_unit(rng) >= p) return -1;
            const Task& t = live.tasks[task];
            if (t.fixedStation && *t.fixedStation >= 0 && *t.fixedStation < live.stationCount)
                return *t.fixedStation;
            const Window window = windowOf(live, task);
            if (window.lo > window.hi) return -1;
            return window.lo +
                   static_cast<int>(rng() % static_cast<std::uint64_t>(window.hi - window.lo + 1));
        };
    }

    optimaru::Solver<AssemblyLineBalancingProblem> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config, problem, rank);
    engine.solve(problem, calculator);
}

// One start on a constructed problem, on the default assembly.
void searchConstructed(const Solver::Config& config, AssemblyLineBalancingProblem& problem,
                       const std::shared_ptr<const std::vector<int>>& rank, bool built) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    runEngine(config, problem, rank, calculator, built);
    // The final score: a full recompute, equal to the default assembly's.
    problem.score = ScoreCalculator::score(problem);
}

}  // namespace

void Solver::solve(AssemblyLineBalancingProblem& problem) {
    optimaru::check_config(config_);
    const bool built = !problem.warmStart;
    const std::shared_ptr<const std::vector<int>> rank = construct(problem);
    problem.warmStart = false;  // a seed is used once
    if (problem.tasks.empty()) {
        ScoreCalculator::score(problem);
        return;
    }

    // Parallel starts of this solver, not the engine's: CloseStationMove has state and is
    // registered per engine, so the engine's worker threads would not have it.
    optimaru::solve_parallel_starts(
            config_, problem,
            [&rank, built](const Config& config, AssemblyLineBalancingProblem& candidate, int) {
                searchConstructed(config, candidate, rank, built);
            });
}

void Solver::solve(AssemblyLineBalancingProblem& problem,
                   optimaru::DecomposedObjective<AssemblyLineBalancingProblem>& calculator) {
    optimaru::check_config(config_);
    const bool built = !problem.warmStart;
    const std::shared_ptr<const std::vector<int>> rank = construct(problem);
    problem.warmStart = false;  // a seed is used once
    if (!problem.tasks.empty()) runEngine(config_, problem, rank, calculator, built);

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace alb
