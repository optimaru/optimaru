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
// Not select/schemes.hpp: it includes this header back.
#include "optimaru/select/scheme.hpp"

// Extension point: a build may put `optimaru/ext/run.hpp` on the include path. It defines
// ext::RunExtension (settings of its own, carried by every start) and the hooks the engine calls
// with them, ext::StartGroup and ext::StepHook. This repository has no such header;
// docs/build-extensions.md describes the contract.
#if __has_include("optimaru/ext/run.hpp")
#include "optimaru/ext/run.hpp"
#define OPTIMARU_EXT_RUN 1
#endif

namespace optimaru {

struct MoveLibrary;  // move/custom/move_library.hpp

// Plain structs, set field by field; every field has a working default. They are grouped by the
// stage they act in, as in the Python SolverConfig:
//
//   construction   the first solution
//   stop           when the search stops
//   perturbation   when a stalled search is kicked, and the kick
//   strategies     the built-in strategies' shares of the steps
//   custom_moves   the caller's moves and move libraries
//   moves          the small moves' weights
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
    // When time_limit started counting; by default the start of the engine's solve(). A caller that
    // works before it (reading the problem, building matrices) sets the moment its own call began.
    // Every start of a multi-start run shares it.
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

// How everything left unassigned is placed before the search starts: in decreasing `difficulty`
// when it is set (first fit decreasing), else in index order.
//
// The construction portfolio (construct/construction_extension.hpp) chooses among the use case's
// own construction (or the built-in one), entry 0, and those registered for its solution type.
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
    // Best: wall time all entries together may take, per start. 0 = kDefaultPortfolioShare of the
    // time limit.
    double portfolio_seconds = 0.0;
    static constexpr double kDefaultPortfolioShare = 0.1;
    // Which start of a multi-start run this is (0 for a single start). Set by the multi-start
    // pools; Rotate picks its entry with it.
    int start = 0;
    // The use case built this start itself, so it counts as entry 0 of the portfolio. Without it a
    // solution with something placed is a warm start and runs no portfolio.
    bool prebuilt = false;

    // Filled in by the solver for the entries of a portfolio, null / empty otherwise: the solve's
    // settings, its nearby lists, and whether to give up now. A long construction asks
    // stop_requested every so often and returns when it is true; the built-in construction places
    // the rest.
    const Settings* solve = nullptr;
    const Neighborhoods* nearby = nullptr;
    std::function<bool()> stop_requested;
};

// The small moves' weights, which divide the steps the strategies and the caller's moves leave.
// They need not sum to 1; 0 disables a move. A move the solution can never make gets no share, and
// one that does not apply where it was drawn becomes a relocate.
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
    // 2-opt* (tail swap): exchange the tails of two lists at random cut points. Needs >= 2 lists.
    double tail_swap_weight = 0.0;
    // CROSS-exchange: swap a run of 0..cross_exchange_max_run elements with one in another list. It
    // moves work both ways at once, so two full routes can trade load without passing through an
    // overloaded state, which relocate, or-opt and the tail swap cannot do.
    double cross_exchange_weight = 0.0;
    // Longest run CROSS-exchange may take from either side.
    int cross_exchange_max_run = 3;
};

