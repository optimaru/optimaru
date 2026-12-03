// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLVER_HPP
#define OPTIMARU_SOLVER_HPP

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/construct/construction.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/accept/acceptors.hpp"
#include "optimaru/accept/history_stages.hpp"
#include "optimaru/search/move_mix/move_mix.hpp"
#include "optimaru/search/operators.hpp"
#include "optimaru/insert/repair.hpp"
#include "optimaru/search/cooperation.hpp"
#include "optimaru/search/perturbation/stagnation_kick.hpp"
#include "optimaru/search/ruin/pool.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/search/strategies/strategies.hpp"
#include "optimaru/stop/stop_condition.hpp"
#include "optimaru/utils/worker_threads.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Solver
// ---------------------------------------------------------------------------
// Runs one solve:
//   1. construction: everything unassigned gets its best placement (first
//      fit / first fit decreasing / cheapest insertion, see
//      construct/construction.hpp), or the use case's own (set_construction);
//   2. the search (run() below): one candidate move per step, judged by an
//      Acceptor, until the StopCondition fires. A step's move is a built-in
//      strategy (search/strategies/strategies.hpp), one of the caller's operators or a
//      move of the ordinary mix (search/move_mix/move_mix.hpp); when the search
//      stalls, a ruin-and-recreate kick (search/perturbation/stagnation_kick.hpp) or
//      the next late-acceptance stage (accept/history_stages.hpp)
//      takes the step;
// plus the nearby-neighbour precomputation, custom operator registration and
// multi-start solving, independent or cooperative (search/cooperation.hpp).
//
// docs/how-it-solves.md follows solve() and run() step by step, with where each part is
// and how to add one; the steps are marked below as "How it solves, <n>".
//
// The loop is the solver's own and holds no move: every part it draws on is
// a plugin under search/ (moves/, strategies/, ruin/, perturbation/),
// insert/, accept/ or select/, the
// built-in ones through the same MoveOperator / RuinOperator / Acceptor
// interfaces a caller registers its own with.
//
//   optimaru::Solver<MySolution> solver(settings);
//   optimaru::Score best = solver.solve(solution, objective);
//
// The engine sees the solution only through SolutionTraits<Solution>
// (variable access) and the Objective (scoring); the constraints, and every
// other piece of domain knowledge, live in the use case.
template <typename Solution>
class Solver {
    using Traits = SolutionTraits<Solution>;
    using Snapshot = SolutionSnapshot<Solution>;

public:
    Solver() = default;
    explicit Solver(Settings config) : config_(std::move(config)) {}

    // --- extension points for operator registration ---

    // Register a custom local-search move. Selection between the built-in
    // move mix and every registered operator is adaptive (roulette wheel,
    // rewarded by move outcome with the ruin_recreate rewards/decay scheme).
    // A custom move must keep every entity/element assigned.
    void add_move_operator(std::unique_ptr<MoveOperator<Solution>> op) {
        move_operators_.push_back(std::move(op));
    }

    // Register a custom LNS ruin operator; it joins the built-in
    // random/related/worst ruins under the same adaptive selection.
    void add_ruin_operator(std::unique_ptr<RuinOperator<Solution>> op) {
        ruin_operators_.push_back(std::move(op));
    }

    // Replace the configured AcceptanceRule with a custom acceptor; called
    // once per solve (and per ruin-and-recreate kick) with the current score.
    void set_acceptor_factory(std::function<std::unique_ptr<Acceptor>(const Score&)> factory) {
        acceptor_factory_ = std::move(factory);
    }

    // Replace the built-in construction (construct/construction.hpp) with the
    // use case's own; called once per solve, before the search, with the
    // solve's editor. It places what the caller left unplaced, as the
    // built-in one does: a warm start keeps what it placed. `seed` is the
    // solve's run.seed (each start of a multi-start run has its own): a
    // construction that draws seeds a std::mt19937_64 with it and draws
    // through utils/random.hpp. solve_multistart runs it on every start's
    // thread at once, each with its own copy of the callable: what it refers
    // to by reference or pointer must be safe to use concurrently. It runs
    // before the stop condition is first asked, so keep it bounded.
    void set_construction(ConstructionFn<Solution> construction) {
        construction_ = std::move(construction);
    }

