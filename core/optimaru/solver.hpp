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
#include "optimaru/score/levels.hpp"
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
#include "optimaru/accept/hard_price.hpp"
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
#include "optimaru/perturbation/stall_watch.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin_recreate_move.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/move/strategies/strategies.hpp"
#include "optimaru/stop/stop_condition.hpp"
#include "optimaru/utils/worker_threads.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Runs one solve:
//   1. construction: everything unassigned gets a placement (construct/construction.hpp), or the
//      use case's own construction runs (set_construction);
//   2. the search (run() below): one candidate move per step, judged by an Acceptor, until the
//      StopCondition fires. When it stalls, a ruin-and-recreate kick
//      (perturbation/stagnation_kick.hpp) or the next late-acceptance stage
//      (accept/history_stages.hpp) takes the step.
// Also precomputes nearby neighbours, takes custom operators and runs multi-start solves.
//
// docs/how-it-solves.md follows solve() and run() step by step; the steps are marked below as "How
// it solves, <n>".
//
// The loop itself holds no move. Every step draws from one table (move/move_table.hpp) of the small
// moves, the built-in strategies and the caller's moves, and the built-in parts use the same
// MoveOperator / RuinOperator / Acceptor interfaces a caller does.
//
//   optimaru::Solver<MySolution> solver(settings);
//   optimaru::Score best = solver.solve(solution, objective);
//
// The engine sees the solution only through SolutionTraits<Solution> and the Objective; constraints
// and all other domain knowledge live in the use case.
template <typename Solution>
class Solver {
    using Traits = SolutionTraits<Solution>;
    using Snapshot = SolutionSnapshot<Solution>;

public:
    Solver() = default;
    explicit Solver(Settings config) : config_(std::move(config)) {}

    // --- extension points for operator registration ---

    // Registers a custom move as an entry of the step's move table. `weight` is its part of
    // CustomMoveSettings::share, against a part of 1 for the small moves together. MoveOperator
    // (move/custom/operators.hpp) says what a move promises.
    void add_move_operator(std::unique_ptr<MoveOperator<Solution>> op, double weight = 1.0) {
        single_moves_.push_back({AddedMove<Solution>(std::move(op), weight), /*library=*/false});
    }

    // Registers a ruin and a repair as one custom move (PairedRuinRecreateMove): `ruin` picks a set
    // sized by `size`, `repair` puts it back, and the acceptor judges the result. `weight` as for
    // add_move_operator; `name` as MoveOperator::name(). Neither operator joins the pools below.
    void add_ruin_recreate_move(std::string name, std::unique_ptr<RuinOperator<Solution>> ruin,
                                std::unique_ptr<RepairOperator<Solution>> repair, RuinSize size,
                                double weight = 1.0) {
        paired_moves_.push_back({AddedPair<Solution>(std::move(name), std::move(ruin),
                                                     std::move(repair), size, weight),
                                 /*library=*/false});
    }

    // Registers a ruin operator; it joins the built-in ones under the same adaptive selection.
    void add_ruin_operator(std::unique_ptr<RuinOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_ruin_operator needs a ruin");
        ruin_operators_.push_back(std::move(op));
    }

    // Registers a repair (move/strategies/ruin_recreate/recreate/repair_pool.hpp); it joins the
    // built-in greedy / regret-k recreate under an adaptive selection of its own, in every ruin and
    // recreate of the search. Without one, nothing is drawn for the repair.
    void add_repair_operator(std::unique_ptr<RepairOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_repair_operator needs a repair");
        repair_operators_.push_back({std::move(op), /*library=*/false});
    }

    // Replaces the configured AcceptanceRule. Called with the current score, once per solve and per
    // kick.
    void set_acceptor_factory(std::function<std::unique_ptr<Acceptor>(const Score&)> factory) {
        acceptor_factory_ = std::move(factory);
    }

    // Replaces the built-in construction (construct/construction.hpp). Called once per solve,
    // before the search. It places only what the caller left unplaced, so a warm start keeps its
    // placements. `seed` is the start's run.seed; draw through utils/random.hpp.
    //
    // solve_multistart runs a copy on every start's thread at once, so whatever it refers to must
    // be safe to use concurrently. A long construction asks its settings' stop_requested every so
    // often and returns when it is true; the built-in construction places the rest. With a time
    // limit of 0 (construction only) stop_requested is not set.
    void set_construction(ConstructionFn<Solution> construction) {
        construction_ = std::move(construction);
    }

    // Adds a stop rule to the built-in limits (stop/stop_condition.hpp), asked after them. The
    // factory is called for every solve, and on every start's thread, so it must be safe to call
    // concurrently. A criterion that fires ends its own start only.
    void add_stop_criterion(std::function<std::unique_ptr<StopCriterion>()> factory) {
        stop_criterion_factories_.push_back(std::move(factory));
    }