// Nearby selection. With `distance` (between two entities or elements) set, each one's `size`
// nearest neighbours are precomputed, and swap partners and relocate targets are drawn from them
// with `probability`. The related ruin and the repair use the same lists.
//
// When the distance is the difference of two numbers (start times, say), give `position` instead:
// same lists, O(n log n) instead of O(n^2) to build.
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
    // LateAcceptance only: search in stages of growing history. Above 1, it is the factor from one
    // stage to the next: when the search has converged and the next stage still fits in the budget,
    // the acceptor starts over from the start's score with a history this much longer (up to 2^20
    // entries). A short history converges fast and a long one explores wider, so the length follows
    // the time there is. 1 or less = off.
    //
    // Set it only for a solve that starts from a construction (nothing_placed(),
    // construct/construction.hpp). A stage loosens the search only where the start's score is well
    // below the current one; on a warm start it would just take the place of a kick. A search that
    // stalls before it has beaten its start runs without stages for the rest of the solve.
    //
    // Stages do not know the stall limits: a stall_time_limit or stall_step_limit shorter than a
    // stage ends the solve inside it. They also delay the kicks: stagnation counts from the last
    // improving move, and a kick waits at least two histories.
    double history_growth = 0.0;
    // LateAcceptance only: the last part of the solve (0..1 of the time or the steps) that goes
    // back to the best solution and takes only moves that are not worse. Late acceptance has not
    // converged yet when the limit comes early for the problem's size. Skipped in a later stage of
    // history_growth. 0 = off.
    double closing_descent = 0.0;
    int tabu_tenure = 7;  // EntityTabu
    // SimulatedAnnealing: the starting temperature, cooling to 0 over the solve. (0, 0) with a
    // start_temperature_fraction above 0 is automatic: hard 0 and soft = that fraction of the
    // start's soft magnitude, at least 1 (a medium level folded into the soft is not counted, see
    // unfolded_soft in score/levels.hpp). (0, 0) with a fraction of 0 takes no worsening move.
    Score start_temperature{0, 0.0};
    double start_temperature_fraction = 0.0;
    // GreatDeluge: how much the water level rises per step.
    Score water_level_step{0, 0.0};
    std::int64_t recount_interval = 400;  // StepCountingHillClimbing

    // RecordToRecordTravel: the acceptable gap below the best score, shrinking linearly from start
    // to end over the step limit (10^6 steps when there is none). Fractions of the initial score's
    // soft magnitude.
    double rrt_start_gap = 0.02;
    double rrt_end_gap = 0.0;

    // Lets the search pass through solutions that break a hard constraint: the acceptance rule, the
    // greedy repair (wherever it is used) and the iterated local search compare candidates at a
    // price per hard point that keeps about half of them feasible (accept/hard_price.hpp). The best
    // solution is still chosen hard before soft. It begins with the first candidate that is
    // feasible and costs nothing on the medium level, so a plan that has to leave visits out is
    // searched as without it. The closing descent goes on without it. Ignored in a search in stages
    // (history_growth), whose acceptors start from the unpriced score of the start. An
    // acceptor of the caller's (Solver::set_acceptor_factory) is asked with priced scores too.
    bool adaptive_penalty = false;
};

// When the search counts as stalled, and the kick it then takes. After unimproved_step_trigger
// steps in which the run since the last kick has not beaten its own best, a ruin operator removes a
// fraction of the solution, the repair rebuilds it, polish_steps improving moves smooth it, and the
// result becomes the current solution whatever its score. The best solution is kept apart.
struct PerturbationSettings {
    bool enabled = false;
    std::int64_t unimproved_step_trigger = 5000;
    double min_ruin_fraction = 0.10;
    // A kick on a few entities can take more (StagnationKick::kFewEntities).
    double max_ruin_fraction = 0.30;
    // Cap on the entities ruined per kick: removing 10-30% of thousands is slow and cannot be
    // recovered within polish_steps.
    int max_ruin_count = 60;
    // Hill-climbing small moves after each kick. Not counted against step_limit.
    std::int64_t polish_steps = 5000;
};

// What every ruin & recreate shares (the kick, the move, the iterated local search): the ruin
// operators, the adaptive selection over them, and the repair.
struct RuinRecreateSettings {
    // RouletteWheel: w = decay*w + (1-decay)*reward, rewards indexed by MoveOutcome (NewBest /
    // Better / Accepted / Rejected). The other three schemes are in select/.
    SelectionScheme selection_type = SelectionScheme::RouletteWheel;
    double operator_decay = 0.8;
    std::vector<double> rewards{33.0, 9.0, 3.0, 0.0};
    // SegmentedRouletteWheel: iterations per weight-update segment.
    std::int64_t selection_segment_length = 100;
    // AlphaUcb: exploration weight; <= 0.1 is the usual choice.
    double selection_alpha = 0.05;

