// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SETTINGS_HPP
#define OPTIMARU_SETTINGS_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "optimaru/score/score.hpp"
// Only the plugin point, never the schemes umbrella: select/schemes.hpp
// includes this header back, so including it here would be a cycle. Which
// side of it wins depends on include order, so it built for some translation
// units and left SelectionScheme undefined for others.
#include "optimaru/select/scheme.hpp"

// Extension point: a build may put `optimaru/ext/run.hpp` on the include path.
// It defines optimaru::ext::RunExtension, settings of the build's own that
// every start of a solve carries (RunSettings::extension, and
// SolverConfigBase::extension in solver_config.hpp), and the hooks the engine
// calls with them: ext::StartGroup in the multi-start pools
// (Solver::solve_multistart, solve_parallel_starts) and ext::StepHook in the
// search (Solver::run). This repository has no such header, so none of it is
// compiled. docs/extending.md describes the contract.
#if __has_include("optimaru/ext/run.hpp")
#include "optimaru/ext/run.hpp"
#define OPTIMARU_EXT_RUN 1
#endif

namespace optimaru {

struct MoveLibrary;  // move/custom/move_library.hpp

// Plain structs, set field by field; every field has a working default. A
// solve's settings are grouped by the stage they act in, in the order a solve
// meets them (the Python SolverConfig has the same groups: optimaru/_config.py):
//
//   construction   the first solution
//   stop           when the search stops
//   perturbation   when a stalled search is kicked, and the kick
//   strategies     a step's move (one draw, move/move_table.hpp): each strategy, by its share
//   custom_moves   a step's move: each of the caller's operators, by its part of their share, and
//                  the caller's move libraries
//   moves          a step's move: each small move, by its weight on the steps left
//   selection      what a small move moves: nearby candidates, entity/value hints
//   acceptance     whether the candidate becomes the current solution
//   ruin_recreate  the ruin operators, their selection and the repair
//   run            seeds, parallel starts, callbacks, debugging aids
//
//   optimaru::Settings settings;
//   settings.stop.time_limit = std::chrono::seconds(10);
//   settings.acceptance.rule = optimaru::AcceptanceRule::LateAcceptance;

// When the solve stops: as soon as ANY configured limit is hit.
struct Limits {
    // Total wall time (always active), counted from started_at.
    std::chrono::milliseconds time_limit{std::chrono::seconds(30)};
    // When time_limit started counting. The default (a default-constructed
    // time_point) is the start of the engine's solve(); a caller that does
    // work of its own before it (reading the problem, building matrices,
    // seeding a start) sets the moment its own call began, so that work
    // counts too. The Python solve() and solve_request() of every use case
    // set it on entry (SolverConfigBase::started_at). Every start of a
    // multi-start run shares it, and so do the stages of a solve that runs
    // the engine more than once, unless a stage sets a time limit of its own
    // from what is left, and then resets it.
    std::chrono::steady_clock::time_point started_at{};
    // Wall time since the last new best (0 = disabled).
    std::chrono::milliseconds stall_time_limit{0};
    // Local-search steps (0 = disabled).
    std::int64_t step_limit = 0;
    // Steps since the last new best (0 = disabled).
    std::int64_t stall_step_limit = 0;
    // Stop once the best score reaches this (default never fires).
    Score target_score = Score::unreachable();
};

// The construction step that assigns everything left unassigned before local
// search starts. With `difficulty` set, entities/elements are placed in
// DECREASING difficulty order (first fit decreasing); otherwise in index order
// (first fit).
//
// The construction portfolio (construct/construction_extension.hpp): the
// use case's own construction (or the built-in one) and the constructions
// registered for its solution type, as entries 0, 1, 2, ...
enum class ConstructionPortfolioMode {
    Off,     // only the use case's own or the built-in construction (the default)
    Rotate,  // start i of a multi-start run uses entry i mod n
    Best,    // every start runs every entry and keeps the best
};

class Neighborhoods;
struct Settings;

struct ConstructionSettings {
    std::function<double(int entity_index)> difficulty;

