#include "ts/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "ts/constraints.hpp"
#include "ts/score/calculation/score_calculator.hpp"
#include "ts/move/custom/team_count_targets.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ts/ext/moves.hpp")
#include "ts/ext/moves.hpp"
#endif

namespace ts {

namespace {

// The counts TeamCountMove reads, from the assembly's TeamDays. Always current, also inside a
// batch: the context hears every assignment.
class ContextCounts {
public:
    static constexpr bool kOwned = false;

    explicit ContextCounts(const TeamDays* days) : days_(days) {}

    void sync(const TournamentSchedule& /*solution*/) {}
    const std::vector<std::int64_t>& teamLoads() const { return days_->teamLoads(); }
    int loadedTeamCount() const { return days_->loadedTeamCount(); }
    int cellCount(int team, int day) const { return days_->cellCount(team, day); }
    int penaltyCount(int team, int day) const { return days_->penaltyCount(team, day); }

private:
    const TeamDays* days_;
};

// The same counts kept by the move itself, for an assembly without TeamDays (picks without the two
// hard constraints). sync() counts them from a solution, moved() follows the move's own
// assignments. Defined as in TeamDays.
class OwnedCounts {
public:
    static constexpr bool kOwned = true;

    explicit OwnedCounts(const TournamentSchedule& schedule)
        : dayCount_(schedule.dayCount()),
          teamLoad_(static_cast<std::size_t>(schedule.teamCount()), 0),
          cellCnt_(static_cast<std::size_t>(schedule.teamCount()) * dayCount_, 0),
          penaltyCnt_(cellCnt_.size(), 0) {
        for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties) {
            ++penaltyCnt_[cellOffset(penalty.team, penalty.day)];
        }
    }

    void sync(const TournamentSchedule& solution) {
        std::fill(teamLoad_.begin(), teamLoad_.end(), 0);
        std::fill(cellCnt_.begin(), cellCnt_.end(), 0);
        loaded_ = 0;
        for (const TeamAssignment& assignment : solution.teamAssignments) {
            moved(-1, assignment.team, assignment.day);
        }
    }

    // A slot on `day` went from team `from` to team `to` (either may be -1).
    void moved(int from, int to, int day) {
        if (from >= 0) {
            --cellCnt_[cellOffset(from, day)];
            if (--teamLoad_[from] == 0) --loaded_;
        }
        if (to >= 0) {
            ++cellCnt_[cellOffset(to, day)];
            if (teamLoad_[to]++ == 0) ++loaded_;
        }
    }

    const std::vector<std::int64_t>& teamLoads() const { return teamLoad_; }
    int loadedTeamCount() const { return loaded_; }
    int cellCount(int team, int day) const { return cellCnt_[cellOffset(team, day)]; }
    int penaltyCount(int team, int day) const { return penaltyCnt_[cellOffset(team, day)]; }

private:
    std::size_t cellOffset(int team, int day) const {
        return static_cast<std::size_t>(team) * dayCount_ + day;
    }

    int dayCount_;
    std::vector<std::int64_t> teamLoad_;
    std::vector<int> cellCnt_;
    std::vector<int> penaltyCnt_;
    int loaded_ = 0;
};

// Changes the number of loaded teams in one move. Teams without an assignment are left out of
// assignmentCountImbalanceCost, so its best value depends on the number n of loaded teams: with A
// assignments it is 0 when n divides A. The demo (72 assignments, 7 teams) reaches 1.19523 medium
// with 7 teams and 0 with 6. Change and swap moves cannot get there: emptying a team passes through
// loads like {12,12,12,12,12,11,1}, about ten times worse than either end, and late acceptance
// rejects every step.
//
// The move draws a target n, the counts with the lowest bound first, and reshapes the schedule: it
// drains teams into the least loaded others, or fills idle teams from the fullest ones. Both
// directions are needed: with drains alone the search stays on the first count that improved. The
// result is accepted or undone like any move. When no target is better than the current count, or
// the reshape is not possible, it makes a random change move.
//
// `Counts` supplies loads, loaded teams, assignments and facts per (team, day): ContextCounts from
// TeamDays, or OwnedCounts, counted at the start of every apply(). Both give the same answers, so
// both propose the same reshapes.
template <typename Counts>
class TeamCountMove final : public optimaru::MoveOperator<TournamentSchedule> {
public:
    TeamCountMove(Counts counts, std::vector<double> idealPenalty, std::vector<int> targetOrder,
                  std::vector<char> drainable, std::vector<int> penaltyDays,
                  std::vector<std::vector<int>> assignmentsOfDay)
        : counts_(std::move(counts)),
          idealPenalty_(std::move(idealPenalty)),
          targetOrder_(std::move(targetOrder)),
          drainable_(std::move(drainable)),
          penaltyDays_(std::move(penaltyDays)),
          assignmentsOfDay_(std::move(assignmentsOfDay)),
          inDrainSet_(drainable_.size(), 0),
          dayOrder_(assignmentsOfDay_.size()) {
        for (std::size_t d = 0; d < dayOrder_.size(); ++d) dayOrder_[d] = static_cast<int>(d);
    }

