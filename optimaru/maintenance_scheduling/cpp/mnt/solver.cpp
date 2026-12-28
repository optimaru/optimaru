#include "mnt/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "mnt/constraints.hpp"
#include "mnt/move/custom/insert_job_move.hpp"
#include "mnt/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("mnt/ext/moves.hpp")
#include "mnt/ext/moves.hpp"
#endif

namespace mnt {

namespace {

// Per-job start-date window, in startDates indices (DateWindows, insert_job_move.hpp).
//
// The (crew, date) composite value range is dateCount x crewCount wide, but
// only a narrow slice of the date axis is worth proposing for a given job:
//   lo  = first start that respects minStartDate      (below it: hard 2,
//         minStartDateCost)
//   hi  = last start that still ends by maxEndDate    (above it: hard 3,
//         maxEndDateCost)
//   top = last start that still ends by idealEndDate  (above it: soft 5,
//         afterIdealEndDateCost, at 1'000'000 per day the single most
//         expensive term in the model)
// Since endDateFor(dur, i) is nondecreasing in i, each bound is a binary
// search. `hi` only enters through the clamping of `top`, so the search
// itself proposes dates from [lo, top].
DateWindows buildDateWindows(const MaintenanceSchedule& schedule) {
    const int dateCount = schedule.dateCount();
    DateWindows w;
    w.lo.reserve(schedule.jobs.size());
    w.top.reserve(schedule.jobs.size());
    for (const Job& job : schedule.jobs) {
        int lo = 0;
        if (job.minStartDate != kNoDate) {
            lo = static_cast<int>(std::lower_bound(schedule.startDates.begin(),
                                                   schedule.startDates.end(), job.minStartDate) -
                                  schedule.startDates.begin());
        }
        // endDateByDur row of this duration: nondecreasing over the date axis.
        const std::int64_t* ends = schedule.endDateByDur.data() +
                                   static_cast<std::size_t>(job.durationInDays) * dateCount;
        auto lastEndingBy = [&](std::int64_t limit) {
            return static_cast<int>(std::upper_bound(ends, ends + dateCount, limit) - ends) - 1;
        };
        int hi = job.maxEndDate != kNoDate ? lastEndingBy(job.maxEndDate) : dateCount - 1;
        int top = job.idealEndDate != kNoDate ? lastEndingBy(job.idealEndDate) : hi;
        // Degenerate windows (no placement satisfies the bounds) fall back to
        // the full date axis so the search can still find the least-bad spot.
        if (lo > hi || hi < 0) {
            lo = 0;
            hi = dateCount - 1;
        }
        top = std::clamp(top, lo, hi);
        w.lo.push_back(lo);
        w.top.push_back(top);
    }
    return w;
}

// Shared engine wiring for both solve() overloads: termination, late
// acceptance, the assignment move mix and the ALNS knobs.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const MaintenanceSchedule& schedule) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // history_length 0 = auto-scale with the instance (see Config).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * schedule.jobs.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // Restart late acceptance with a doubled history when the search stalls
    // (see AcceptanceSettings::history_growth). Measured on the five instances
    // benchmarks/maintenance-scheduling had before its ladder grew to 20 (small,
    // medium, medium-2, large, xlarge), at 30 s on three seeds: 13 of 15
    // runs better, the mean soft score 24%, 27%, 3.4%, 3.8% and 0.1% better
    // from the smallest up.
    // A solve that starts from a solution the caller gave has no stages: the
    // start's score is then no lower than where the search stands, and a stage
    // would take the place of the kicks that find something there.
    if (optimaru::nothing_placed(schedule)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.strategies.descent_max_sweeps = config.descent_max_sweeps;
    return engineConfig;
}

// InsertJobMove's part of the use-case share, against 1 for change and swap together.
constexpr double kInsertJobWeight = 0.3;

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<MaintenanceSchedule>& engine, const Solver::Config& config,
                   const MaintenanceSchedule& schedule,
                   const optimaru::DecomposedObjective<MaintenanceSchedule>& calculator) {
    // Making room pays where two jobs of a crew may not share a day.
    if (config.insert_job_moves && calculator.shared_context<CrewDays>() != nullptr) {
        engine.add_move_operator(
                std::make_unique<InsertJobMove>(calculator, buildDateWindows(schedule)),
                kInsertJobWeight);
    }
}

// Jobs with nowhere to go: no crew, or no working day in [fromDate, toDate).
// Unassigned jobs cost nothing, so solving would return them all unassigned
// under a perfect score.
void requirePlaceable(const MaintenanceSchedule& schedule) {
    if (!schedule.jobs.empty() && schedule.crewDateCount() == 0) {
        throw std::invalid_argument(
                "the schedule has jobs but no crew or no working day between from_date and "
                "to_date: nothing can be scheduled");
    }
}

}  // namespace