    // Add a stop rule of the use case's own to the built-in limits
    // (stop/stop_condition.hpp), asked after them; the factory makes a fresh
    // one for every solve, and for every start of a multi-start run, on that
    // start's thread: it must be safe to call concurrently. A criterion that
    // fires ends its own start only; the others go on to their own limits.
    void add_stop_criterion(std::function<std::unique_ptr<StopCriterion>()> factory) {
        stop_criterion_factories_.push_back(std::move(factory));
    }

    // Cooperatively stops a running solve() (checked once per step); the
    // solve returns its best-found solution as usual. Thread-safe. The flag
    // is sticky and solve() never clears it (a request_stop() racing a
    // starting solve would be lost otherwise), so a stopped solver stays
    // stopped: make a new Solver to solve again.
    void request_stop() { stop_requested_->store(true); }
    bool stop_requested() const { return stop_requested_->load(); }

    // Solves in place; returns the best score found.
    Score solve(Solution& solution, Objective<Solution>& objective) {
        check_move_table(config_);  // before the problem is touched
        require_pinned_values<Traits>(solution);
        Editor<Solution> editor(solution, objective, config_.run.score_checks);
        std::vector<std::unique_ptr<StopCriterion>> custom_stops;
        for (const auto& make : stop_criterion_factories_) custom_stops.push_back(make());
        StopCondition stop(config_.stop, stop_requested_.get(), run_stop_.get(),
                           std::move(custom_stops));
        build_nearby(solution);
        // How it solves, 1: construction (docs/how-it-solves.md).
        if (construction_) {
            construction_(editor, config_.construction, config_.run.seed);
        } else {
            Construction<Solution>::run(editor, config_.construction);
        }
        return run(editor, stop);
    }

    // Shares a cooperative-stop flag with this solver: setting it has the
    // effect of request_stop(), and request_stop() sets it.
    // solve_parallel_starts (solver_config.hpp) gives every start's solver
    // one flag this way, which the first start that fails or reaches the
    // target raises so the others stop at their next step.
    void share_stop_flag(std::shared_ptr<std::atomic<bool>> flag) {
        stop_requested_ = std::move(flag);
    }