    ConstructionPortfolioMode portfolio = ConstructionPortfolioMode::Off;
    // Best: the wall time every entry together may take, per start. 0 means
    // kDefaultPortfolioShare of Limits::time_limit.
    double portfolio_seconds = 0.0;
    static constexpr double kDefaultPortfolioShare = 0.1;
    // Which start of a multi-start run this solve is (0 for a single start);
    // Rotate picks its entry with it. The multi-start pools set it
    // (Solver::solve_multistart, solve_parallel_starts).
    int start = 0;
    // The use case built this start itself, before Solver::solve (its own
    // construction, not a caller's warm start): the solve then treats the
    // solution as entry 0 of the portfolio (run_construction_portfolio with
    // built = true). Without it, a solve whose solution has something placed
    // is a warm start and runs no portfolio.
    bool prebuilt = false;

    // Filled in by the solver for the entries of a portfolio, and only then
    // (null / empty otherwise): the solve's settings and nearby lists, and
    // whether the construction should give up now (a stop request, the time
    // limit or the portfolio's budget). A construction that loops long asks
    // stop_requested every so often and returns when it answers true; the
    // solver places what it left with the built-in construction.
    const Settings* solve = nullptr;
    const Neighborhoods* nearby = nullptr;
    std::function<bool()> stop_requested;
};

// The small moves: each is an entry of the step's move table
// (move/move_table.hpp), with its weight's part of the steps the built-in
// strategies and the use case's moves leave.
// Weights need not sum to 1; a weight of 0 disables the move. A move the
// solution can never make (e.g. tail swap with a single list) has no share,
// and one that does not apply where its step drew it (2-opt on a list of
// one element) is made as a relocate.
struct MoveMix {
    // Assignment shape
    double change_weight = 0.75;  // reassign one entity
    double swap_weight = 0.25;    // swap two entities' values

    // Sequence shape
    double relocate_weight = 0.5;   // move one element
    double list_swap_weight = 0.3;  // swap two elements
    double two_opt_weight = 0.2;    // reverse a segment within one list
    // Or-opt: relocate a short segment (2-3 consecutive elements) intact.
    double or_opt_weight = 0.0;
    // 2-opt* (tail swap): exchange the tails of two lists at random cut
    // points — the classic inter-route VRP move. Needs >= 2 lists.
    double tail_swap_weight = 0.0;
    // CROSS-exchange: swap a run of elements in one list with a run in
    // another (the runs may differ in length, and one may be empty, which
    // makes it a segment relocate). Each draw takes 0..cross_exchange_max_run
    // elements from each side (at least one in total), so the default covers
    // every length pair up to 3x3. It is the move that rebalances load between
    // routes.
    //
    // Why the other inter-list moves do not cover it: the tail swap can only
    // cut once per list, so it cannot move work out of the MIDDLE of a route,
    // and relocate/or-opt move elements one way only, so shifting work from a
    // full route to a full one has to pass through an overloaded intermediate
    // state that a hard capacity constraint rejects. Exchanging both ways at
    // once keeps every intermediate feasible.
    double cross_exchange_weight = 0.0;
    // Longest run CROSS-exchange may take from either side.
    int cross_exchange_max_run = 3;
};

// Nearby selection. When `distance` is set (the domain distance between two
// entities (assignment shape) or elements (sequence shape)), the engine
// precomputes each one's `size` nearest neighbours and biases swap partners /
// relocate targets toward them with probability `probability`. The same lists
// drive the related ruin and the nearby-restricted repair.
//
// A distance that is the difference of two numbers (start times, say) is given as `position`, the
// number of one entity, instead: the lists are the same and take O(n log n) to build, not O(n^2).
struct NeighborSettings {
    std::function<double(int, int)> distance;
    std::function<double(int)> position;  // used when set, `distance` is not read then
    int size = 20;
    double probability = 0.8;
};

// The acceptance rule local search judges each candidate move by.
enum class AcceptanceRule {
    HillClimbing,
    LateAcceptance,
    EntityTabu,
    SimulatedAnnealing,
    GreatDeluge,
    StepCountingHillClimbing,
    RecordToRecordTravel,
};

// The acceptance rule and its parameters.
struct AcceptanceSettings {
    AcceptanceRule rule = AcceptanceRule::LateAcceptance;