    const char* name() const override { return "teamCount"; }

    bool apply(optimaru::OperatorContext<TournamentSchedule>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        touched_.clear();
        counts_.sync(ctx.editor.solution());
        const int loaded = counts_.loadedTeamCount();

        const int target =
                drawTeamCountTarget(targetOrder_, idealPenalty_, loaded, rng, candidates_);
        if (target < 0) return applyRandomChange(ctx, rng, entities);
        if (target > loaded) {
            if (applyGrow(ctx, rng, entities, target)) return true;
            return applyRandomChange(ctx, rng, entities);
        }

        if (!selectDrainSet(loaded - target, rng)) return applyRandomChange(ctx, rng, entities);

        TournamentSchedule& schedule = ctx.editor.solution();
        const int assignmentCount = static_cast<int>(schedule.teamAssignments.size());
        ctx.editor.begin_batch();
        for (int i = 0; i < assignmentCount; ++i) {
            const TeamAssignment& assignment = schedule.teamAssignments[i];
            if (assignment.team < 0 || !inDrainSet_[assignment.team]) continue;
            const int replacement = bestReplacement(assignment.team, assignment.day, rng);
            if (replacement < 0) continue;
            touched_.emplace_back(i, assignment.team);
            entities.push_back(i);
            assign(ctx, i, replacement);
        }
        ctx.editor.end_batch();
        clearDrainSet();
        if (touched_.empty()) return applyRandomChange(ctx, rng, entities);
        return true;
    }

    void undo_last(optimaru::OperatorContext<TournamentSchedule>& ctx) override {
        ctx.editor.begin_batch();
        for (auto it = touched_.rbegin(); it != touched_.rend(); ++it)
            ctx.editor.assign(it->first, it->second);
        ctx.editor.end_batch();
        touched_.clear();
    }

private:
    // The teams to empty: `count` of the loaded ones without a pinned assignment. Half the time
    // random, half the time by the greedy choice below: a random draw rarely leaves every day
    // coverable (4 of 12 teams are 495 subsets), and a fixed choice would propose the same teams
    // forever.
    bool selectDrainSet(int count, std::mt19937_64& rng) {
        if (count <= 0) return false;
        const std::vector<std::int64_t>& loads = counts_.teamLoads();
        pool_.clear();
        for (std::size_t t = 0; t < loads.size(); ++t) {
            if (loads[t] > 0 && drainable_[t]) pool_.push_back(static_cast<int>(t));
        }
        if (static_cast<int>(pool_.size()) < count) return false;
        optimaru::random_shuffle(pool_.begin(), pool_.end(), rng);
        if ((rng() & 1U) == 0U) return markDrainSet(count);

        // A day with c assignments needs c teams that stay and are available. Remove one team at a
        // time, each time the one that costs the fewest such places (ties: the most unavailable
        // days, then the shuffled order); slack_ is what each day has to spare.
        slack_.assign(assignmentsOfDay_.size(), 0);
        for (std::size_t d = 0; d < assignmentsOfDay_.size(); ++d) {
            int available = 0;
            for (std::size_t t = 0; t < loads.size(); ++t) {
                if (loads[t] > 0 &&
                    counts_.penaltyCount(static_cast<int>(t), static_cast<int>(d)) == 0)
                    ++available;
            }
            slack_[d] = available - static_cast<int>(assignmentsOfDay_[d].size());
        }
        for (int picked = 0; picked < count; ++picked) {
            int best = -1;
            int bestCost = 0;
            for (std::size_t i = static_cast<std::size_t>(picked); i < pool_.size(); ++i) {
                const int team = pool_[i];
                int cost = 0;
                for (std::size_t d = 0; d < assignmentsOfDay_.size(); ++d) {
                    if (counts_.penaltyCount(team, static_cast<int>(d)) == 0)
                        cost += slack_[d] <= 0 ? 1000 : 1;
                }
                if (best < 0 || cost < bestCost ||
                    (cost == bestCost && penaltyDays_[team] > penaltyDays_[pool_[best]])) {
                    best = static_cast<int>(i);
                    bestCost = cost;
                }
            }
            std::swap(pool_[static_cast<std::size_t>(picked)],
                      pool_[static_cast<std::size_t>(best)]);
            const int drained = pool_[static_cast<std::size_t>(picked)];
            for (std::size_t d = 0; d < assignmentsOfDay_.size(); ++d) {
                if (counts_.penaltyCount(drained, static_cast<int>(d)) == 0) --slack_[d];
            }
        }
        return markDrainSet(count);
    }