    // Multi-start solving: config_.run.parallel_starts solves on copies of the
    // solution (seeds seed + i), keeping the best. Independent by default;
    // with run.cooperation_interval > 0 (or run.cooperation_period) they meet
    // every that many steps (or that much time) and the starts that lag go on
    // from the best of all (CooperationHub).
    // make_objective() is invoked once per start, on the calling thread.
    // Solution must be copy-constructible and copy-assignable.
    // A start that reaches Limits::target_score ends the run: the other
    // starts stop at their next step and hand over their best so far, and
    // the best of all starts wins (the lowest start on ties). Which start
    // gets there first depends on the threads, so with a reachable target
    // two runs with the same seed can return different solutions.
    // Exception-safe: an exception thrown inside a start (a raising
    // on_new_best callback, a ScoreChecks::Full score corruption, bad_alloc) is
    // caught on its worker thread, the other starts are told to stop at
    // their next step, every thread is joined, and the first exception is
    // rethrown on the calling thread (the solution is left as it was). A
    // thread that cannot be created (std::system_error) stops and joins the
    // starts already running before the error is rethrown
    // (run_worker_threads). request_stop() on this solver reaches every start.
    // Note: registered custom operators are per-Solver (possibly stateful), so
    // multi-start threads run with the built-ins only. The acceptor factory
    // (set_acceptor_factory) IS shared: every start calls it for an acceptor
    // of its own, so it must be safe to call concurrently. So is the
    // construction (set_construction): every start runs its own copy at the
    // same time, on its own copy of the solution, so what it refers to by
    // reference or pointer is used by every start at once.
    // The stop criterion factories (add_stop_criterion) are called the same
    // way: on every start's thread at once.
    template <typename ObjectiveFactory>
    Score solve_multistart(Solution& solution, ObjectiveFactory&& make_objective) {
        check_move_table(config_);  // before the copies and the objectives
        require_pinned_values<Traits>(solution);
        check_cooperation(config_.run);
        const int starts = std::max(1, config_.run.parallel_starts);
        if (starts == 1) {
            auto objective = make_objective();
            return solve(solution, *objective);
        }
        std::shared_ptr<CooperationHub> hub;
        if (config_.run.cooperation_interval > 0 || config_.run.cooperation_period.count() > 0) {
            hub = std::make_shared<CooperationHub>(starts);
        }

        std::vector<Solution> copies(starts, solution);
        std::vector<Score> scores(starts);
        using ObjectivePtr = decltype(make_objective());
        std::vector<ObjectivePtr> objectives;
        objectives.reserve(starts);
        for (int i = 0; i < starts; ++i) objectives.push_back(make_objective());

        // Raised by the first start that fails or reaches the target; every
        // start checks it once a step (StopCondition's stop flag).
        auto stop = std::make_shared<std::atomic<bool>>(false);
        std::mutex failure_mutex;
        std::exception_ptr first_failure;
        run_worker_threads(
                starts, *stop,
                [this, &copies, &scores, &objectives, &stop, &hub, &failure_mutex,
                 &first_failure](int i) {
                    try {
                        Settings thread_config = config_;
                        thread_config.run.seed = config_.run.seed + static_cast<std::uint64_t>(i);
                        thread_config.run.parallel_starts = 1;
                        thread_config.run.cooperation_hub = hub;
                        thread_config.run.start_index = i;
                        if (i != 0)
                            thread_config.run.on_new_best = nullptr;  // only thread 0 reports
                        Solver thread_solver(std::move(thread_config));
                        if (acceptor_factory_)
                            thread_solver.set_acceptor_factory(acceptor_factory_);
                        if (construction_) thread_solver.set_construction(construction_);
                        for (const auto& make : stop_criterion_factories_)
                            thread_solver.add_stop_criterion(make);
                        thread_solver.share_stop_flag(stop_requested_);
                        thread_solver.run_stop_ = stop;
                        scores[i] = thread_solver.solve(copies[i], *objectives[i]);
                        if (hub) hub->leave(i);
                        if (scores[i] >= config_.stop.target_score) stop->store(true);
                    } catch (...) {
                        if (hub) hub->leave(i);
                        {
                            std::lock_guard<std::mutex> lock(failure_mutex);
                            if (!first_failure) first_failure = std::current_exception();
                        }
                        stop->store(true);
                    }
                });
        if (first_failure) std::rethrow_exception(first_failure);

        int best_index = 0;
        for (int i = 1; i < starts; ++i) {
            if (scores[i] > scores[best_index]) best_index = i;
        }
        solution = copies[best_index];
        return scores[best_index];
    }

private:
    Settings config_;
    Neighborhoods nearby_;
    std::vector<std::unique_ptr<MoveOperator<Solution>>> move_operators_;
    std::vector<std::unique_ptr<RuinOperator<Solution>>> ruin_operators_;
    std::function<std::unique_ptr<Acceptor>(const Score&)> acceptor_factory_;
    ConstructionFn<Solution> construction_;
    std::vector<std::function<std::unique_ptr<StopCriterion>()>> stop_criterion_factories_;
    // shared_ptr so the solver object stays movable.
    std::shared_ptr<std::atomic<bool>> stop_requested_ = std::make_shared<std::atomic<bool>>(false);
    // Run-scoped stop of one multi-start start (null outside solve_multistart).
    std::shared_ptr<std::atomic<bool>> run_stop_;