    std::size_t history_length = 400;  // LateAcceptance
    // LateAcceptance only: search in stages of growing history. A longer
    // history explores more widely and converges later, so the right length
    // depends on the time there is, which one fixed number cannot follow: a
    // short one converges in a fraction of a second on a small instance and
    // leaves the rest of the budget to the kicks alone. Above 1, this is the
    // factor from one stage to the next: once the search has converged and no
    // new best has come for four times as long as the next stage would take (at
    // once, where ruin & recreate is off), the acceptor starts over from the
    // start's score with the history this much longer, provided that stage
    // still fits in the budget (a stage is taken to last the factor times the
    // one before). The search goes on from the current solution and the best
    // one is kept as always, so a stage that finds nothing costs its time and
    // the kicks that would have fired in it. The history stops growing at
    // 2^20 entries (16 MB per start); from there a stage restarts with that
    // length. 1 or less = off.
    //
    // Set it for a solve that starts from a construction, and for no other
    // (a use case asks nothing_placed(), construct/construction.hpp). A stage
    // starts over from the start's score, which loosens the search only where
    // it began well below where it stands. On a warm start from a solved
    // solution the start's score is where the search stands: a stage loosens
    // nothing there, and it is taken at a stall in the place of the kick that
    // is due, so a search whose improvements are the kicks' would return its
    // start. The engine guards the plainest case itself: a search that stalls
    // before it has found anything better than its start has no stages from
    // there on, and goes on as it does without them. That holds for a
    // construction too: one that no move improves runs without stages for the
    // whole solve, also when a kick finds something later.
    //
    // A stage does not know the stall limits: it walks below the best for a
    // while, so a stall_time_limit or stall_step_limit shorter than a stage
    // ends the solve inside it, with the best solution so far.
    //
    // Stages also change when a ruin & recreate kick fires: a kick's acceptor
    // has the history of the stage the search is in, stagnation counts from
    // the last improving move (a stage starts far below the best), and a kick
    // waits at least two histories, so unimproved_step_trigger has less
    // effect the longer the history gets.
    double history_growth = 0.0;
    // With history_growth: what CustomMoveSettings::share is
    // multiplied by once late acceptance has started over for the first
    // time. The first stage is the descent from the start, where a use
    // case's macro moves do their work at the share it set. A later stage
    // takes worse solutions for a long while, and macro moves that each make
    // a pass over the solution then take the steps of the moves that polish. 1
    // = the same share throughout; 0 = custom operators in the first stage
    // only.
    double later_stage_custom_move_share = 1.0;
    // LateAcceptance only: the part of the solve, at its end, that descends.
    // Late acceptance walks down slowly and has the improving moves of a plain
    // descent left at every step until it converges, which takes it longer the
    // larger the problem is. A limit that comes first returns such a solution.
    // Above 0, the search goes back to its best solution when this part of the
    // time or of the steps is left and takes no worse one from there (hill
    // climbing). A descent that stalls is kicked as any stalled search, and the
    // kicked solution descends again. A search in a later stage of
    // history_growth has no such end: a stage starts only where it fits in
    // what is left. 0 = off.
    double closing_descent = 0.0;
    int tabu_tenure = 7;  // EntityTabu
    // SimulatedAnnealing: the starting temperature, cooling to 0 over the
    // solve. (0, 0) with a start_temperature_fraction above 0 is automatic:
    // hard 0 (a hard-worse move is never taken) and soft = the fraction of
    // the magnitude of the start's soft level, at least 1 (the soft level
    // alone: a medium level the domain folds into the engine's soft does not
    // count; see unfolded_soft in score/levels.hpp for what that reading
    // is exact for). (0, 0) with a fraction of 0 accepts no worsening move
    // at all.
    Score start_temperature{0, 0.0};
    double start_temperature_fraction = 0.0;
    // GreatDeluge: how much the water level rises per step.
    Score water_level_step{0, 0.0};
    std::int64_t recount_interval = 400;  // StepCountingHillClimbing