    bool markDrainSet(int count) {
        for (int i = 0; i < count; ++i) inDrainSet_[pool_[i]] = 1;
        drainSetSize_ = count;
        return true;
    }

    void clearDrainSet() {
        for (int i = 0; i < drainSetSize_; ++i) inDrainSet_[pool_[i]] = 0;
        drainSetSize_ = 0;
    }

    // Brings (target - loaded) idle teams back in and fills each to the target's fair share, taking
    // slots from the fullest team that plays that day. No donor falls below the fair share, so the
    // move ends evenly balanced.
    bool applyGrow(optimaru::OperatorContext<TournamentSchedule>& ctx, std::mt19937_64& rng,
                   std::vector<int>& entities, int target) {
        TournamentSchedule& schedule = ctx.editor.solution();
        const std::vector<std::int64_t>& loads = counts_.teamLoads();
        pool_.clear();
        for (std::size_t t = 0; t < loads.size(); ++t) {
            if (loads[t] == 0) pool_.push_back(static_cast<int>(t));
        }
        const int need = target - counts_.loadedTeamCount();
        if (need <= 0 || static_cast<int>(pool_.size()) < need) return false;
        optimaru::random_shuffle(pool_.begin(), pool_.end(), rng);
        if ((rng() & 1U) == 0U) {
            std::stable_sort(pool_.begin(), pool_.end(),
                             [&](int a, int b) { return penaltyDays_[a] < penaltyDays_[b]; });
        }

        const std::int64_t fairShare =
                static_cast<std::int64_t>(schedule.teamAssignments.size()) / target;
        ctx.editor.begin_batch();
        for (int i = 0; i < need; ++i) {
            const int team = pool_[i];
            optimaru::random_shuffle(dayOrder_.begin(), dayOrder_.end(), rng);
            std::int64_t taken = 0;
            for (int day : dayOrder_) {
                if (taken >= fairShare) break;
                if (counts_.cellCount(team, day) != 0 || counts_.penaltyCount(team, day) != 0)
                    continue;
                int donor = -1;
                std::int64_t donorLoad = fairShare;
                for (int a : assignmentsOfDay_[day]) {
                    const TeamAssignment& assignment = schedule.teamAssignments[a];
                    if (assignment.pinned || assignment.team < 0) continue;
                    if (loads[assignment.team] > donorLoad) {
                        donor = a;
                        donorLoad = loads[assignment.team];
                    }
                }
                if (donor < 0) continue;
                touched_.emplace_back(donor, schedule.teamAssignments[donor].team);
                entities.push_back(donor);
                assign(ctx, donor, team);
                ++taken;
            }
        }
        ctx.editor.end_batch();
        return !touched_.empty();
    }

