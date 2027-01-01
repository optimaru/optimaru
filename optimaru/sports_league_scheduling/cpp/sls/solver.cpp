#include "sls/solver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "sls/constraints.hpp"
#include "sls/move/custom/kempe_chain.hpp"
#include "sls/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("sls/ext/moves.hpp")
#include "sls/ext/moves.hpp"
#endif

namespace sls {

namespace {

// Against 1 for the small moves together. Tuned on the benchmark.
constexpr double kKempeChainWeight = 0.1;

// The engine settings. The nearby distance keeps a pointer to `schedule`, so they are good for one
// single-start solve of that schedule only.
optimaru::Settings buildEngineConfig(const Solver::Config& config, LeagueSchedule& schedule) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;
    optimaru::set_late_acceptance(engineConfig.acceptance, config.history_length,
                                  std::clamp<std::size_t>(32 * schedule.matches.size(), 400, 3200));
    // A stalled search starts over with twice the history (AcceptanceSettings::history_growth), but
    // not from a given solution: that would take the place of a kick.
    if (optimaru::nothing_placed(schedule)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    // Matches that share a team are near, those with the closest grounds first: only they can trade
    // travel. Swaps draw their partner from them, and the related ruin removes one team's matches
    // together.
    if (config.nearby_size >= 0) {
        const LeagueSchedule* s = &schedule;
        engineConfig.selection.nearby.distance = [s](int a, int b) {
            const Match& x = s->matches[a];
            const Match& y = s->matches[b];
            const bool shared = x.homeTeam == y.homeTeam || x.homeTeam == y.awayTeam ||
                                x.awayTeam == y.homeTeam || x.awayTeam == y.awayTeam;
            const double venueGap = static_cast<double>(s->distance(x.homeTeam, y.homeTeam) +
                                                        s->distance(x.awayTeam, y.awayTeam));
            return (shared ? 0.0 : 1.0e9) + venueGap;
        };
        // 4 * teams covers every match that shares a team.
        engineConfig.selection.nearby.size =
                config.nearby_size > 0 ? config.nearby_size : 4 * schedule.teamCount();
        engineConfig.selection.nearby.probability = config.nearby_probability;
    }
    return engineConfig;
}

// Moves the costliest of `sample` random matches, by the guidance cost of RoundBuckets. While a
// hard constraint is violated it returns -1 (any match).
class CostliestMatch {
public:
    CostliestMatch(DecomposedCalculator& calculator, const RoundBuckets& buckets,
                   std::size_t matchCount)
        : calculator_(&calculator), buckets_(&buckets), matchCount_(matchCount) {
        for (const auto& constraint : calculator.unit_constraint_list()) {
            hardUnits_ |= constraint->is_hard() && constraint->weight != 0.0;
        }
        for (const auto& constraint : calculator.global_constraint_list()) {
            if (constraint->is_hard() && constraint->weight != 0.0)
                hard_.push_back(constraint.get());
        }
    }

    int operator()(std::mt19937_64& rng, int sample) const {
        const auto matchCount = static_cast<std::uint64_t>(matchCount_);
        if (matchCount == 0) return -1;
        if (infeasible()) return -1;
        int best = static_cast<int>(rng() % matchCount);
        for (int i = 1; i < sample; ++i) {
            const int candidate = static_cast<int>(rng() % matchCount);
            if (buckets_->matchCost(candidate) > buckets_->matchCost(best)) best = candidate;
        }
        return best;
    }

private:
    // The default hard constraints are globals, which know their totals. A hard unit constraint (a
    // pick) keeps none, so the score is asked.
    bool infeasible() const {
        if (hardUnits_) return calculator_->score().hard < 0;
        for (const auto* constraint : hard_) {
            if (constraint->cost() > 0.0) return true;
        }
        return false;
    }

    DecomposedCalculator* calculator_;
    const RoundBuckets* buckets_;
    std::size_t matchCount_;
    bool hardUnits_ = false;
    std::vector<const optimaru::GlobalConstraint<LeagueSchedule>*> hard_;
};

// One start on `calculator`; the caller scores the result.
void search(const Solver::Config& config, LeagueSchedule& schedule,
            DecomposedCalculator& calculator) {
    optimaru::Settings engineConfig = buildEngineConfig(config, schedule);

    // The guidance reads the match costs of RoundBuckets. An assembly without a per-match or pair
    // constraint has no such context, and no guidance.
    RoundBuckets* buckets = calculator.shared_context<RoundBuckets>();
    const bool guided = config.costliest_match_sample > 1 && buckets != nullptr;
    if (guided) {
        buckets->trackMatchCosts(true);
        const auto costliest = std::make_shared<const CostliestMatch>(calculator, *buckets,
                                                                      schedule.matches.size());
        const int sample = config.costliest_match_sample;
        engineConfig.selection.entity_hint = [costliest, sample](std::mt19937_64& rng) {
            return (*costliest)(rng, sample);
        };
    }

    optimaru::Solver<LeagueSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    if (config.kempe_chain_moves) {
        engine.add_move_operator(std::make_unique<KempeChainMove>(SharedTeam(calculator)),
                                 kKempeChainWeight);
    }
    engine.solve(schedule, calculator);
    // The caller keeps the calculator, and nothing else reads the costs.
    if (guided) buckets->trackMatchCosts(false);
}

}  // namespace

void Solver::solve(LeagueSchedule& schedule) {
    ScoreCalculator::refresh(schedule);
    if (schedule.matches.empty() || schedule.rounds.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: the hooks of search() read the live
    // calculator, and the engine's starts would share them between threads.
    optimaru::solve_parallel_starts(config_, schedule,
                                    [](const Config& config, LeagueSchedule& candidate, int) {
                                        DecomposedCalculator calculator;
                                        addDefaultConstraints(calculator);
                                        search(config, candidate, calculator);
                                        // The final score: a full recompute on the best solution.
                                        candidate.score = ScoreCalculator::score(candidate);
                                    });
}

void Solver::solve(LeagueSchedule& schedule,
                   optimaru::DecomposedObjective<LeagueSchedule>& calculator) {
    ScoreCalculator::refresh(schedule);
    optimaru::check_config(config_);
    if (!schedule.matches.empty() && schedule.roundCount() != 0) {
        search(config_, schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace sls