    // The settings this solver was made with (a build's move extension reads
    // settings().run.extension).
    const Settings& settings() const { return config_; }

    // Stops a running solve() at its next step; it returns its best solution as usual. Thread-safe.
    // The flag is never cleared, or a request racing a starting solve would be lost: to solve
    // again, make a new Solver.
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
        // The moves of the caller's move libraries, once per engine too. A library that failed is
        // asked again by the next solve, which would otherwise run without its moves silently. The
        // moves may keep a reference to the solution.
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
            // The construction portfolio. As below, a time limit of 0 means construction only:
            // nothing interrupts it.
            std::function<bool()> interrupted;
            if (config_.stop.time_limit.count() > 0) {
                interrupted = [&stop] { return stop.interrupted(); };
            }
            run_construction_portfolio(editor, config_, nearby_, construction_,
                                       config_.construction.prebuilt, interrupted);
        } else {
            // When the time is up or a stop is requested, the construction places the rest without
            // a scan, so the solve ends near its limit. A time limit of 0 means construction only:
            // it then runs to the end.
            ConstructionSettings settings = config_.construction;
            if (config_.stop.time_limit.count() > 0) {
                settings.solve = &config_;
                settings.nearby = &nearby_;
                settings.stop_requested = [&stop] { return stop.interrupted(); };
            }
            if (construction_) {
                construction_(editor, settings, config_.run.seed);
                // Stopped early: the built-in construction places the rest.
                if (settings.stop_requested && settings.stop_requested()) {
                    Construction<Solution>::run(editor, settings);
                }
            } else {
                Construction<Solution>::run(editor, settings);
            }
        }
        return run(editor, stop);
    }

    // Shares a stop flag with this solver: setting it has the effect of request_stop(), and
    // request_stop() sets it. solve_parallel_starts (solver_config.hpp) gives every start the same
    // one.
    void share_stop_flag(std::shared_ptr<std::atomic<bool>> flag) {
        stop_requested_ = std::move(flag);
    }

    // Multi-start: config_.run.parallel_starts independent solves on copies of the solution (seeds
    // seed + i); the best one wins, the lowest start on ties. make_objective() is called once per
    // start, on the calling thread. Solution must be copy-constructible and copy-assignable.
    //
    // A start that reaches Limits::target_score stops the others at their next step. Which one gets
    // there first depends on the threads, so with a reachable target a seed does not fix the
    // result. request_stop() on this solver reaches every start.
    //
    // When a start throws, the others are stopped, every thread is joined and the first exception
    // is rethrown on the calling thread, with the solution left as it was.
    //
    // Operators registered on this solver (add_*_operator, add_ruin_recreate_move) may hold state
    // and are NOT copied to the starts; a build's move extensions and the move libraries are used
    // by every start. The acceptor and stop criterion factories and the construction are called on
    // every start's thread at once, so they must be safe to call concurrently.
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

        // Raised by the first start that fails or reaches the target; every start checks it once a
        // step.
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
    // A move of the caller's. `library`: from a move library, whose moves have a share of their
    // own.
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

    // The search. `editor` holds the constructed solution; leaves the best one found in place and
    // returns its score.
    Score run(Editor<Solution>& editor, StopCondition& stop) {
        Solution& solution = editor.solution();
#ifdef OPTIMARU_EXT_RUN
        // Made before any early return, so that it sees every end of the search.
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

        // Sequence shape: element -> (list, position) in O(1), kept in sync with every move.
        ElementIndex<Solution> index;
        if constexpr (Traits::shape == Shape::Sequence) index.build(solution);
        // Ruin & repair, shared by the stagnation kick and the strategies.
        GreedyRepair<Solution> repair(index, nearby_, config_.ruin_recreate,
                                      config_.unassigned_list);
        RuinPool<Solution> ruins(config_.ruin_recreate, ruin_operators_);
        RepairPool<Solution> repairs(repair, index, nearby_, config_.ruin_recreate,
                                     repair_operators_);
        MoveMixSampler<Solution> moves(config_, nearby_, index);
        BuiltinStrategies<Solution> strategies(config_, nearby_, index, repairs, ruins);
        StagnationKick<Solution> kick(config_.perturbation, repairs, ruins, moves);
        // The step's move table: small moves, strategies and the caller's moves.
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
        // Only simulated annealing and custom acceptors read the time gradient; skip the conversion
        // otherwise.
        const bool needs_time_gradient =
                static_cast<bool>(acceptor_factory_) ||
                config_.acceptance.rule == AcceptanceRule::SimulatedAnnealing;
        std::mt19937_64 rng(config_.run.seed);
        // Reused by the caller's operators. Not in SampledMove, which would then construct a
        // std::vector on every built-in move.
        std::vector<int> custom_entities;
        // Checks what a caller's move promises: always under ScoreChecks::Full, else for the first
        // steps of a library's move.
        MoveContractCheck<Solution> contract(editor);
        std::int64_t step = 0;
        // Strategies that evaluate thousands of candidates in one move ask this between batches, so
        // that a move cannot run far past the time limit.
        const std::function<bool()> stop_requested = [&] {
            return stop.should_stop(step, best_score, /*force_time_check=*/true);
        };
        operator_context.stop_requested = &stop_requested;
        // The best solution becomes the current one; its score.
        const auto back_to_best = [&] {
            Snapshot::restore(editor, best);
            // restore() writes past the editor's list hooks.
            if constexpr (Traits::shape == Shape::Sequence) index.build(solution);
            return editor.score();
        };
        // When the run since the last kick or stage counts as stalled.
        StallWatch stall(trigger.unimproved_step_trigger, item_count(solution), current_score);
        bool force_time_check = false;
        // Late acceptance in stages of growing history
        // (AcceptanceSettings::history_growth).
        HistoryStages stages(config_, acceptor_factory_ != nullptr, current_score, stop.progress());
        ClosingDescent closing(config_.acceptance, acceptor_factory_ != nullptr);
        // AcceptanceSettings::adaptive_penalty: what the search compares a score as.
        bool prices_hard = config_.acceptance.adaptive_penalty && !stages.enabled();
        HardPrice hard_price;
        if (prices_hard) {
            repair.set_hard_price(&hard_price);
            strategies.set_hard_price(&hard_price);
        }
        // The acceptor of a search that starts over from a solution of that score.
        const auto fresh_acceptor = [&](const Score& score) -> std::unique_ptr<Acceptor> {
            if (closing.descending()) return std::make_unique<HillClimbing>();
            return stages.enabled() ? stages.acceptor(score)
                                    : new_acceptor(hard_price.priced(score));
        };

        // How it solves, 3: the stop condition, at the head of every step.
        while (!stop.should_stop(step, best_score, force_time_check)) {
            // The steps on which should_stop() has just read the clock.
            const bool time_checked = force_time_check || (step & 63) == 0;
            force_time_check = false;
#ifdef OPTIMARU_EXT_RUN
            // The extension may hand over a better solution (ext::StepHook::exchange, which may
            // pause the search until `interrupted`). The search goes on from it with a fresh
            // acceptor, as from a new best.
            if (ext_hook.due(step)) {
                const auto paused = StopClock::now();
                const bool replaced =
                        ext_hook.exchange(best, best_score, [&stop] { return stop.interrupted(); });
                stop.pause(StopClock::now() - paused);
                if (replaced) {
                    current_score = back_to_best();
                    best_score = current_score;
                    acceptor = fresh_acceptor(current_score);
                    stop.on_improvement(step);
                    stages.on_new_best(stop.progress());
                    stall.start_run(current_score);
                    stall.on_new_best();
                    if (config_.run.on_new_best) config_.run.on_new_best(step, best_score);
                }
                force_time_check = true;
            }
#endif
            // The descent at the end (AcceptanceSettings::closing_descent).
            if (time_checked && !stages.in_later_stage() && closing.starts(stop.progress())) {
                if (current_score < best_score) {
                    current_score = back_to_best();
                }
                prices_hard = false;  // from here on hard comes first again
                hard_price = HardPrice{};
                acceptor = fresh_acceptor(current_score);
                stall.start_run(current_score);
                stall.on_new_best();
            }
            // How it solves, 4: stalled? The next stage if one is due, else a kick (5), else wait.
            // (A stage has converged only when a whole history has gone by without an improving
            // move.)
            const bool stalled = stall.stalled(stages.enabled() ? stages.min_patience() : 0);
            if (stalled && stages.enabled() &&
                stages.on_converged(stop.progress(), !trigger.enabled)) {
                acceptor = stages.start_next(stop.progress());
                stall.start_run(current_score);
            } else if (stalled && trigger.enabled) {
                // How it solves, 5: perturbation, half the time of the current solution (wanders
                // off) and half of the best one (looks around it).
                if (current_score < best_score &&
                    random_bool(rng, StagnationKick<Solution>::kFromBest)) {
                    current_score = back_to_best();
                }
                current_score = kick.apply(operator_context, current_score, best_score, rng);
                force_time_check = true;
                // The kicked solution becomes the current one whatever its score, with a fresh
                // acceptor, so that the small moves can improve it before it is judged. The best
                // solution is kept apart. In stages the acceptor has the current stage's history;
                // in the closing descent it takes nothing worse.
                acceptor = fresh_acceptor(current_score);
                stall.start_run(current_score);
                stall.on_kick();
            } else if (stalled && stages.enabled()) {
                // No kicks, and the next stage is not due: wait and ask again.
                stall.wait_again();
            } else {
                // How it solves, 6: one draw from the move table picks the step's move.
                const std::size_t entry_index = table.draw(rng);
                const auto& entry = table.entries()[entry_index];
                MoveOperator<Solution>* op = entry.op;
                const bool custom = entry.use_case;
                // A table that learns hears what the step spent and earned.
                bool learns = table.adaptive();
                const std::uint64_t work_before = editor.work();
                const Score score_before = current_score;

                // The candidate. `previewed`: scored from the objective's cached data and applied
                // only if accepted, which saves apply and undo for the many rejected moves.
                SampledMove move;  // the move mix's own move
                bool previewed = false;
                bool applied = true;  // false: the operator found no move
                Score candidate_score;
                const int* entities = move.entities;
                int entity_count = 0;
                // How it solves, 7: the candidate's score, incremental or a preview
                // (MoveMixSampler::sample).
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
                        // The caller's move found nothing to do: a small move takes the step, and
                        // the table hears nothing, so a move that is rarely possible costs no
                        // steps. Closing the trial restores whatever the operator touched.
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
                    if (prices_hard &&
                        hard_price.report(candidate_score, unfolded_soft<Solution>(candidate_score),
                                          item_count(solution))) {
                        // Priced from here on: what the acceptor remembers was not.
                        acceptor = fresh_acceptor(current_score);
                    }
                    const bool accepted = acceptor->accepts(
                            hard_price.priced(candidate_score), hard_price.priced(current_score),
                            hard_price.priced(best_score), entities, entity_count,
                            needs_time_gradient ? stop.progress() : 0.0, rng);
                    const MoveOutcome outcome =
                            classify_outcome(candidate_score, current_score, best_score, accepted);
                    if (accepted) {
                        // In stages, stagnation counts from the last improving move, because a
                        // stage starts far below the best. (With rounding noise in the soft level,
                        // sideways moves would count as improving here.)
                        if (stages.counts_improving_moves() && candidate_score > current_score) {
                            stall.wait_again();
                        }
                        current_score = candidate_score;
                        acceptor->on_accepted(entities, entity_count);
                        if (previewed) {
                            // Kept for good, so its writes need no trial (a preview has written
                            // nothing).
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
                    // The custom operator may have touched any list.
                    if constexpr (Traits::shape == Shape::Sequence) {
                        for (int l : editor.touched_lists()) index.reindex(solution, l);
                    }
                    editor.untrack_touched_lists();
                    editor.written_by(nullptr);  // the engine's own from here on, a kick's first
                }
                // These moves may have taken long, so read the clock at the next step.
                if (op != nullptr || custom) force_time_check = true;
                if (learns) {
                    table.learn(entry_index, editor.work() - work_before, best_score,
                                std::max(best_score, current_score), score_before, current_score);
                }
            }
            acceptor->on_step_end(hard_price.priced(current_score));
            stall.on_step(current_score);

            // How it solves, 9: a new best.
            if (current_score > best_score) {
                best_score = current_score;
                Snapshot::capture(best, solution);  // reuses the snapshot's storage
#ifdef OPTIMARU_EXT_RUN
                ext_hook.on_new_best();
#endif
                stop.on_improvement(step);
                stages.on_new_best(stop.progress());
                stall.on_new_best();
                if (config_.run.on_new_best) config_.run.on_new_best(step, best_score);
            }
            ++step;
        }

        Snapshot::restore(editor, best);
#ifdef OPTIMARU_EXT_RUN
        ext_hook.finish(best, best_score);
#endif
        return best_score;
    }

    // The caller's acceptor (set_acceptor_factory) or the configured rule, starting at
    // `initial_score`.
    std::unique_ptr<Acceptor> new_acceptor(const Score& initial_score) const {
        if (acceptor_factory_) return acceptor_factory_(initial_score);
        return make_acceptor<Solution>(config_, initial_score);
    }

    // Checked once here, so that no move has to handle a solution with nothing movable.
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

    // The entities, or in a sequence problem the elements.
    static int item_count(const Solution& solution) {
        if constexpr (Traits::shape == Shape::Assignment) {
            return Traits::entity_count(solution);
        } else {
            return Traits::element_count(solution);
        }
    }

    void build_nearby(const Solution& solution) {
        const NeighborSettings& nearby_config = config_.selection.nearby;
        if (!nearby_config.distance && !nearby_config.position) return;
        const int n = item_count(solution);
        if (nearby_config.position)
            nearby_.build_on_line(n, nearby_config.size, nearby_config.position);
        else
            nearby_.build(n, nearby_config.size, nearby_config.distance);
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_SOLVER_HPP