    // RecordToRecordTravel: the acceptable soft-score gap below the best
    // score, shrinking linearly from start to end over the solve. Both are
    // fractions of the initial score's soft magnitude (the autofit form), so
    // they need no per-instance tuning. The schedule spans the step limit,
    // or 10^6 steps when there is none.
    double rrt_start_gap = 0.02;
    double rrt_end_gap = 0.0;
};

// The perturbation: when the search counts as stalled and the kick it takes
// then (perturbation/stagnation_kick.hpp). After
// unimproved_step_trigger steps or more in which the run since the last kick
// has not beaten its own best (perturbation/stall_watch.hpp), one kick runs: an
// adaptively selected ruin operator (RuinRecreateSettings) removes a fraction
// of the solution, the repair rebuilds it, polish_steps hill-climbing moves
// repair the seams, and the result becomes the new incumbent unconditionally
// with a fresh acceptor (the best-solution snapshot is the safety net).
struct PerturbationSettings {
    bool enabled = false;
    std::int64_t unimproved_step_trigger = 5000;
    double min_ruin_fraction = 0.10;
    double max_ruin_fraction = 0.30;
    // Absolute cap on entities ruined per kick (Ropke & Pisinger's q <= ~60):
    // on large instances an uncapped fractional ruin (10-30% of thousands)
    // makes every kick expensive and unrecoverable within polish_steps, so the
    // unconditional-incumbent kick destroys more progress than it enables.
    int max_ruin_count = 60;
    std::int64_t polish_steps = 5000;
};

// What every ruin & recreate shares (the kick, ruin & recreate as a move, the
// iterated local search): the ruin operators in the pool, the adaptive
// selection over them, and the repair.
struct RuinRecreateSettings {
    // Operator adaptation. RouletteWheel is w = decay*w + (1-decay)*reward,
    // rewards indexed by MoveOutcome (NewBest / Better / Accepted / Rejected);
    // see select/ for the other three schemes.
    SelectionScheme selection_type = SelectionScheme::RouletteWheel;
    double operator_decay = 0.8;
    std::vector<double> rewards{33.0, 9.0, 3.0, 0.0};
    // SegmentedRouletteWheel: iterations per weight-update segment.
    std::int64_t selection_segment_length = 100;
    // AlphaUcb: exploration weight; <= 0.1 is the usual choice.
    double selection_alpha = 0.05;

    // Which ruin operators join the adaptive pool, on top of the always-on
    // random / related / worst trio. Both are sequence-shape strategies and
    // fall back to the random ruin on assignment solutions (see their headers).
    bool sisr_ruin = true;   // substring removal (Christiaens & Vanden Berghe)
    bool route_ruin = true;  // empty whole lists
    int sisr_max_string_removals = 3;
    int sisr_max_string_size = 12;

    // Recreate settings. (The list the repair never places into, a virtual
    // unassigned pool, is Settings::unassigned_list.)
    // regret_k >= 2 switches the repair from plain cheapest-insertion to
    // regret-k: instead of taking elements in random order, repeatedly insert
    // the element with the largest gap between its best and its k-th best
    // placement — the one that will suffer most if it waits. Costs one extra
    // pass over the pending elements per insertion, and on time-windowed
    // instances routinely buys more than it costs. 0/1 = plain greedy.
    int regret_k = 3;
    // SISR's "blinking": skip evaluating a candidate placement with this
    // probability, so the repair is not deterministically greedy and repeated
    // kicks on the same hole explore different rebuilds. 0 disables it.
    double blink_rate = 0.01;