    // The search: construction has run, `editor` holds its solution. Leaves
    // the best solution found in place and returns its score.
    Score run(Editor<Solution>& editor, StopCondition& stop) {
        Solution& solution = editor.solution();
        // A cooperative start leaves its hub however run() ends, so the other
        // starts never wait for it; a normal end publishes its best first.
        Cooperation cooperation(config_.run);
        if constexpr (Traits::shape == Shape::Assignment) {
            if (Traits::entity_count(solution) == 0 || Traits::value_count(solution) == 0) {
                return editor.score();
            }
            if (all_entities_pinned(solution)) {
                const Score score = editor.score();
                if (config_.run.on_new_best) config_.run.on_new_best(0, score);
                return score;
            }
        } else {
            if (Traits::list_count(solution) == 0 || count_list_elements(solution) == 0) {
                return editor.score();
            }
        }

        // The parts of this solve. sequence shape: element id -> (list,
        // position), kept in sync with every move so nearby targets and the
        // ruins work in O(1) per lookup.
        ElementIndex<Solution> index;
        if constexpr (Traits::shape == Shape::Sequence) index.build(solution);
        // Ruin & repair, shared by the stagnation kick and the strategies
        // that do the same thing as an ordinary move.
        GreedyRepair<Solution> repair(index, nearby_, config_.ruin_recreate,
                                      config_.unassigned_list);
        RuinPool<Solution> ruins(config_.ruin_recreate, ruin_operators_);
        MoveMixSampler<Solution> moves(config_, nearby_, index);
        BuiltinStrategies<Solution> strategies(config_, nearby_, index, repair, ruins);
        StagnationKick<Solution> kick(config_.perturbation, repair, ruins, moves);
        // Adaptive selection over {move mix, custom operators...}, on the
        // steps the move table gives the use case's moves.
        auto move_selector =
                make_operator_selection_scheme(config_.ruin_recreate, 1 + move_operators_.size());
        OperatorContext<Solution> operator_context{editor, nearby_, index.lists(),
                                                   index.positions()};

        const PerturbationSettings& trigger = config_.perturbation;  // when a kick runs
        // How it solves, 2: the current and the best solution.
        Score current_score = editor.score();
        Score best_score = current_score;
        Snapshot best = Snapshot::take(solution);
        if (config_.run.on_new_best) config_.run.on_new_best(0, best_score);

        std::unique_ptr<Acceptor> acceptor = new_acceptor(current_score);
        // Custom acceptors may consume the time gradient. Of the built-ins,
        // only simulated annealing does; avoid a duration conversion and
        // floating-point division on every move for the default LA path.
        const bool needs_time_gradient =
                static_cast<bool>(acceptor_factory_) ||
                config_.acceptance.rule == AcceptanceRule::SimulatedAnnealing;
        std::mt19937_64 rng(config_.run.seed);
        // Reused by caller-provided operators. Keeping it out of SampledMove
        // avoids constructing and destroying a std::vector on every built-in
        // move, which is the hot path for all use cases.
        std::vector<int> custom_entities;
        std::int64_t step = 0;
        std::int64_t steps_since_best_or_lns = 0;
        // The strategies that evaluate thousands of candidates inside one
        // move (the iterated local search's descent, the ejection chain's
        // repair) consult the stop condition between batches of evaluations, so
        // one move cannot run far past a time limit the step loop only reads
        // between moves. Only the clock-reading criteria matter here; the
        // step-based ones see the current step.
        const std::function<bool()> stop_requested = [&] {
            return stop.should_stop(step, best_score, /*force_time_check=*/true);
        };
        operator_context.stop_requested = &stop_requested;
        // Kick cadence. "Stagnated" must be judged relative to how often this
        // instance normally improves: on a large instance plain LA improves
        // every ~10^5-10^6 steps, so a fixed step trigger would kick mid-
        // progress and turn the search into a perpetual restart. Two guards:
        //  - dynamic base: 8x the EMA of recent steps-between-new-bests,
        //    never below the configured trigger;
        //  - exponential backoff: every kick that fails to reach a new best
        //    before the next trigger doubles the interval (capped so kicks
        //    never stop entirely); any new best resets it.
        std::int64_t lns_trigger = trigger.unimproved_step_trigger;
        const std::int64_t lns_trigger_cap = trigger.unimproved_step_trigger << 12;
        std::int64_t last_best_step = 0;
        std::int64_t ema_best_gap = 0;
        bool force_time_check = false;
        // Late acceptance in stages of growing history
        // (AcceptanceSettings::history_growth).
        HistoryStages stages(config_, acceptor_factory_ != nullptr, current_score, stop.progress());

        // How it solves, 3: the stop condition, at the head of every step.
        while (!stop.should_stop(step, best_score, force_time_check)) {
            force_time_check = false;
            // Cooperative multi-start: an epoch, where a start that lags the
            // best of all goes on from it (search/cooperation.hpp).
            if (cooperation.due(step)) {
                const auto waiting = StopClock::now();
                const bool adopted = cooperation.meet(best, best_score,
                                                      [&] { return stop.should_stop_waiting(); });
                stop.on_wait(StopClock::now() - waiting);
                if (adopted) {
                    Snapshot::restore(editor, best);
                    // restore() writes past the editor's list hooks.
                    if constexpr (Traits::shape == Shape::Sequence) index.build(solution);
                    current_score = editor.score();
                    best_score = current_score;
                    acceptor = stages.enabled() ? stages.acceptor(current_score)
                                                : new_acceptor(current_score);
                    stop.on_improvement(step);
                    stages.on_new_best(stop.progress());
                    steps_since_best_or_lns = 0;
                    lns_trigger = trigger.unimproved_step_trigger;
                    last_best_step = step;
                    if (config_.run.on_new_best) config_.run.on_new_best(step, best_score);
                }
                force_time_check = true;
            }
            std::int64_t patience = std::max(lns_trigger, 8 * ema_best_gap);
            // A stage has converged only when a whole history has gone by
            // without an improving move.
            if (stages.enabled()) patience = std::max(patience, stages.min_patience());
            // How it solves, 4: stalled? The next stage if one is due, else a
            // kick (5), else wait.
            const bool stalled = steps_since_best_or_lns >= patience;
            if (stalled && stages.enabled() &&
                stages.on_converged(stop.progress(), !trigger.enabled)) {
                acceptor = stages.start_next(stop.progress());
                steps_since_best_or_lns = 0;
            } else if (stalled && trigger.enabled) {
                // How it solves, 5: perturbation.
                current_score = kick.apply(operator_context, current_score, best_score, rng);
                force_time_check = true;
                // A perturbation kick becomes the new incumbent uncondition-
                // ally and the acceptor restarts fresh, so
                // the following small moves re-polish the kicked solution
                // instead of instantly rejecting it (best is snapshotted, so
                // a bad kick can never worsen the returned solution).
                // (In stages: with the history of the stage the search is in.)
                acceptor = stages.enabled() ? stages.acceptor(current_score)
                                            : new_acceptor(current_score);
                steps_since_best_or_lns = 0;
                lns_trigger = std::min(lns_trigger * 2, lns_trigger_cap);
            } else if (stalled && stages.enabled()) {
                // No kicks, and the next stage is not due: wait and ask again.
                // (Once a stage no longer fits in the budget none will: the
                // search goes on with the history it has.)
                steps_since_best_or_lns = 0;
            } else {
                // How it solves, 6: one draw from the move table picks a
                // built-in strategy, a use-case move or the move mix
                // (choose_move).
                const MoveChoice choice =
                        choose_move(strategies, *move_selector, rng, stages.in_later_stage());
                MoveOperator<Solution>* op = choice.op;
                int selector_index = choice.selector_index;
                const bool custom = selector_index > 0;

                // The candidate: its score, the entities it touched (for the
                // acceptor's tabu memory), and whether it is in place.
                // `previewed`: scored from the objective's cached data without
                // touching the solution, and applied only if accepted. Most
                // moves are rejected, so this is where the apply/score/undo
                // cost of a step disappears.
                SampledMove move;  // the move mix's own move
                bool previewed = false;
                bool applied = true;  // false: the operator found no move
                Score candidate_score;
                const int* entities = move.entities;
                int entity_count = 0;
                // How it solves, 7: the candidate's score, incremental, or a
                // preview of a move not applied yet (MoveMixSampler::sample).
                editor.begin_trial();
                if (op == nullptr) {
                    previewed = moves.sample(editor, rng, move, candidate_score);
                    entity_count = move.entity_count;
                } else {
                    if (custom) editor.track_touched_lists();
                    custom_entities.clear();
                    applied = op->apply(operator_context, rng, custom_entities);
                    if (applied) {
                        candidate_score = editor.score();
                        entities = custom_entities.data();
                        entity_count = static_cast<int>(custom_entities.size());
                    } else if (custom) {
                        // The use case's move found nothing to do: the step
                        // goes to the move mix instead of being lost, and the
                        // selector hears nothing, so a move that is rarely
                        // possible keeps the weight its successes earned
                        // without costing the steps it cannot use.
                        // The failed attempt's trial is closed as before (it
                        // restores whatever the operator's bookkeeping
                        // touched) and the move mix starts from a fresh one.
                        editor.end_trial(false);
                        editor.begin_trial();
                        op = nullptr;
                        selector_index = -1;
                        applied = true;
                        previewed = moves.sample(editor, rng, move, candidate_score);
                        entity_count = move.entity_count;
                    }
                }
                // How it solves, 8: the acceptor.
                if (applied) {
                    const bool accepted = acceptor->accepts(
                            candidate_score, current_score, best_score, entities, entity_count,
                            needs_time_gradient ? stop.progress() : 0.0, rng);
                    const MoveOutcome outcome =
                            classify_outcome(candidate_score, current_score, best_score, accepted);
                    if (accepted) {
                        // In stages, stagnation counts from the last improving
                        // move: a stage starts far below the best. (Strictly
                        // improving, on the score as it is compared: a use case
                        // whose soft level carries rounding noise would see
                        // sideways moves as improving here and never stall.)
                        if (stages.counts_improving_moves() && candidate_score > current_score) {
                            steps_since_best_or_lns = -1;
                        }
                        current_score = candidate_score;
                        acceptor->on_accepted(entities, entity_count);
                        if (previewed) moves.apply_previewed(editor, move);
                    } else if (!previewed) {  // a previewed move was never applied
                        editor.begin_rollback();
                        if (op == nullptr) {
                            moves.undo(editor, move);
                        } else {
                            op->undo_last(operator_context);
                        }
                    }
                    editor.end_trial(accepted);
                    if (selector_index >= 0) move_selector->update(selector_index, outcome);
                    if (op != nullptr) op->outcome(outcome);
                } else {
                    editor.end_trial(false);
                }
                if (custom) {
                    // Resynchronize the element index with whatever lists the
                    // custom operator touched (apply and/or undo).
                    if constexpr (Traits::shape == Shape::Sequence) {
                        for (int l : editor.touched_lists()) index.reindex(solution, l);
                    }
                    editor.untrack_touched_lists();
                }
                // Built-in strategies and caller-provided operators may scan
                // a neighbourhood or run a repair. Do not defer the clock
                // sample after those potentially expensive steps.
                if (op != nullptr || custom) force_time_check = true;
            }
            acceptor->on_step_end(current_score);

            // How it solves, 9: a new best.
            if (current_score > best_score) {
                best_score = current_score;
                Snapshot::capture(best, solution);  // reuses the snapshot's storage
                cooperation.on_new_best();
                stop.on_improvement(step);
                stages.on_new_best(stop.progress());
                steps_since_best_or_lns = 0;
                lns_trigger = trigger.unimproved_step_trigger;
                const std::int64_t gap = step - last_best_step;
                // The gap that spans a stage's restart is the length of the
                // restart, not how often this search improves: it stays out
                // of the average the patience is read from.
                if (!stages.take_restart()) {
                    ema_best_gap = ema_best_gap == 0 ? gap : (3 * ema_best_gap + gap) / 4;
                }
                last_best_step = step;
                if (config_.run.on_new_best) config_.run.on_new_best(step, best_score);
            } else {
                ++steps_since_best_or_lns;
            }
            ++step;
        }

        Snapshot::restore(editor, best);
        cooperation.finish(best, best_score);
        return best_score;
    }