    // Ruins that join the always-on random / related / worst ones. Both are for the sequence shape
    // and act as the random ruin on assignment solutions.
    bool sisr_ruin = true;   // substring removal (Christiaens & Vanden Berghe)
    bool route_ruin = true;  // empty whole lists
    int sisr_max_string_removals = 3;
    int sisr_max_string_size = 12;

    // At 2 or more the repair is regret-k: it inserts first the element with the largest gap
    // between its best and its k-th best placement, instead of taking elements in random order.
    // Costs one more pass over the pending elements per insertion; pays on time-windowed instances.
    // 0/1 = plain greedy.
    int regret_k = 3;
    // SISR's "blinking": skip a candidate placement with this probability, so that repeated kicks
    // on the same hole rebuild it differently. 0 disables it.
    double blink_rate = 0.01;
};

// What the small moves move: the entity/value hints (assignment shape; either may return -1 for a
// uniform draw) and nearby selection.
struct SelectionSettings {
    std::function<int(std::mt19937_64&)> entity_hint;
    std::function<int(std::mt19937_64&, int entity_index)> value_hint;
    NeighborSettings nearby;
};

// The caller's MoveOperators (Solver::add_move_operator) and move libraries, as entries of the
// step's move table (move/move_table.hpp).
struct CustomMoveSettings {
    // How much of the steps the strategies leave the caller's moves compete for: it is divided
    // between the small moves together (a part of 1) and the caller's moves (each its weight). At
    // 1, one move of weight 1 gets half the steps; at 0.2, a tenth. 0 leaves the caller's moves
    // out.
    double share = 1.0;
    // Move libraries loaded into the program (move/custom/move_library.hpp), asked for their moves
    // in this order. Whoever loaded them owns them and never unloads them.
    std::vector<const MoveLibrary*> libraries;
    // Share of ALL steps the libraries' moves take together, divided by their weights: at 0.1, one
    // step in ten tries a library's move. 0 leaves them out, 1 leaves every other move out. A ruin
    // or repair a library adds to the engine's pools is not counted here.
    double library_share = 0.1;
};

// How the step's move table (move/move_table.hpp) chooses among its entries.
struct MoveSelectionSettings {
    // 1 or less: every entry keeps its configured share. Above 1 the table learns: a share is the
    // configured one times a factor in [1/adaptation, adaptation] that follows the entry's gain per
    // unit of work (Editor::work, a count, so a seed still gives the same run), rescaled to a sum
    // of 1.
    //
    // Off by default because it hurts where change and swap are the only moves: a swap seldom
    // improves the score itself, so the table starves it although it sets up the changes that do.
    // Turn it on in a use case only after measuring, as vehicle routing does.
    double adaptation = 1.0;
};

// The built-in strategies, each with its share of all steps. Keep the sum well below 1: at 1 or
// more nothing is left for the small moves and the use case's own.
struct StrategySettings {
    // Ruin & recreate as an ordinary move (move/strategies/ruin_recreate/ruin_recreate_move.hpp): a
    // small ruin is repaired, scored, and undone if the acceptor rejects it. The kick of
    // PerturbationSettings is separate: rare, and never rejected. 0 disables it.
    double ruin_recreate_weight = 0.0;
    // Its ruin size: much smaller than a kick's, so that it is cheap and stays a local change.
    int ruin_recreate_max_ruin = 12;

    // The strategies below are too expensive for every step. Their weights are fixed shares because
    // an adaptive pool with a short memory (select/) does badly here: the small moves improve so
    // rarely that any strategy outbids them, however slow it is.
    //
    // descent: repeats the best improving move over one nearby pair until there is none
    // (move/strategies/descent.hpp). Sequence: relocations between two nearby routes, both ways.
    // Assignment: every value of two nearby entities, and their swap; a sweep then costs about 2 *
    // value_count evaluations, so the more values, the smaller the weight should be.
    double descent_weight = 0.0;
    // Improving passes over a pair before descent gives up on it.
    int descent_max_sweeps = 4;