    // Hill-climbing small moves polishing each kick before it becomes the
    // incumbent. NOT counted against step_limit.
};

// What the move mix moves: the guided entity/value hooks (assignment shape;
// either may return -1 to fall back to a uniform draw) and nearby selection.
struct SelectionSettings {
    std::function<int(std::mt19937_64&)> entity_hint;
    std::function<int(std::mt19937_64&, int entity_index)> value_hint;
    NeighborSettings nearby;
};

// The caller's MoveOperators (Solver::add_move_operator): their entries in
// the step's move table (move/move_table.hpp), beside the small moves and
// the built-in strategies.
struct CustomMoveSettings {
    // How much of the steps the strategies leave the caller's MoveOperators
    // compete for: this share is divided between the small moves together (a
    // part of 1) and the caller's moves (each its weight, 1 unless
    // add_move_operator is given another). At 1, one move of weight 1 gets
    // half the steps and the small moves the other half; at 0.2, a tenth.
    // 0 leaves the caller's moves out.
    double share = 1.0;
    // Move libraries: moves built apart from the engine and loaded into the
    // program (move/custom/move_library.hpp). Every engine with these
    // settings asks each of them for its moves, in this order. They stay the
    // property of whoever loaded them, who never unloads them.
    std::vector<const MoveLibrary*> libraries;
    // How many of ALL steps the libraries' moves take together, divided
    // between them by their weights, whatever the strategies and `share` give
    // the others: at 0.1 one step in ten tries a library's move, and the other
    // nine are drawn as they would be without one. 0 leaves the libraries'
    // moves out, 1 leaves every other move out. Without a library nothing is
    // set aside. A table that learns (MoveSelectionSettings::adaptation)
    // moves these shares like every other. A ruin or a repair that a library
    // adds to the engine's pools is outside this share: it runs when the
    // engine's own ruin and recreate do.
    double library_share = 0.1;
};

// How the step's move table (move/move_table.hpp) chooses among its
// entries: every small move, every built-in strategy and every move of the
// use case.
struct MoveSelectionSettings {
    // 1 (the default) or less: every entry is drawn on its configured share. Above
    // 1 the table learns: an entry's share is its configured one times a
    // factor in [1/adaptation, adaptation], what the entry gains per unit of
    // work (Editor::work, a count: a seed still gives the same run) over the
    // mean of all entries. The scaled shares are then brought back to a sum
    // of 1, so a small entry among entries scaled down can end beyond that
    // factor of its share.
    //
    // WHY IT IS OFF BY DEFAULT. Measured on 0.17.1 at 30 s, three seeds, four
    // instances per use case: learning helps routing (vehicle routing at 2:
    // 25 better / 2 equal / 9 worse than the configured shares held fixed,
    // fleet 11 better / 1 worse; at 8: 23 / 0 / 13) and hurts where the
    // table is change and swap alone (maintenance scheduling at 2: 0 / 0 /
    // 12; sports league at 8: 1 / 0 / 11). A swap seldom improves the score
    // but moves the search sideways to where a change can; what an entry
    // "gains" does not see that, so the table learns to starve it. Crediting
    // accepted moves too (the ruin pool's outcome rewards) drew the same
    // shares. A use case turns it on in its solver where it measured that it
    // pays (vehicle routing).
    double adaptation = 1.0;
};

// The built-in strategies: each an entry of the step's move table
// (move/move_table.hpp, one draw per step), with its weight as its share
// of all steps. Weights that add up to 1 or more leave no step for the small
// moves or the use case's own moves (they then share every step in
// proportion), so keep their sum well below 1.
struct StrategySettings {
    // Destroy-and-repair as an ORDINARY move, in addition to the stagnation
    // kick (PerturbationSettings): a small ruin is applied, repaired, scored, and UNDONE if the
    // acceptor rejects it. Implemented as a move operator plugin
    // (move/strategies/ruin_recreate/ruin_recreate_move.hpp) drawn on this share of steps.
    // The candidate is judged by the normal acceptance criterion. The kick
    // is the opposite — rare and unconditional.
    // 0 disables it, which is the default.
    double ruin_recreate_weight = 0.0;
    // Ruin size for the as-a-move form. Much smaller than a kick's: it has to
    // be cheap enough to run every few steps and small enough that the
    // acceptor sees a local change rather than a restart.
    int ruin_recreate_max_ruin = 12;