    // The least loaded remaining team that does not play that day and is available. Without one, an
    // unavailable team, so that the drain is complete and the acceptance rule judges it.
    int bestReplacement(int team, int day, std::mt19937_64& rng) const {
        const std::vector<std::int64_t>& loads = counts_.teamLoads();
        const int teamCount = static_cast<int>(loads.size());
        int best = -1;
        int relaxed = -1;
        std::int64_t bestLoad = 0;
        std::int64_t relaxedLoad = 0;
        std::uint64_t bestTies = 0;
        std::uint64_t relaxedTies = 0;
        for (int u = 0; u < teamCount; ++u) {
            if (u == team || inDrainSet_[u] || loads[u] == 0) continue;
            if (counts_.cellCount(u, day) != 0) continue;
            if (counts_.penaltyCount(u, day) == 0) {
                if (best < 0 || loads[u] < bestLoad) {
                    best = u;
                    bestLoad = loads[u];
                    bestTies = 1;
                } else if (loads[u] == bestLoad && rng() % ++bestTies == 0) {
                    best = u;
                }
            } else {
                if (relaxed < 0 || loads[u] < relaxedLoad) {
                    relaxed = u;
                    relaxedLoad = loads[u];
                    relaxedTies = 1;
                } else if (loads[u] == relaxedLoad && rng() % ++relaxedTies == 0) {
                    relaxed = u;
                }
            }
        }
        return best >= 0 ? best : relaxed;
    }

    // The engine's uniform change move.
    bool applyRandomChange(optimaru::OperatorContext<TournamentSchedule>& ctx, std::mt19937_64& rng,
                           std::vector<int>& entities) {
        TournamentSchedule& schedule = ctx.editor.solution();
        const int assignmentCount = static_cast<int>(schedule.teamAssignments.size());
        const int teamCount = schedule.teamCount();
        if (assignmentCount == 0 || teamCount < 2) return false;
        int e = -1;
        for (int attempt = 0; attempt < 8; ++attempt) {
            const int candidate =
                    static_cast<int>(rng() % static_cast<std::uint64_t>(assignmentCount));
            if (!schedule.teamAssignments[candidate].pinned) {
                e = candidate;
                break;
            }
        }
        if (e < 0) return false;
        const int oldTeam = schedule.teamAssignments[e].team;
        int v = static_cast<int>(rng() % static_cast<std::uint64_t>(teamCount - 1));
        if (oldTeam >= 0 && v >= oldTeam) ++v;
        touched_.emplace_back(e, oldTeam);
        entities.push_back(e);
        assign(ctx, e, v);
        return true;
    }

    // All assignments of the move go through here, so that OwnedCounts follows them within the
    // batch. undo_last() does not: the next apply() counts again.
    void assign(optimaru::OperatorContext<TournamentSchedule>& ctx, int assignmentIndex, int team) {
        if constexpr (Counts::kOwned) {
            const TeamAssignment& assignment =
                    ctx.editor.solution().teamAssignments[assignmentIndex];
            const int previous = assignment.team;
            const int day = assignment.day;
            ctx.editor.assign(assignmentIndex, team);
            counts_.moved(previous, team, day);
        } else {
            ctx.editor.assign(assignmentIndex, team);
        }
    }