    // Sequence only: descent evaluates relocate, swap, 2-opt, 2-opt* and small CROSS-exchange moves
    // around the route pair instead of relocations alone. Much more expensive.
    bool granular_descent = false;
    int granular_descent_max_segment = 2;
    int granular_descent_candidate_routes = 4;

    // route_elimination: empties the smallest list into the others in one move, so that the
    // acceptor sees the gain of a list less and not the worse steps on the way
    // (move/strategies/route_elimination.hpp).
    double route_elimination_weight = 0.0;
    // Longer lists are not tried: emptying them is expensive and hopeless.
    int route_elimination_max_size = 12;

    // ejection_chain: breaks a hard constraint on purpose, then applies strictly hard-improving
    // relocations and swaps until the hard score is back, and lets the acceptor judge the whole
    // chain (move/strategies/ejection_chain.hpp). It reaches the shifts a tightly packed instance
    // needs, each of which is worse alone.
    double ejection_chain_weight = 0.0;
    // Give up (and undo) after this many repair operations.
    int ejection_chain_max_steps = 24;
    // Lists searched per element during the repair: those of its nearest neighbours.
    int ejection_chain_candidate_lists = 4;
    // Score evaluations one chain may spend, seed and repair together; a chain that runs out is
    // undone. This, not the step cap, bounds the cost of a chain on long lists.
    std::int64_t ejection_chain_max_evaluations = 50000;

    // iterated_local_search (sequence only): a small ruin, the greedy repair, then a granular
    // descent until the touched lists are locally optimal; the acceptor judges the result. The
    // first iteration only descends. Needs nearby selection and a calculator that serves previews,
    // and declines every draw otherwise. See move/strategies/iterated_local_search.hpp and
    // granular_local_search.hpp.
    double iterated_local_search_weight = 0.0;
    // Elements ruined per iteration, uniform in [min, max].
    int iterated_local_search_min_ruin = 5;
    int iterated_local_search_max_ruin = 15;
    // Longest Or-opt segment the descent relocates (1 disables Or-opt).
    int iterated_local_search_max_segment = 3;
    // Evaluations one descent may spend: about a quarter of a second at O(1) previews. Where a
    // preview costs O(route), the time limit ends the descent first (it is checked every thousand
    // evaluations). Much lower caps cut off useful descents on routes of 20 stops and more.
    std::int64_t iterated_local_search_max_evaluations = 5000000;
    // Which elements a descent examines. false: every element of a list changed since the last
    // iteration. true: only those that got a new predecessor, successor or list
    // (GranularLocalSearch::mark_changed; selective vertex caching, Accorsi & Vigo 2021). Much
    // faster on long lists, but the result is no longer locally optimal over the whole list.
    bool iterated_local_search_near = false;
};

// Seeds, parallel starts, callbacks and debugging aids.
struct RunSettings {
    std::uint64_t seed = 0;

    // ScoreChecks::Full compares the incremental score with a full recompute after every move (for
    // debugging; orders of magnitude slower).
    ScoreChecks score_checks = ScoreChecks::Off;

    // solve_multistart() runs this many independent searches (seeds seed, seed+1, ...) on their own
    // threads and keeps the best.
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

    // Sequence shape: the list that holds unplaced elements, or -1 for none.
    // - The repair never places into it. Otherwise a kick on a tightly loaded instance ends with
    //   elements parked there, which the small moves cannot undo; an overloaded list they can.
    // - The ejection chain takes half its elements from it while it is non-empty, and puts none in.
    // - The descents leave it alone: its order carries no score, and assigning is the repair's and
    //   the chain's job.
    int unassigned_list = -1;
};

}  // namespace optimaru

#endif  // OPTIMARU_SETTINGS_HPP