    // One start's side of a cooperative multi-start run (CooperationHub):
    // when it meets the others, what it publishes, and whether it takes the
    // best of all. Inert outside a cooperative run.
    class Cooperation {
    public:
        explicit Cooperation(const RunSettings& run)
            : hub_(run.cooperation_hub.get()),
              start_(run.start_index),
              interval_(run.cooperation_interval),
              period_(run.cooperation_period),
              margin_(run.cooperation_margin),
              next_(std::chrono::steady_clock::now() + period_) {
            if (interval_ <= 0 && period_.count() <= 0) hub_ = nullptr;
        }
        Cooperation(const Cooperation&) = delete;
        Cooperation& operator=(const Cooperation&) = delete;
        ~Cooperation() {
            if (hub_ != nullptr) hub_->leave(start_);
        }

        bool due(std::int64_t step) {
            if (hub_ == nullptr || step == 0) return false;
            if (interval_ > 0) return step % interval_ == 0;
            if (step % 16 != 0) return false;  // the clock, every 16 steps
            const auto now = std::chrono::steady_clock::now();
            if (now < next_) return false;
            next_ = now + period_;
            return true;
        }

        void on_new_best() { published_ = false; }

        // Publishes `best` (when it changed since the last epoch), waits for
        // the others and, when this start lags the epoch's best by more than
        // the margin and has not taken that very solution before, copies it
        // into `best` and `best_score` and returns true: the caller then
        // continues from `best`. `abort` ends the wait (the start leaves).
        template <typename Abort>
        bool meet(Snapshot& best, Score& best_score, const Abort& abort) {
            std::shared_ptr<const void> fresh;
            if (!published_) fresh = std::make_shared<const Snapshot>(best);
            published_ = true;
            CooperationHub::Best epoch;
            const bool met =
                    interval_ > 0
                            ? hub_->exchange(start_, best_score, std::move(fresh), epoch, abort)
                            : hub_->share(start_, best_score, std::move(fresh), epoch);
            if (!met) {
                hub_ = nullptr;
                return false;
            }
            if (epoch.start < 0 || epoch.start == start_ || epoch.id == taken_) return false;
            if (!lags(best_score, epoch.score)) return false;
            taken_ = epoch.id;
            best = *std::static_pointer_cast<const Snapshot>(epoch.solution);
            best_score = epoch.score;
            return true;
        }