    Counts counts_;
    std::vector<double> idealPenalty_;  // loaded-team count -> best possible
    std::vector<int> targetOrder_;      // counts, best ideal first
    std::vector<char> drainable_;       // team holds no pinned assignment
    std::vector<int> penaltyDays_;      // team -> unavailability fact count
    std::vector<std::vector<int>> assignmentsOfDay_;
    std::vector<char> inDrainSet_;
    std::vector<int> dayOrder_;
    std::vector<int> pool_;
    std::vector<int> candidates_;
    std::vector<int> slack_;                    // day -> spare available kept teams
    std::vector<std::pair<int, int>> touched_;  // (assignment, previous team)
    int drainSetSize_ = 0;
};

// TeamCountMove's weight beside 1 for change and swap together: one step in fifty (tuned on the
// benchmark at 30 s). At a higher weight it takes the steps that settle the schedule.
constexpr double kTeamCountWeight = 0.02;

// The engine configuration of every start.
void configureEngine(const Solver::Config& config, const TournamentSchedule& schedule,
                     optimaru::Settings& engineConfig) {
    engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * schedule.teamAssignments.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth). After
    // TeamCountMove a schedule starts out with uneven confrontations: a converged search rejects
    // it, the start of a stage does not. Not for a solve that starts from a given solution.
    if (optimaru::nothing_placed(schedule)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
}

// nullptr when no reshape can help: every team is needed, or every team has a pinned assignment.
template <typename Counts>
std::unique_ptr<TeamCountMove<Counts>> makeTeamCountMove(const TournamentSchedule& schedule,
                                                         Counts counts) {
    const int teamCount = schedule.teamCount();
    const int dayCount = schedule.dayCount();
    const std::int64_t assignmentCount = static_cast<std::int64_t>(schedule.teamAssignments.size());

    std::vector<std::int64_t> perDay(static_cast<std::size_t>(dayCount), 0);
    std::vector<std::vector<int>> assignmentsOfDay(static_cast<std::size_t>(dayCount));
    std::vector<char> drainable(teamCount, 1);
    for (int i = 0; i < static_cast<int>(schedule.teamAssignments.size()); ++i) {
        const TeamAssignment& assignment = schedule.teamAssignments[i];
        ++perDay[assignment.day];
        assignmentsOfDay[assignment.day].push_back(i);
        if (assignment.pinned && assignment.team >= 0) drainable[assignment.team] = 0;
    }
    std::int64_t confrontations = 0;
    std::int64_t maxPerDay = 1;
    for (std::int64_t count : perDay) {
        confrontations += ScoreCalculator::pairs(count);
        maxPerDay = std::max(maxPerDay, count);
    }
    // A day with c assignments needs c teams, and no team plays twice a day: at least
    // max(maxPerDay, ceil(assignments / days)) teams.
    const int minTeams = static_cast<int>(
            std::max(maxPerDay,
                     dayCount > 0 ? (assignmentCount + dayCount - 1) / dayCount : assignmentCount));
    if (minTeams >= teamCount) return nullptr;
    bool anyDrainable = false;
    for (char ok : drainable) anyDrainable = anyDrainable || ok != 0;
    if (!anyDrainable) return nullptr;

    TeamCountTargets targets =
            teamCountTargets(minTeams, teamCount, assignmentCount, confrontations);

    std::vector<int> penaltyDays(teamCount, 0);
    for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties) {
        ++penaltyDays[penalty.team];
    }

    return std::make_unique<TeamCountMove<Counts>>(
            std::move(counts), std::move(targets.idealPenalty), std::move(targets.order),
            std::move(drainable), std::move(penaltyDays), std::move(assignmentsOfDay));
}

// Change values for an assembly without TeamDays: the same draws as contextValueHint() below, with
// the day's teams counted from the working solution, which the engine edits in place. O(slots of
// the day + teams) per call. It has a scratch vector, so one hint serves one search thread.
std::function<int(std::mt19937_64&, int)> solutionValueHint(const TournamentSchedule& schedule) {
    struct State {
        const TournamentSchedule* solution;
        int teamCount;
        std::vector<std::vector<int>> assignmentsOfDay;
        std::vector<char> unavailable;  // (day, team) -> any UnavailabilityPenalty fact
        std::vector<char> playing;      // team -> holds a slot on the day asked about
    };
    auto state = std::make_shared<State>();
    state->solution = &schedule;
    state->teamCount = schedule.teamCount();
    state->assignmentsOfDay.resize(static_cast<std::size_t>(schedule.dayCount()));
    for (int i = 0; i < static_cast<int>(schedule.teamAssignments.size()); ++i)
        state->assignmentsOfDay[schedule.teamAssignments[i].day].push_back(i);
    state->unavailable.assign(static_cast<std::size_t>(schedule.dayCount()) * state->teamCount, 0);
    for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties)
        state->unavailable[static_cast<std::size_t>(penalty.day) * state->teamCount +
                           penalty.team] = 1;
    state->playing.assign(static_cast<std::size_t>(state->teamCount), 0);

    return [state](std::mt19937_64& rng, int entityIndex) -> int {
        State& st = *state;
        const std::vector<TeamAssignment>& slots = st.solution->teamAssignments;
        const int day = slots[entityIndex].day;
        const std::vector<int>& ofDay = st.assignmentsOfDay[day];
        for (int a : ofDay) {
            if (slots[a].team >= 0) st.playing[slots[a].team] = 1;
        }
        const char* unavailable = &st.unavailable[static_cast<std::size_t>(day) * st.teamCount];
        int picked = -1;
        std::uint32_t seen = 0;
        for (int u = 0; u < st.teamCount; ++u) {
            if (st.playing[u] != 0 || unavailable[u] != 0) continue;
            if (rng() % ++seen == 0) picked = u;
        }
        for (int a : ofDay) {
            if (slots[a].team >= 0) st.playing[slots[a].team] = 0;
        }
        return picked;
    };
}