    // ---------------------------------------------------------------------
    // Built-in search strategies
    // ---------------------------------------------------------------------
    // Neighbourhoods too expensive to fire every step, and too useful to leave
    // out. Each is a MoveOperator in move/strategies/, one file per strategy, implementing the
    // same interface a caller gets from Solver::add_move_operator(); these weights are the
    // share of all steps that draws that plugin.
    //
    // WHY A WEIGHT AND NOT ADAPTIVE SELECTION. The obvious next step is to drop
    // these numbers into the adaptive pool that already weights the ruin
    // operators and let it learn them. That was tried and measured, and it
    // loses badly (RC2_10_5, 1000 customers, 120s, vs best known: +8.1% at
    // these weights, +12.9% adapting on reward-per-evaluation, +16.6% also
    // dividing the draw probability by measured cost). The reason is
    // structural, not a tuning miss: RouletteWheel adapts an EMA of the reward
    // with operator_decay, whose default 0.8 remembers about five applications.
    // That is the right memory for the ruin pool — a handful of similar-cost
    // operators, each applied at a kick and each succeeding often enough to
    // register. The move pool is the opposite: the ordinary move mix improves
    // roughly once in 10^5 draws late in a large solve, so its EMA sits at zero
    // essentially always, and ANY operator with a non-zero recent reward
    // outbids it — however much of the clock it burns. Weighting the move pool
    // adaptively needs a scheme that can represent a rare-success operator's
    // long-run rate. The step's move table has one now
    // (MoveSelectionSettings::adaptation: gain per unit of work on a long
    // discounted window, as a factor on these weights), and what it was
    // measured to do is recorded there: it is off by default, and these
    // weights stay what a solve starts from.
    //
    // descent: best-improvement over one nearby pair, repeated until that pair
    // is locally optimal. The neighbourhood is per shape — sequence: two
    // geometrically nearby routes, every relocation between them, both
    // directions; assignment: a nearby entity pair, every value of each entity plus
    // the swap of the two. See move/strategies/descent.hpp.
    //
    // What the right weight is depends entirely on how big that neighbourhood
    // is, and for assignment that is the size of the VALUE RANGE — one sweep costs
    // ~2 * value_count score evaluations against an ordinary step's one. With 40
    // employees (employee-scheduling) a percent-scale weight spends a sensible
    // slice of the budget and pays for itself; with a 40x25 slot x room grid
    // (school-timetabling) the same weight spends over 90% of the budget on
    // descent and starves the move mix. Weight by the value range, and measure.
    double descent_weight = 0.0;
    // Give up on a neighbourhood after this many improving passes, so one
    // application cannot run away on a large pair.
    int descent_max_sweeps = 4;

    // Sequence-only intensification. When enabled, descent evaluates the
    // granular neighbourhood around one nearby route pair instead of only
    // relocate moves: Exchange(1,0), Exchange(1,1), 2-opt, 2-opt* and small
    // CROSS-exchange moves. This is intentionally opt-in because a full
    // route-pair neighbourhood is much more expensive than the assignment
    // entity/value descent used by rostering and timetabling.
    bool granular_descent = false;
    int granular_descent_max_segment = 2;
    int granular_descent_candidate_routes = 4;

    // route_elimination: empty the smallest list into the others in one atomic
    // move, so the acceptor sees the net effect of losing its depot legs
    // rather than the uphill intermediates that relocating one element at a
    // time creates. See move/strategies/route_elimination.hpp.
    double route_elimination_weight = 0.0;
    // Do not attempt lists longer than this — beyond a certain size the
    // reinsertion is both expensive and hopeless.
    int route_elimination_max_size = 12;

    // ejection_chain: break a hard constraint on purpose (insert an element of
    // the source list, or take the best-soft relocation that is infeasible),
    // then apply strictly hard-improving relocations and swaps until the hard
    // score is back, and let the acceptor judge the whole chain. This reaches
    // the slack shifts a tightly packed instance needs, every one of which is
    // uphill alone. See move/strategies/ejection_chain.hpp.
    double ejection_chain_weight = 0.0;
    // Give up (and undo) after this many repair operations.
    int ejection_chain_max_steps = 24;
    // Lists searched per element during the repair: those of its nearest
    // neighbours, in nearby order.
    int ejection_chain_candidate_lists = 4;
    // Score evaluations one chain may spend, seed and repair together; a
    // chain that runs out is undone like one that stalls. This, not the step
    // cap, is what bounds the cost of a chain on long lists (candidate
    // collection between evaluations is not counted, but it is bounded by
    // the nearby size and ejection_chain_candidate_lists).
    std::int64_t ejection_chain_max_evaluations = 50000;