        // The search ended: leave the hub with the final best as this start's
        // last publication.
        void finish(const Snapshot& best, const Score& best_score) {
            if (hub_ == nullptr) return;
            hub_->leave(start_, best_score, std::make_shared<const Snapshot>(best));
            hub_ = nullptr;
        }

    private:
        CooperationHub* hub_;
        int start_;
        std::int64_t interval_;
        std::chrono::milliseconds period_;
        double margin_;
        std::chrono::steady_clock::time_point next_;
        bool published_ = false;
        std::uint64_t taken_ = 0;

        // Whether `own` lags `best` by more than the margin: any hard gap, or
        // a soft gap above margin x |best soft| (at least margin).
        bool lags(const Score& own, const Score& best) const {
            if (!(own < best)) return false;
            if (own.hard != best.hard) return true;
            return best.soft - own.soft > margin_ * std::max(1.0, std::abs(best.soft));
        }
    };

    static void check_cooperation(const RunSettings& run) {
        if (run.cooperation_period.count() < 0) {
            throw std::invalid_argument("cooperation_period must be >= 0");
        }
        if (run.cooperation_interval < 0) {
            throw std::invalid_argument("cooperation_interval must be >= 0 (0 = independent)");
        }
        if (!(run.cooperation_margin >= 0.0) || !std::isfinite(run.cooperation_margin)) {
            throw std::invalid_argument("cooperation_margin must be finite and >= 0");
        }
    }