// Registers the use case's own moves (config.custom_moves in Python). To add one: write it in
// move/custom/ and register it here, behind a switch of the Config. `counts` are what the team
// count move reads.
template <typename Counts>
void registerMoves(optimaru::Solver<TournamentSchedule>& engine, const Solver::Config& config,
                   const TournamentSchedule& schedule, Counts counts) {
    if (config.team_count_moves) {
        auto teamCount = makeTeamCountMove(schedule, std::move(counts));
        if (teamCount) engine.add_move_operator(std::move(teamCount), kTeamCountWeight);
    }
}

// Change values from TeamDays: uniform among the teams that are available on the assignment's day
// and do not play it (so never the current team). -1 leaves the draw to the engine when there is
// none. Draws exactly as solutionValueHint() above, which ts_plugin_test checks: change both.
std::function<int(std::mt19937_64&, int)> contextValueHint(const TournamentSchedule& schedule,
                                                           const TeamDays* days) {
    const TournamentSchedule* solution = &schedule;
    const int teamCount = schedule.teamCount();
    return [solution, days, teamCount](std::mt19937_64& rng, int entityIndex) -> int {
        const int day = solution->teamAssignments[entityIndex].day;
        int picked = -1;
        std::uint32_t seen = 0;
        for (int u = 0; u < teamCount; ++u) {
            if (days->cellCount(u, day) != 0 || days->penaltyCount(u, day) != 0) continue;
            if (rng() % ++seen == 0) picked = u;
        }
        return picked;
    };
}

// The search of both solve() overloads. The guided moves read the assembly's TeamDays; without it
// (picks without the two hard constraints) they keep the same counts themselves.
void search(const Solver::Config& config, TournamentSchedule& schedule,
            optimaru::DecomposedObjective<TournamentSchedule>& calculator) {
    const TeamDays* days = calculator.shared_context<TeamDays>();
    optimaru::Settings engineConfig;
    configureEngine(config, schedule, engineConfig);
    if (config.value_hint) {
        engineConfig.selection.value_hint =
                days != nullptr ? contextValueHint(schedule, days) : solutionValueHint(schedule);
    }
    optimaru::Solver<TournamentSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    if (days != nullptr) {
        registerMoves(engine, config, schedule, ContextCounts(days));
    } else {
        registerMoves(engine, config, schedule, OwnedCounts(schedule));
    }
    engine.solve(schedule, calculator);
}

}  // namespace

void Solver::solve(TournamentSchedule& schedule) {
    ScoreCalculator::validate(schedule);
    if (schedule.teamAssignments.empty() || schedule.teamCount() == 0) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Each start is a Solver of its own, with its own calculator: the move and the value hint read
    // their start's solution, so the engine's multi-start, which shares one config, does not work
    // here.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(
                config_, schedule, [](const Config& config, TournamentSchedule& candidate, int) {
                    Solver worker(config);
                    worker.solve(candidate);
                });
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    search(config_, schedule, calculator);

    // The final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(TournamentSchedule& schedule,
                   optimaru::DecomposedObjective<TournamentSchedule>& calculator) {
    ScoreCalculator::validate(schedule);
    optimaru::check_config(config_);
    if (!schedule.teamAssignments.empty() && schedule.teamCount() != 0) {
        search(config_, schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace ts
