#ifndef TS_MOVE_CUSTOM_TEAM_COUNT_MOVE_HPP
#define TS_MOVE_CUSTOM_TEAM_COUNT_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"
#include "ts/model/domain.hpp"
#include "ts/move/custom/team_count_targets.hpp"
#include "ts/score/calculation/score_calculator.hpp"
#include "ts/score/constraint/common.hpp"

namespace ts {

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
// The loads and the assignments and facts per (team, day) come from the assembly's TeamDays, which
// follows every assignment, also within a batch.
class TeamCountMove final : public optimaru::MoveOperator<TournamentSchedule> {
public:
    static constexpr const char* kSetting = "team_count";
    static constexpr bool kDefaultOn = true;
    // Beside 1 for change and swap together: one step in fifty (tuned on the benchmark at 30 s). At
    // a higher weight it takes the steps that settle the schedule.
    static constexpr double kWeight = 0.02;
    static constexpr const char* kDescription =
            "change the number of teams that play at all, in one step. Without it the search "
            "hardly "
            "ever gets from one number of teams to another.";

    // nullptr when the assembly counts no TeamDays, and when no reshape can help: every team is
    // needed, or every team has a pinned assignment.
    template <typename Context>
    static std::unique_ptr<TeamCountMove> from(const Context& context) {
        if (context.days == nullptr) return nullptr;
        const TournamentSchedule& schedule = context.schedule;
        const int teamCount = schedule.teamCount();
        const int dayCount = schedule.dayCount();
        const std::int64_t assignmentCount =
                static_cast<std::int64_t>(schedule.teamAssignments.size());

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
                std::max(maxPerDay, dayCount > 0 ? (assignmentCount + dayCount - 1) / dayCount
                                                 : assignmentCount));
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

        return std::make_unique<TeamCountMove>(context.days, std::move(targets.idealPenalty),
                                               std::move(targets.order), std::move(drainable),
                                               std::move(penaltyDays), std::move(assignmentsOfDay));
    }

    TeamCountMove(const TeamDays* days, std::vector<double> idealPenalty,
                  std::vector<int> targetOrder, std::vector<char> drainable,
                  std::vector<int> penaltyDays, std::vector<std::vector<int>> assignmentsOfDay)
        : days_(days),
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
        const int loaded = days_->loadedTeamCount();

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
            ctx.editor.assign(i, replacement);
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
        const std::vector<std::int64_t>& loads = days_->teamLoads();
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
                    days_->penaltyCount(static_cast<int>(t), static_cast<int>(d)) == 0)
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
                    if (days_->penaltyCount(team, static_cast<int>(d)) == 0)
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
                if (days_->penaltyCount(drained, static_cast<int>(d)) == 0) --slack_[d];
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
        const std::vector<std::int64_t>& loads = days_->teamLoads();
        pool_.clear();
        for (std::size_t t = 0; t < loads.size(); ++t) {
            if (loads[t] == 0) pool_.push_back(static_cast<int>(t));
        }
        const int need = target - days_->loadedTeamCount();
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
                if (days_->cellCount(team, day) != 0 || days_->penaltyCount(team, day) != 0)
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
                ctx.editor.assign(donor, team);
                ++taken;
            }
        }
        ctx.editor.end_batch();
        return !touched_.empty();
    }

    // The least loaded remaining team that does not play that day and is available. Without one, an
    // unavailable team, so that the drain is complete and the acceptance rule judges it.
    int bestReplacement(int team, int day, std::mt19937_64& rng) const {
        const std::vector<std::int64_t>& loads = days_->teamLoads();
        const int teamCount = static_cast<int>(loads.size());
        int best = -1;
        int relaxed = -1;
        std::int64_t bestLoad = 0;
        std::int64_t relaxedLoad = 0;
        std::uint64_t bestTies = 0;
        std::uint64_t relaxedTies = 0;
        for (int u = 0; u < teamCount; ++u) {
            if (u == team || inDrainSet_[u] || loads[u] == 0) continue;
            if (days_->cellCount(u, day) != 0) continue;
            if (days_->penaltyCount(u, day) == 0) {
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
        ctx.editor.assign(e, v);
        return true;
    }

    const TeamDays* days_;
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

}  // namespace ts

#endif  // TS_MOVE_CUSTOM_TEAM_COUNT_MOVE_HPP