    // iterated_local_search (sequence only): one ILS iteration as a move — a small
    // ruin from the adaptive ruin pool, the greedy repair, then a granular
    // first-improvement descent (relocate, swap, 2-opt, 2-opt*, Or-opt, CROSS
    // around every element's nearby neighbours) until the touched lists are
    // locally optimal. The acceptor judges the local optimum. The first
    // iteration only descends, so the construction result is a local optimum
    // before anything is perturbed. Needs nearby selection and a calculator
    // that serves previews; it declines every draw otherwise. See
    // move/strategies/iterated_local_search.hpp and granular_local_search.hpp.
    double iterated_local_search_weight = 0.0;
    // Elements ruined per iteration, uniform in [min, max].
    int iterated_local_search_min_ruin = 5;
    int iterated_local_search_max_ruin = 15;
    // Longest Or-opt segment the descent relocates (1 disables Or-opt).
    int iterated_local_search_max_segment = 3;
    // Evaluations one descent may spend before it stops where it is. At O(1)
    // previews five million evaluations is on the order of a quarter second;
    // where a preview costs O(route) (a decomposed assembly, a plan with
    // waiting) the descent instead consults the solver's stop condition every
    // thousand evaluations and stops at the time limit, so this cap is the
    // only bound just for a solve without a wall-clock limit. Lower caps
    // truncate the descents
    // that matter: with one million, CVRPLIB X-n895-k37 (37 routes of ~24
    // stops) goes from 4.3 / 5.7% to 6.1 / 6.0% gap at 60 seconds.
    std::int64_t iterated_local_search_max_evaluations = 5000000;
    // Which elements an iteration's descent examines. false: every element of a list the ruin,
    // the repair or an improving move touched (and of every list changed since the last
    // iteration). true: only the elements a change gave a new predecessor, successor or list
    // (GranularLocalSearch::mark_changed), the "promising nodes" of the localized descents of the
    // routing literature (selective vertex caching, Accorsi & Vigo 2021). On long lists an
    // iteration then costs a small fraction of a whole-list descent, so many more iterations fit in
    // a time limit; the descent then no longer ends in a local optimum over every changed list (an
    // element whose neighbour moved elsewhere is not looked at again).
    bool iterated_local_search_near = false;
};

// Seeds, parallel starts, callbacks and debugging aids.
struct RunSettings {
    std::uint64_t seed = 0;

    // ScoreChecks::Full re-verifies the incremental score against a full
    // recompute after every move (debugging aid; orders of magnitude slower).
    ScoreChecks score_checks = ScoreChecks::Off;

    // Multi-start: solve_multistart() runs this many independent searches
    // (seeds seed, seed+1, ...) on threads of their own and keeps the best.
    int parallel_starts = 1;

    // Called with (step, score) on every new best, from the solving thread.
    std::function<void(std::int64_t, const Score&)> on_new_best;

#ifdef OPTIMARU_EXT_RUN
    // The build's own run settings (see the extension point above).
    ext::RunExtension extension;
#endif
};

// Everything one solve is configured with, by stage of the solve.
struct Settings {
    ConstructionSettings construction;
    Limits stop;
    PerturbationSettings perturbation;
    StrategySettings strategies;
    CustomMoveSettings custom_moves;
    MoveSelectionSettings move_selection;
    MoveMix moves;
    SelectionSettings selection;
    AcceptanceSettings acceptance;
    RuinRecreateSettings ruin_recreate;
    RunSettings run;

    // Sequence shape: the list holding unplaced elements, a virtual unassigned
    // pool, or -1 for none. One field, read by every built-in that must know
    // the pool:
    //  - the ruin-and-recreate repair, and the iterated local search's,
    //    never place into it. Without that, a ruin on a tightly loaded
    //    instance ends with the elements that fit nowhere parked in the pool,
    //    a lexicographic loss the kick then makes the incumbent and one the
    //    ordinary moves never undo (nothing but a chain re-assigns). With it
    //    the leftover lands on the least overloaded list instead, a hard
    //    breach the next few relocations and swaps mend. Measured on CVRPLIB
    //    X-n289-k60 (99.7% loaded): with the pool open the search stalls at
    //    its first kick;
    //  - the ejection chain seeds half its chains from it while it is
    //    non-empty, and never moves anything into it;
    //  - the descents (Descent, GranularLocalSearch) neither reorder it nor
    //    move elements in or out of it: its order carries no score, and
    //    assigning or unassigning is the repair's and the chain's job, where
    //    hard feasibility is judged as a whole.
    int unassigned_list = -1;
};

}  // namespace optimaru

#endif  // OPTIMARU_SETTINGS_HPP