void Solver::solve(MaintenanceSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // intern tags / build date tables
    requirePlaceable(schedule);
    if (schedule.jobs.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Independent parallel starts (the school-timetabling pattern): each start
    // is a single-start Solver of its own, with its own calculator. The guided
    // selection hooks below read live calculator state, so the engine's
    // built-in multi-start (which shares one config across threads) cannot be
    // used.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(
                config_, schedule, [](const Config& config, MaintenanceSchedule& candidate, int) {
                    Solver worker(config);
                    worker.solve(candidate);
                });
        return;
    }

    optimaru::Settings engineConfig = buildEngineConfig(config_, schedule);

    // The single calculator instance of this solve. Created before the engine
    // so the guided-selection hooks can bind to it; the engine resets it on
    // the working solution at solve start.
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    // The two contexts the hooks read; the default assembly binds both.
    const CrewDays* crewDays = calculator.shared_context<CrewDays>();
    const TagDays* tagDays = calculator.shared_context<TagDays>();

    // Guided value selection: a change move draws the date half of the
    // composite value uniformly from [lo, top] — the job's own start window,
    // truncated at the latest start that still ends by idealEndDate — instead
    // of from the whole (date x crew) grid. That removes the two hard
    // violations and the 1'000'000-per-day afterIdealEndDateCost term from
    // the proposal distribution entirely. Concentrating the draw harder on
    // `top` (a min-of-k bias) was measured clearly worse: the same start
    // dates then pile up and the tagConflictCost term degrades.
    std::shared_ptr<const DateWindows> windows;
    if (config_.window_value_probability > 0.0) {
        windows = std::make_shared<const DateWindows>(buildDateWindows(schedule));
        const double probability = config_.window_value_probability;
        const int crewCount = schedule.crewCount();
        const int free_crew_candidates = config_.free_crew_candidates;
        const MaintenanceSchedule* s = &schedule;
        engineConfig.selection.value_hint = [windows, probability, crewCount, free_crew_candidates,
                                             s,
                                             crewDays](std::mt19937_64& rng, int jobIndex) -> int {
            if (probability < 1.0) {
                if (optimaru::random_unit(rng) >= probability)
                    return -1;  // fall back to the engine's uniform draw
            }
            const int lo = windows->lo[jobIndex];
            const int top = windows->top[jobIndex];
            const unsigned span = static_cast<unsigned>(top - lo) + 1u;
            const int dateIndex = lo + static_cast<int>(rng() % span);
            int crewIndex = static_cast<int>(rng() % crewCount);
            if (free_crew_candidates > 0) {
                // Prefer a crew with no job on any day of this placement:
                // crewConflictCost is hard, so a colliding crew makes the whole
                // proposal dead on arrival.
                const int begin = static_cast<int>(s->startDates[dateIndex] - s->dayBase);
                const int end = static_cast<int>(
                        s->endDateFor(s->jobs[jobIndex].durationInDays, dateIndex) - s->dayBase);
                for (int attempt = 0; attempt < free_crew_candidates; ++attempt) {
                    if (crewDays->isFree(crewIndex, begin, end)) break;
                    crewIndex = static_cast<int>(rng() % crewCount);
                }
            }
            return dateIndex * crewCount + crewIndex;
        };
    }

    // Violation-guided entity selection: with probability hot_job_probability
    // the moved job is drawn from the jobs currently sitting in a
    // tagConflictCost — the dominant soft term. A hot (tag, day) cell is
    // picked from the live set TagDays keeps, then a job carrying that tag
    // and covering that day. Once tagConflictCost is 0 the hot set is empty
    // and this falls back to uniform exploration by itself.
    std::shared_ptr<const std::vector<std::vector<int>>> tagJobs;
    if (config_.hot_job_probability > 0.0 && schedule.tagCount > 0) {
        auto lists = std::make_shared<std::vector<std::vector<int>>>(schedule.tagCount);
        for (int j = 0; j < static_cast<int>(schedule.jobs.size()); ++j) {
            for (int tag : schedule.jobs[j].tagIds) (*lists)[tag].push_back(j);
        }
        tagJobs = lists;
        // Integer coin flip: this hook runs on every move, so the probability
        // test is a single 64-bit compare instead of a double distribution.
        const std::uint64_t hotThreshold = static_cast<std::uint64_t>(
                config_.hot_job_probability *
                static_cast<double>(std::numeric_limits<std::uint64_t>::max()));
        const MaintenanceSchedule* s = &schedule;
        engineConfig.selection.entity_hint = [tagDays, tagJobs, hotThreshold,
                                              s](std::mt19937_64& rng) -> int {
            // Cheap first: with no tagConflictCost there is nothing to guide
            // toward.
            const std::vector<int>& hot = tagDays->hotCells();
            if (hot.empty() || rng() >= hotThreshold) return -1;
            const int cell = hot[rng() % hot.size()];
            const int tag = cell / s->dayCount;  // one division, not two
            const std::int64_t day = s->dayBase + (cell - tag * s->dayCount);
            const std::vector<int>& members = (*tagJobs)[tag];
            // At least two members cover this day (that is what made the cell
            // hot), so a few draws find one; giving up returns -1 and the
            // engine falls back to a uniform entity.
            for (int attempt = 0; attempt < 4; ++attempt) {
                const int j = members[rng() % members.size()];
                const int crewDate = s->jobs[j].crewDate;
                if (crewDate < 0) continue;
                const int dateIndex = s->dateIndexOf(crewDate);
                if (s->startDates[dateIndex] <= day &&
                    day < s->endDateFor(s->jobs[j].durationInDays, dateIndex))
                    return j;
            }
            return -1;
        };
    }

    // Construction heuristic + late-acceptance local search (+ ALNS kicks).
    optimaru::Solver<MaintenanceSchedule> engine(std::move(engineConfig));
    if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
    registerMoves(engine, config_, schedule, calculator);
    engine.solve(schedule, calculator);

    // The authoritative final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(MaintenanceSchedule& schedule,
                   optimaru::DecomposedObjective<MaintenanceSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);  // intern tags / build date tables
    requirePlaceable(schedule);
    optimaru::check_config(config_);
    if (!schedule.jobs.empty()) {
        // No guided value/entity hooks here: they aim at the default
        // constraints (a start inside the job's date window, a crew that is
        // free, a job in a tag conflict), which the caller's picks may leave
        // out or price differently. The built-in move mix, the insert move and
        // the ALNS kicks remain.
        optimaru::Settings engineConfig = buildEngineConfig(config_, schedule);

        optimaru::Solver<MaintenanceSchedule> engine(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, schedule, calculator);
        engine.solve(schedule, calculator);
    }

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace mnt
