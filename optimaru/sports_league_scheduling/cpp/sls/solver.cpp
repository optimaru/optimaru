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

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("sls/ext/moves.hpp")
#include "sls/ext/moves.hpp"
#endif

namespace sls {

namespace {

// Beside the small moves, whose part is 1. More of it slows a league of 18 teams down for the
// first seconds, and one of 6 teams gains nothing by it.
constexpr double kKempeChainWeight = 0.1;

// Fills the engine config from the domain config. The nearby distance meter
// captures `schedule` by pointer, so this must only ever be used on a
// single-start solve of exactly that schedule.
void configureEngine(const Solver::Config& config, LeagueSchedule& schedule,
                     optimaru::Settings& engineConfig) {
    engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;
    // history_length 0 = auto-scale with the instance (see Config).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(32 * schedule.matches.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // Restart late acceptance with a doubled history when the search stalls
    // (see AcceptanceSettings::history_growth): measured on every instance of
    // benchmarks/sports-league-scheduling, none worse at 30 s on three seeds.
    // A solve that starts from a solution the caller gave has no stages: the
    // start's score is then no lower than where the search stands, and a stage
    // would take the place of the kicks that find something there.
    if (optimaru::nothing_placed(schedule)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    // Nearby selection (see Config::nearby_size): two matches are "near" when
    // they share a team — the only way two matches can directly trade travel
    // — and among those the closest are the ones whose venues are closest.
    // Biases the swap partner and drives the LNS related ruin toward one
    // team's cluster of fixtures.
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
        // nearby_size 0 = auto (see Config): a match's whole shared-team set.
        engineConfig.selection.nearby.size =
                config.nearby_size > 0 ? config.nearby_size : 4 * schedule.teamCount();
        engineConfig.selection.nearby.probability = config.nearby_probability;
    }
}

// Travel-guided entity selection (the "worst" removal of ALNS, applied to move
// selection): the moved match is the costliest of `sample` randomly drawn
// matches, a match's cost being what it carries of the assembly's soft
// constraints at their weights, kept up by the RoundBuckets context. Hard
// violations are gone within milliseconds here, so the guidance that pays off
// is toward the matches carrying the travel; while a hard constraint of the
// assembly is violated it stands down (-1, a uniform pick).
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
    // The hard constraints of the default assembly are globals, which know
    // their totals. A hard unit constraint (a pick) keeps none, so the score
    // is asked then.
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

// One single-start search on `calculator`; the caller scores the result.
void search(const Solver::Config& config, LeagueSchedule& schedule,
            DecomposedCalculator& calculator) {
    optimaru::Settings engineConfig;
    configureEngine(config, schedule, engineConfig);

    // The guidance reads the per-match costs of the calculator's RoundBuckets
    // context (an assembly with no per-match or round-index pair constraint has
    // none, and no guidance), kept from the reset at solve start on.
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

    // Construction heuristic + late-acceptance local search (+ ALNS kicks).
    optimaru::Solver<LeagueSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    if (config.kempe_chain_moves) {
        engine.add_move_operator(std::make_unique<KempeChainMove>(SharedTeam(calculator)),
                                 kKempeChainWeight);
    }
    engine.solve(schedule, calculator);
    // The caller keeps the calculator, and only the guidance reads the costs.
    if (guided) buckets->trackMatchCosts(false);
}

}  // namespace

void Solver::solve(LeagueSchedule& schedule) {
    ScoreCalculator::refresh(schedule);  // intern pair ids / index tables, check the rounds
    if (schedule.matches.empty() || schedule.rounds.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Independent parallel starts (the school-timetabling pattern): each start
    // is a single-start Solver of its own. The guidance hooks below capture the
    // working solution and the live calculator, so the engine's built-in
    // multi-start — which shares one config across threads — cannot be used.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(config_, schedule,
                                        [](const Config& config, LeagueSchedule& candidate, int) {
                                            Solver worker(config);
                                            worker.solve(candidate);
                                        });
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    search(config_, schedule, calculator);

    // The authoritative final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(LeagueSchedule& schedule,
                   optimaru::DecomposedObjective<LeagueSchedule>& calculator) {
    ScoreCalculator::refresh(schedule);  // intern pair ids / index tables, check the rounds
    optimaru::check_config(config_);
    if (!schedule.matches.empty() && schedule.roundCount() != 0) {
        search(config_, schedule, calculator);
    }

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace sls
