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

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("alb/ext/moves.hpp")
#include "alb/ext/moves.hpp"
#endif

namespace alb {

namespace {

// The stations a task may move to without breaking a precedence arc against
// the CURRENT stations of its neighbours or leaving its own domain:
// [latest predecessor station, earliest successor station] intersected with
// [min_station, max_station], below max_stations and inside [0, V).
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

// ---------------------------------------------------------------------------
// CloseStationMove — the domain's missing macro move
// ---------------------------------------------------------------------------
// usedStationsCost (the SALBP-1 objective) is a step function of "does this
// station hold any task": a station only stops costing once its LAST task
// leaves, so every single-task change on the way there is no better, and the
// hard constraints usually make it worse. This operator does the whole step
// in one move: pick a used station (a 2-tournament biased toward the lighter
// one) and empty it, moving its tasks in topological order, each to the
// nearest station inside its precedence / domain window that is already in
// use and still has room for it; else the nearest one in the window with room;
// else the less loaded neighbour of the emptied station. The acceptor then
// judges the complete trade — one score evaluation for the whole batch.
//
// Cost is O(tasks + stations) per move (a census plus a short outward scan per
// moved task); Config::custom_move_probability sets how often it is drawn.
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

        // The victim is being emptied: it is never a target.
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
        // Nothing fits inside the window: the less loaded neighbour.
        const int below = victim - 1;
        const int above = victim + 1;
        if (below < 0) return above < stationCount ? above : victim;
        if (above >= stationCount) return below;
        return load_[above] < load_[below] ? above : below;
    }

    std::shared_ptr<const std::vector<int>> rank_;  // topological rank per task

    // Scratch, reused across moves (no per-move allocation).
    std::vector<std::int64_t> load_;
    std::vector<int> count_;
    std::vector<int> used_;
    std::vector<int> members_;
    int lastVictim_ = -1;
};

// Prepares the problem, runs the domain construction and freezes the station
// value range on the constructed stations. Returns the topological rank of
// every task (CloseStationMove moves a station's tasks in that order).
std::shared_ptr<const std::vector<int>> construct(AssemblyLineBalancingProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts and the stations
    // Always computed, so a cyclic graph is refused even for a complete seed.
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

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<AssemblyLineBalancingProblem>& engine,
                   const Solver::Config& config, const AssemblyLineBalancingProblem& problem,
                   const std::shared_ptr<const std::vector<int>>& rank) {
    if (config.close_station_moves && problem.stationCount >= 2)
        engine.add_move_operator(std::make_unique<CloseStationMove>(rank));
}

// Shared engine wiring for both solve() overloads: late-acceptance local
// search (+ ALNS kicks), plus the domain's macro move and value recommender,
// driven by the constraint assembly: the default one or the caller's. The
// engine's construction heuristic finds nothing left to place: the domain
// construction assigned every task.
void runEngine(const Solver::Config& config, AssemblyLineBalancingProblem& problem,
               const std::shared_ptr<const std::vector<int>>& rank,
               optimaru::Objective<AssemblyLineBalancingProblem>& calculator, bool built) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Built by the domain construction, not seeded by the caller: the
    // construction portfolio (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = built;
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.tasks.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    engineConfig.strategies.descent_weight = config.descent_weight;

    // Guided change-move targets: the task's current precedence / domain
    // window (-1 falls back to the engine's uniform draw). The engine solves
    // in place, so the problem captured here IS the working solution and the
    // window reads the live stations.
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

// One start on an already constructed problem, on the default constraint
// assembly.
void searchConstructed(const Solver::Config& config, AssemblyLineBalancingProblem& problem,
                       const std::shared_ptr<const std::vector<int>>& rank, bool built) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    runEngine(config, problem, rank, calculator, built);
    // The final score: the full recompute, which scores the default
    // constraints exactly as the default assembly does.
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

    // Independent parallel starts of this solver's own search. The engine's
    // multi-start cannot be used: a registered custom operator like
    // CloseStationMove is per-Solver and stateful, so it would silently vanish
    // in the worker threads.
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

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace alb
