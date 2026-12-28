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

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("mnt/ext/moves.hpp")
#include "mnt/ext/moves.hpp"
#endif

namespace mnt {

namespace {

// The start dates worth proposing per job, from the first that respects minStartDate (lo) to the
// last that ends by idealEndDate (top), within maxEndDate. End dates grow with the start, so each
// bound is a binary search.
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
        const std::int64_t* ends = schedule.endDateByDur.data() +
                                   static_cast<std::size_t>(job.durationInDays) * dateCount;
        auto lastEndingBy = [&](std::int64_t limit) {
            return static_cast<int>(std::upper_bound(ends, ends + dateCount, limit) - ends) - 1;
        };
        int hi = job.maxEndDate != kNoDate ? lastEndingBy(job.maxEndDate) : dateCount - 1;
        int top = job.idealEndDate != kNoDate ? lastEndingBy(job.idealEndDate) : hi;
        // No start satisfies both bounds: search the whole calendar for the least bad one.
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

// The engine settings both solve() overloads share.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const MaintenanceSchedule& schedule) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * schedule.jobs.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth). Not
    // for a solve that starts from a given solution: a stage would take the place of the kicks.
    if (optimaru::nothing_placed(schedule)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.strategies.descent_max_sweeps = config.descent_max_sweeps;
    return engineConfig;
}

// Against 1 for change and swap together.
constexpr double kInsertJobWeight = 0.3;

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<MaintenanceSchedule>& engine, const Solver::Config& config,
                   const MaintenanceSchedule& schedule,
                   const optimaru::DecomposedObjective<MaintenanceSchedule>& calculator) {
    // Without crewConflictCost there is no room to make.
    if (config.insert_job_moves && calculator.shared_context<CrewDays>() != nullptr) {
        engine.add_move_operator(
                std::make_unique<InsertJobMove>(calculator, buildDateWindows(schedule)),
                kInsertJobWeight);
    }
}

// Unassigned jobs cost nothing, so without a place to go they would all come back unassigned with a
// perfect score.
void requirePlaceable(const MaintenanceSchedule& schedule) {
    if (!schedule.jobs.empty() && schedule.crewDateCount() == 0) {
        throw std::invalid_argument(
                "the schedule has jobs but no crew or no working day between from_date and "
                "to_date: nothing can be scheduled");
    }
}

}  // namespace

void Solver::solve(MaintenanceSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    requirePlaceable(schedule);
    if (schedule.jobs.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Each start is a Solver of its own with its own calculator: the hooks below read the live
    // calculator, which the engine's own multi-start would share between threads.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(
                config_, schedule, [](const Config& config, MaintenanceSchedule& candidate, int) {
                    Solver worker(config);
                    worker.solve(candidate);
                });
        return;
    }

    optimaru::Settings engineConfig = buildEngineConfig(config_, schedule);

    // Created before the engine, because the hooks below read it.
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    const CrewDays* crewDays = calculator.shared_context<CrewDays>();
    const TagDays* tagDays = calculator.shared_context<TagDays>();

    // A change move draws its date uniformly from the job's window, which rules out the date
    // violations and late ends. Drawing closer to `top` is worse: jobs pile up on the same dates
    // and the tag conflicts grow.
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
                if (optimaru::random_unit(rng) >= probability) return -1;  // any value
            }
            const int lo = windows->lo[jobIndex];
            const int top = windows->top[jobIndex];
            const unsigned span = static_cast<unsigned>(top - lo) + 1u;
            const int dateIndex = lo + static_cast<int>(rng() % span);
            int crewIndex = static_cast<int>(rng() % crewCount);
            if (free_crew_candidates > 0) {
                // Prefer a crew that is free for the whole job: crewConflictCost is hard.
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

    // With probability hot_job_probability a move starts from a job in a tag conflict: a random hot
    // (tag, day) cell, then a job with that tag on that day.
    std::shared_ptr<const std::vector<std::vector<int>>> tagJobs;
    if (config_.hot_job_probability > 0.0 && schedule.tagCount > 0) {
        auto lists = std::make_shared<std::vector<std::vector<int>>>(schedule.tagCount);
        for (int j = 0; j < static_cast<int>(schedule.jobs.size()); ++j) {
            for (int tag : schedule.jobs[j].tagIds) (*lists)[tag].push_back(j);
        }
        tagJobs = lists;
        // The hook runs on every move, so the coin flip is one integer compare.
        const std::uint64_t hotThreshold = static_cast<std::uint64_t>(
                config_.hot_job_probability *
                static_cast<double>(std::numeric_limits<std::uint64_t>::max()));
        const MaintenanceSchedule* s = &schedule;
        engineConfig.selection.entity_hint = [tagDays, tagJobs, hotThreshold,
                                              s](std::mt19937_64& rng) -> int {
            const std::vector<int>& hot = tagDays->hotCells();
            if (hot.empty() || rng() >= hotThreshold) return -1;
            const int cell = hot[rng() % hot.size()];
            const int tag = cell / s->dayCount;  // one division, not two
            const std::int64_t day = s->dayBase + (cell - tag * s->dayCount);
            const std::vector<int>& members = (*tagJobs)[tag];
            // At least two jobs cover this day, so a few draws usually find one. -1 = any job.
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

    optimaru::Solver<MaintenanceSchedule> engine(std::move(engineConfig));
    if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
    registerMoves(engine, config_, schedule, calculator);
    engine.solve(schedule, calculator);

    // The final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(MaintenanceSchedule& schedule,
                   optimaru::DecomposedObjective<MaintenanceSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    requirePlaceable(schedule);
    optimaru::check_config(config_);
    if (!schedule.jobs.empty()) {
        // Without the two hooks: they aim at the default constraints, which the caller may leave
        // out or price differently.
        optimaru::Settings engineConfig = buildEngineConfig(config_, schedule);

        optimaru::Solver<MaintenanceSchedule> engine(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, schedule, calculator);
        engine.solve(schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace mnt
