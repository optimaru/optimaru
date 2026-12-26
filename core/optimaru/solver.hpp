// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLVER_HPP
#define OPTIMARU_SOLVER_HPP

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/construct/construction.hpp"
#include "optimaru/construct/construction_extension.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/accept/acceptors.hpp"
#include "optimaru/accept/closing_descent.hpp"
#include "optimaru/accept/history_stages.hpp"
#include "optimaru/move/small/move_mix.hpp"
#include "optimaru/move/move_table.hpp"
#include "optimaru/move/custom/contract_check.hpp"
#include "optimaru/move/custom/move_extension.hpp"
#include "optimaru/move/custom/move_library.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/perturbation/stagnation_kick.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin_recreate_move.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/move/strategies/strategies.hpp"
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
//      strategy (move/strategies/strategies.hpp), one of the caller's operators or a
//      move of the ordinary mix (move/small/move_mix.hpp); when the search
//      stalls, a ruin-and-recreate kick (perturbation/stagnation_kick.hpp) or
//      the next late-acceptance stage (accept/history_stages.hpp)
//      takes the step;
// plus the nearby-neighbour precomputation, custom operator registration and
// multi-start solving.
//
// docs/how-it-solves.md follows solve() and run() step by step, with where each part is
// and how to add one; the steps are marked below as "How it solves, <n>".
//
// The loop is the solver's own and holds no move: every step draws its move
// from one table (move/move_table.hpp) in which every small move, every
// built-in strategy and every move of the caller is an entry of its own, and
// every part it draws on is
// a plugin under move/ (small/, strategies/, custom/, select/),
// perturbation/, construct/ or accept/, the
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

    // Register a custom local-search move: an entry of the step's move table
    // (move/move_table.hpp) beside every small move and every built-in
    // strategy. `weight` is its part of CustomMoveSettings::share, against a
    // part of 1 for the small moves together: with one move of weight 1 and
    // a share of 1 it is drawn on half the steps the strategies leave.
    // What a move promises is with MoveOperator (move/custom/operators.hpp).
    void add_move_operator(std::unique_ptr<MoveOperator<Solution>> op, double weight = 1.0) {
        single_moves_.push_back({AddedMove<Solution>(std::move(op), weight), /*library=*/false});
    }

    // Register a ruin and a repair as one move of the caller's own
    // (move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp, PairedRuinRecreateMove):
    // every time the move table draws it, `ruin` picks a set sized by `size`
    // and `repair` puts it back, and the acceptor rules on the result like on
    // any move. `weight` is its part of the table as for add_move_operator; the
    // paired moves come after the add_move_operator ones, in registration
    // order. Neither operator joins the pools the built-in ruin and recreate
    // draw from (add_ruin_operator, add_repair_operator), so the rest of the
    // search draws as it would without the pair. `name` names the move, as a
    // MoveOperator's name() does.
    void add_ruin_recreate_move(std::string name, std::unique_ptr<RuinOperator<Solution>> ruin,
                                std::unique_ptr<RepairOperator<Solution>> repair, RuinSize size,
                                double weight = 1.0) {
        paired_moves_.push_back({AddedPair<Solution>(std::move(name), std::move(ruin),
                                                     std::move(repair), size, weight),
                                 /*library=*/false});
    }

    // Register a custom LNS ruin operator; it joins the built-in
    // random/related/worst ruins under the same adaptive selection.
    void add_ruin_operator(std::unique_ptr<RuinOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_ruin_operator needs a ruin");
        ruin_operators_.push_back(std::move(op));
    }

    // Register a custom repair (move/strategies/ruin_recreate/recreate/repair_pool.hpp); it joins
    // the built-in greedy / regret-k recreate under an adaptive selection of its own, so every ruin
    // and recreate of the search (destroy-repair move, iterated local search, stagnation kick) can
    // pair any ruin with it. Without one, the search draws nothing for the repair and is unchanged.
    void add_repair_operator(std::unique_ptr<RepairOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_repair_operator needs a repair");
        repair_operators_.push_back({std::move(op), /*library=*/false});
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
    // to by reference or pointer must be safe to use concurrently. Its
    // settings' stop_requested answers true once the time limit is reached
    // (or a stop is requested): a construction that loops long asks it every
    // so often and returns, and the built-in construction places what it
    // left. With a time limit of 0 (construction only) it is not set.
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

    // The settings this solver was made with (a build's move extension reads
    // its run settings here: settings().run.extension).
    const Settings& settings() const { return config_; }

    // Cooperatively stops a running solve() (checked once per step); the
    // solve returns its best-found solution as usual. Thread-safe. The flag
    // is sticky and solve() never clears it (a request_stop() racing a
    // starting solve would be lost otherwise), so a stopped solver stays
    // stopped: make a new Solver to solve again.
    void request_stop() { stop_requested_->store(true); }
    bool stop_requested() const { return stop_requested_->load(); }

    // Solves in place; returns the best score found.
    Score solve(Solution& solution, Objective<Solution>& objective) {
        // A build's own moves (move/custom/move_extension.hpp), once per engine.
        if (!extension_moves_added_) {
            extension_moves_added_ = true;
            MoveExtensions<Solution>::add_moves(*this, solution);
        }
        check_move_table(config_);  // before the problem is touched
        require_pinned_values<Traits>(solution);
        // The moves of the caller's move libraries (move/custom/move_library.hpp),
        // once per engine too. A library that failed is asked again by the next
        // solve, which would otherwise run without its moves and not say so.
        // They may keep a reference to the solution they were asked for.
        const std::vector<const MoveLibrary*>& libraries = config_.custom_moves.libraries;
        if (libraries_asked_ == 0) {
            library_solution_ = &solution;
        } else if (library_solution_ != &solution) {
            throw std::logic_error(
                    "the moves of this Solver's move libraries were made for the solution of its "
                    "first solve: make another Solver to solve another one");
        }
        for (; libraries_asked_ < libraries.size(); ++libraries_asked_) {
            add_library_moves(libraries[libraries_asked_], solution);
        }
        Editor<Solution> editor(solution, objective, config_.run.score_checks);
        std::vector<std::unique_ptr<StopCriterion>> custom_stops;
        for (const auto& make : stop_criterion_factories_) custom_stops.push_back(make());
        StopCondition stop(config_.stop, stop_requested_.get(), run_stop_.get(),
                           std::move(custom_stops));
        build_nearby(solution);
        // How it solves, 1: construction (docs/how-it-solves.md).
        const bool portfolio = config_.construction.portfolio != ConstructionPortfolioMode::Off &&
                               (config_.construction.prebuilt || nothing_placed(solution));
        if (portfolio) {
            // The construction portfolio (construct/construction_extension.hpp).
            // As below, a time limit of 0 means construction only: nothing interrupts it.
            std::function<bool()> interrupted;
            if (config_.stop.time_limit.count() > 0) {
                interrupted = [&stop] { return stop.interrupted(); };
            }
            run_construction_portfolio(editor, config_, nearby_, construction_,
                                       config_.construction.prebuilt, interrupted);
        } else {
            // The construction stops scanning when the time limit is reached
            // (or a stop is requested) and places the rest without a scan,
            // so a solve whose time runs out in the construction ends near
            // its limit. A time limit of 0 means construction only: the
            // construction then runs to the end. A use case's own construction
            // may stop early too; the built-in one places what it left.
            ConstructionSettings settings = config_.construction;
            if (config_.stop.time_limit.count() > 0) {
                settings.solve = &config_;
                settings.nearby = &nearby_;
                settings.stop_requested = [&stop] { return stop.interrupted(); };
            }
            if (construction_) {
                construction_(editor, settings, config_.run.seed);
                // Stopped early: the built-in construction places the rest
                // (without a scan, as the time is up).
                if (settings.stop_requested && settings.stop_requested()) {
                    Construction<Solution>::run(editor, settings);
                }
            } else {
                Construction<Solution>::run(editor, settings);
            }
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

    // Multi-start solving: config_.run.parallel_starts independent solves on
    // copies of the solution (seeds seed + i), keeping the best.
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
    // Note: registered custom operators are per-Solver (possibly stateful) and
    // are not copied to the starts (add_move_operator, add_ruin_recreate_move,
    // add_ruin_operator, add_repair_operator: a pair registered on this solver
    // is not used by the starts). A build's move extensions
    // (move/custom/move_extension.hpp) and the move libraries of the settings
    // (move/custom/move_library.hpp) are: every start's solver adds their moves in
    // its own solve(). The acceptor factory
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
        check_move_libraries<Solution>(config_.custom_moves);
        require_pinned_values<Traits>(solution);
        const int starts = std::max(1, config_.run.parallel_starts);
        if (starts == 1) {
            auto objective = make_objective();
            return solve(solution, *objective);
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
#ifdef OPTIMARU_EXT_RUN
        // The extension's view of this run (settings.hpp, extension point).
        ext::StartGroup ext_starts(config_.run.extension, starts);
#endif
        run_worker_threads(
                starts, *stop,
                [this, &copies, &scores, &objectives, &stop, &failure_mutex,
#ifdef OPTIMARU_EXT_RUN
                 &ext_starts,
#endif
                 &first_failure](int i) {
                    try {
                        Settings thread_config = config_;
                        thread_config.run.seed = config_.run.seed + static_cast<std::uint64_t>(i);
                        thread_config.run.parallel_starts = 1;
                        thread_config.construction.start = i;  // the portfolio's rotation
                        if (i != 0)
                            thread_config.run.on_new_best = nullptr;  // only thread 0 reports
#ifdef OPTIMARU_EXT_RUN
                        ext_starts.enter(thread_config.run.extension, i);
#endif
                        Solver thread_solver(std::move(thread_config));
                        if (acceptor_factory_)
                            thread_solver.set_acceptor_factory(acceptor_factory_);
                        if (construction_) thread_solver.set_construction(construction_);
                        for (const auto& make : stop_criterion_factories_)
                            thread_solver.add_stop_criterion(make);
                        thread_solver.share_stop_flag(stop_requested_);
                        thread_solver.run_stop_ = stop;
                        scores[i] = thread_solver.solve(copies[i], *objectives[i]);
#ifdef OPTIMARU_EXT_RUN
                        ext_starts.leave(i);
#endif
                        if (scores[i] >= config_.stop.target_score) stop->store(true);
                    } catch (...) {
#ifdef OPTIMARU_EXT_RUN
                        ext_starts.leave(i);
#endif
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
    // A move of the caller's; `library`: added by a move library, whose moves
    // have a share of the steps of their own (move/move_table.hpp).
    struct SingleMove {
        AddedMove<Solution> move;
        bool library;
    };
    struct PairedMove {
        AddedPair<Solution> pair;
        bool library;
    };

    Settings config_;
    bool extension_moves_added_ = false;
    std::size_t libraries_asked_ = 0;  // how many of the move libraries have added their moves
    const Solution* library_solution_ = nullptr;  // and for which solution; compared, never read
    Neighborhoods nearby_;
    std::vector<SingleMove> single_moves_;  // add_move_operator
    std::vector<PairedMove> paired_moves_;  // add_ruin_recreate_move
    std::vector<std::unique_ptr<RuinOperator<Solution>>> ruin_operators_;
    std::vector<CustomRepair<Solution>> repair_operators_;
    std::function<std::unique_ptr<Acceptor>(const Score&)> acceptor_factory_;
    ConstructionFn<Solution> construction_;
    std::vector<std::function<std::unique_ptr<StopCriterion>()>> stop_criterion_factories_;
    // shared_ptr so the solver object stays movable.
    std::shared_ptr<std::atomic<bool>> stop_requested_ = std::make_shared<std::atomic<bool>>(false);
    // Run-scoped stop of one multi-start start (null outside solve_multistart).
    std::shared_ptr<std::atomic<bool>> run_stop_;

    // What `library` has to add for this engine and `solution`.
    void add_library_moves(const MoveLibrary* library, const Solution& solution) {
        LibraryMoves<Solution> added = library_moves(library, solution);
        for (auto& move : added.moves_) single_moves_.push_back({std::move(move), true});
        for (auto& pair : added.pairs_) paired_moves_.push_back({std::move(pair), true});
        for (auto& ruin : added.ruins_) ruin_operators_.push_back(std::move(ruin));
        for (auto& repair : added.repairs_) repair_operators_.push_back({std::move(repair), true});
    }

    // The search: construction has run, `editor` holds its solution. Leaves
    // the best solution found in place and returns its score.
    Score run(Editor<Solution>& editor, StopCondition& stop) {
        Solution& solution = editor.solution();
#ifdef OPTIMARU_EXT_RUN
        // The extension's look at this search (settings.hpp, extension
        // point), made before any early return so that it sees every end.
        ext::StepHook<Snapshot> ext_hook(config_.run.extension);
#endif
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
        RepairPool<Solution> repairs(repair, index, nearby_, config_.ruin_recreate,
                                     repair_operators_);
        MoveMixSampler<Solution> moves(config_, nearby_, index);
        BuiltinStrategies<Solution> strategies(config_, nearby_, index, repairs, ruins);
        StagnationKick<Solution> kick(config_.perturbation, repairs, ruins, moves);
        // The step's move table: every small move, every strategy and every
        // move of the caller an entry of its own.
        std::vector<UseCaseMove<Solution>> use_case_moves;
        for (const auto& [move, library] : single_moves_) {
            use_case_moves.push_back({move.op.get(), move.weight, library});
        }
        std::vector<std::unique_ptr<PairedRuinRecreateMove<Solution>>> paired;
        for (const auto& [pair, library] : paired_moves_) {
            paired.push_back(std::make_unique<PairedRuinRecreateMove<Solution>>(
                    pair.name, index, repair, *pair.ruin, *pair.repair, pair.size));
            use_case_moves.push_back({paired.back().get(), pair.weight, library});
        }
        MoveTable<Solution> table(config_, strategies.shares(), use_case_moves,
                                  MoveMixSampler<Solution>::kinds(config_.moves, solution));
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
        // What a move of the caller promises: under ScoreChecks::Full, and for
        // the first steps of each move of a library.
        MoveContractCheck<Solution> contract(editor);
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
        ClosingDescent closing(config_.acceptance, acceptor_factory_ != nullptr);
        // The acceptor of a search that starts over from a solution of that score.
        const auto fresh_acceptor = [&](const Score& score) -> std::unique_ptr<Acceptor> {
            if (closing.descending()) return std::make_unique<HillClimbing>();
            return stages.enabled() ? stages.acceptor(score) : new_acceptor(score);
        };

        // How it solves, 3: the stop condition, at the head of every step.
        while (!stop.should_stop(step, best_score, force_time_check)) {
            // The steps on which should_stop() has just read the clock.
            const bool time_checked = force_time_check || (step & 63) == 0;
            force_time_check = false;
#ifdef OPTIMARU_EXT_RUN
            // At the head of a step the extension may hand the search a
            // better best (ext::StepHook::exchange, which may pause the search
            // until `interrupted`): the search then goes on from it as from a
            // new best of its own, with a fresh acceptor.
            if (ext_hook.due(step)) {
                const auto paused = StopClock::now();
                const bool replaced =
                        ext_hook.exchange(best, best_score, [&stop] { return stop.interrupted(); });
                stop.pause(StopClock::now() - paused);
                if (replaced) {
                    Snapshot::restore(editor, best);
                    // restore() writes past the editor's list hooks.
                    if constexpr (Traits::shape == Shape::Sequence) index.build(solution);
                    current_score = editor.score();
                    best_score = current_score;
                    acceptor = fresh_acceptor(current_score);
                    stop.on_improvement(step);
                    stages.on_new_best(stop.progress());
                    steps_since_best_or_lns = 0;
                    lns_trigger = trigger.unimproved_step_trigger;
                    last_best_step = step;
                    if (config_.run.on_new_best) config_.run.on_new_best(step, best_score);
                }
                force_time_check = true;
            }
#endif
            // The descent at the end (AcceptanceSettings::closing_descent).
            if (time_checked && !stages.in_later_stage() && closing.starts(stop.progress())) {
                if (current_score < best_score) {
                    Snapshot::restore(editor, best);
                    // restore() writes past the editor's list hooks.
                    if constexpr (Traits::shape == Shape::Sequence) index.build(solution);
                    current_score = editor.score();
                }
                acceptor = fresh_acceptor(current_score);
                steps_since_best_or_lns = 0;
                lns_trigger = trigger.unimproved_step_trigger;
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
                // (In stages: with the history of the stage the search is in; in the
                // closing descent, one that takes nothing worse.)
                acceptor = fresh_acceptor(current_score);
                steps_since_best_or_lns = 0;
                lns_trigger = std::min(lns_trigger * 2, lns_trigger_cap);
            } else if (stalled && stages.enabled()) {
                // No kicks, and the next stage is not due: wait and ask again.
                // (Once a stage no longer fits in the budget none will: the
                // search goes on with the history it has.)
                steps_since_best_or_lns = 0;
            } else {
                // How it solves, 6: one draw from the move table picks the
                // step's move: a small move, a built-in strategy or a move
                // of the use case, each an entry of its own.
                const std::size_t entry_index = table.draw(rng, stages.in_later_stage());
                const auto& entry = table.entries()[entry_index];
                MoveOperator<Solution>* op = entry.op;
                const bool custom = entry.use_case;
                // A table that learns hears what the step spent and earned.
                bool learns = table.adaptive();
                const std::uint64_t work_before = editor.work();
                const Score score_before = current_score;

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
                    previewed = moves.sample(editor, rng, move, candidate_score, entry.kind);
                    entity_count = move.entity_count;
                } else {
                    if (custom) {
                        editor.track_touched_lists();
                        editor.written_by(op->name());
                        contract.before_apply(*op, entry_index, entry.library);
                    }
                    custom_entities.clear();
                    applied = op->apply(operator_context, rng, custom_entities);
                    if (applied) previewed = op->previewed(candidate_score);
                    if (custom) contract.after_apply(applied, previewed);
                    if (applied) {
                        if (!previewed) candidate_score = editor.score();
                        entities = custom_entities.data();
                        entity_count = static_cast<int>(custom_entities.size());
                    } else if (custom) {
                        // The use case's move found nothing to do: the step
                        // goes to a small move (one by MoveMix weights)
                        // instead of being lost, and the table hears
                        // nothing, so a move that is rarely possible does not
                        // cost the steps it cannot use.
                        // The failed attempt's trial is closed as before (it
                        // restores whatever the operator's bookkeeping
                        // touched) and the small move starts from a fresh one.
                        editor.end_trial(false);
                        editor.begin_trial();
                        editor.written_by(nullptr);
                        op = nullptr;
                        learns = false;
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
                        if (previewed) {
                            // Kept for good: its writes need no trial (which
                            // is empty, since a preview writes nothing).
                            editor.end_trial(true);
                            if (op == nullptr) {
                                moves.apply_previewed(editor, move);
                            } else {
                                op->apply_previewed(operator_context);
                                if (custom) contract.after_apply_previewed(candidate_score);
                            }
                        }
                    } else if (!previewed) {  // a previewed move was never applied
                        editor.begin_rollback();
                        if (op == nullptr) {
                            moves.undo(editor, move);
                        } else {
                            op->undo_last(operator_context);
                            if (custom) contract.after_undo();
                        }
                    }
                    if (!(accepted && previewed)) editor.end_trial(accepted);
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
                    editor.written_by(nullptr);  // the engine's own from here on, a kick's first
                }
                // Built-in strategies and caller-provided operators may scan
                // a neighbourhood or run a repair. Do not defer the clock
                // sample after those potentially expensive steps.
                if (op != nullptr || custom) force_time_check = true;
                if (learns) {
                    table.learn(entry_index, editor.work() - work_before, best_score,
                                std::max(best_score, current_score), score_before, current_score);
                }
            }
            acceptor->on_step_end(current_score);

            // How it solves, 9: a new best.
            if (current_score > best_score) {
                best_score = current_score;
                Snapshot::capture(best, solution);  // reuses the snapshot's storage
#ifdef OPTIMARU_EXT_RUN
                ext_hook.on_new_best();
#endif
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
#ifdef OPTIMARU_EXT_RUN
        ext_hook.finish(best, best_score);
#endif
        return best_score;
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
        if (!nearby_config.distance && !nearby_config.position) return;
        int n = 0;
        if constexpr (Traits::shape == Shape::Assignment) {
            n = Traits::entity_count(solution);
        } else if constexpr (Traits::shape == Shape::Sequence) {
            n = Traits::element_count(solution);
        }
        if (nearby_config.position)
            nearby_.build_on_line(n, nearby_config.size, nearby_config.position);
        else
            nearby_.build(n, nearby_config.size, nearby_config.distance);
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_SOLVER_HPP