    // What one step tries: an operator, or the ordinary move mix (op == nullptr).
    // `selector_index` >= 0: the adaptive move selector was asked and hears the
    // outcome (0 is the move mix, i > 0 the caller's operator i - 1).
    struct MoveChoice {
        MoveOperator<Solution>* op = nullptr;
        int selector_index = -1;
    };

    // How a step chooses its move: one draw from the move table
    // (MoveTable::draw), whose entries are the built-in strategies, each with
    // its weight as its share of steps; the use case's own moves, with
    // CustomMoveSettings::share (use_case_move_share); and the move mix, with
    // the steps left. On a step that goes to the use case's moves the
    // adaptive selector picks one of them or the move mix. The table's draw
    // comes first and the selector's second; a change to the order of the
    // table's entries, or to when it skips its draw, changes seeded results.
    MoveChoice choose_move(BuiltinStrategies<Solution>& strategies,
                           OperatorSelectionScheme& move_selector, std::mt19937_64& rng,
                           bool in_later_stage) {
        MoveChoice choice;
        const auto pick = strategies.table().draw(rng, use_case_move_share(in_later_stage));
        choice.op = pick.strategy;
        if (pick.use_case_moves) {
            choice.selector_index = move_selector.select(rng);
            if (choice.selector_index > 0) {
                choice.op =
                        move_operators_[static_cast<std::size_t>(choice.selector_index) - 1].get();
            }
        }
        return choice;
    }

    // The share of steps that goes to the caller's operators
    // (CustomMoveSettings::share, scaled in a later stage of late acceptance);
    // 0 without any.
    double use_case_move_share(bool in_later_stage) const {
        if (move_operators_.empty()) return 0.0;
        double share = config_.custom_moves.share;
        if (in_later_stage) share *= config_.acceptance.later_stage_custom_move_share;
        return share;
    }

    // The acceptor a search starting at `initial_score` judges its moves by:
    // the caller's (set_acceptor_factory) or the configured rule.
    std::unique_ptr<Acceptor> new_acceptor(const Score& initial_score) const {
        if (acceptor_factory_) return acceptor_factory_(initial_score);
        return make_acceptor<Solution>(config_, initial_score);
    }

    // With nothing movable no move, built-in or custom, has a legal target, so
    // run() stops here rather than have every selection handle that case.
    static bool all_entities_pinned(const Solution& sol) {
        const int n = Traits::entity_count(sol);
        for (int e = 0; e < n; ++e)
            if (!entity_is_pinned<Traits>(sol, e)) return false;
        return true;
    }

    static int count_list_elements(const Solution& solution) {
        int total = 0;
        for (int l = 0; l < Traits::list_count(solution); ++l) {
            total += Traits::list_size(solution, l);
        }
        return total;
    }

    void build_nearby(const Solution& solution) {
        const NeighborSettings& nearby_config = config_.selection.nearby;
        if (!nearby_config.distance) return;
        int n = 0;
        if constexpr (Traits::shape == Shape::Assignment) {
            n = Traits::entity_count(solution);
        } else if constexpr (Traits::shape == Shape::Sequence) {
            n = Traits::element_count(solution);
        }
        nearby_.build(n, nearby_config.size, nearby_config.distance);
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_SOLVER_HPP
