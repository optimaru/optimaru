// Unit tests of the maintenance scheduling solver.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "mnt/model/demo_data.hpp"
#include "mnt/constraints.hpp"
#include "mnt/model/domain.hpp"
#include "mnt/score/calculation/score_calculator.hpp"
#include "mnt/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace mnt;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

void checkScore(const std::string& label, const Score& actual, long long expectedHard,
                double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-42s got=%s expected=%lldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// 2021-02-01 (a Monday) as an epoch day.
constexpr std::int64_t DAY_1 = 18659;
constexpr std::int64_t DAY_2 = DAY_1 + 1;  // Tuesday
constexpr std::int64_t DAY_3 = DAY_1 + 2;  // Wednesday
constexpr std::int64_t FRIDAY = DAY_1 + 4;
constexpr std::int64_t NEXT_MONDAY = DAY_1 + 7;

struct JobSpec {
    int durationInDays;
    std::int64_t minStartDate;
    std::int64_t maxEndDate;
    std::int64_t idealEndDate;
    std::vector<std::string> tags;
    int crewIndex;           // -1 = unassigned
    std::int64_t startDate;  // kNoDate = unassigned
};

// The full score of `specs` on 2 crews (ALPHA = 0, BETA = 1) over 4 weeks from DAY_1.
Score scoreOf(const std::vector<JobSpec>& specs) {
    MaintenanceSchedule s;
    s.fromDate = DAY_1;
    s.toDate = DAY_1 + 28;
    s.crews.push_back({"1", "Alpha crew"});
    s.crews.push_back({"2", "Beta crew"});
    for (const JobSpec& spec : specs) {
        Job job;
        job.id = "J" + std::to_string(s.jobs.size());
        job.name = job.id;
        job.durationInDays = spec.durationInDays;
        job.minStartDate = spec.minStartDate;
        job.maxEndDate = spec.maxEndDate;
        job.idealEndDate = spec.idealEndDate;
        job.tags = spec.tags;
        s.jobs.push_back(std::move(job));
    }
    ScoreCalculator::prepare(s);
    for (std::size_t i = 0; i < specs.size(); ++i) {
        const JobSpec& spec = specs[i];
        if (spec.crewIndex < 0 || spec.startDate == kNoDate) continue;
        int dateIndex = -1;
        for (int d = 0; d < s.dateCount(); ++d) {
            if (s.startDates[d] == spec.startDate) {
                dateIndex = d;
                break;
            }
        }
        check(dateIndex >= 0, "test start date is a business day in range");
        s.jobs[i].crewDate = s.crewDateOf(dateIndex, spec.crewIndex);
    }
    return ScoreCalculator::score(s);
}

void verifyConstraints() {
    std::printf("== (a) Verifying each constraint ==\n");
    const std::vector<std::string> none;

    checkScore("crewConflictCost same day",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, none, 0, DAY_1},
                        {1, kNoDate, kNoDate, kNoDate, none, 0, DAY_1}}),
               -1, 0);
    checkScore("crewConflictCost different day",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, none, 0, DAY_1},
                        {1, kNoDate, kNoDate, kNoDate, none, 0, DAY_2}}),
               0, 0);
    // [Mon, Thu) and [Tue, Fri) share Tuesday and Wednesday.
    checkScore("crewConflictCost 3d jobs shifted by 1",
               scoreOf({{3, kNoDate, kNoDate, kNoDate, none, 0, DAY_1},
                        {3, kNoDate, kNoDate, kNoDate, none, 0, DAY_2}}),
               -2, 0);
    checkScore("crewConflictCost different crews",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, none, 0, DAY_1},
                        {1, kNoDate, kNoDate, kNoDate, none, 1, DAY_1}}),
               0, 0);
    // Weekend days inside both intervals count: 6 working days from Friday cover 8 calendar days.
    checkScore("crewConflictCost overlap counts weekend days",
               scoreOf({{6, kNoDate, kNoDate, kNoDate, none, 0, FRIDAY},
                        {6, kNoDate, kNoDate, kNoDate, none, 0, FRIDAY}}),
               -8, 0);

    checkScore("minStartDateCost on time", scoreOf({{1, DAY_2, kNoDate, kNoDate, none, 0, DAY_2}}),
               0, 0);
    checkScore("minStartDateCost later is fine",
               scoreOf({{1, DAY_1, kNoDate, kNoDate, none, 0, DAY_3}}), 0, 0);
    checkScore("minStartDateCost 2 days early",
               scoreOf({{1, DAY_3, kNoDate, kNoDate, none, 0, DAY_1}}), -2, 0);
    checkScore("minStartDateCost independent of duration",
               scoreOf({{4, DAY_3, kNoDate, kNoDate, none, 0, DAY_1}}), -2, 0);

    // Ends on Wednesday.
    checkScore("maxEndDateCost 1 day late", scoreOf({{1, kNoDate, DAY_2, kNoDate, none, 0, DAY_2}}),
               -1, 0);
    // Ends on Thursday; Thu - Mon = 3.
    checkScore("maxEndDateCost 3 days late",
               scoreOf({{1, kNoDate, DAY_1, kNoDate, none, 0, DAY_3}}), -3, 0);
    checkScore("maxEndDateCost on time", scoreOf({{1, kNoDate, DAY_3, kNoDate, none, 0, DAY_1}}), 0,
               0);
    // Ends on Friday; Fri - Wed = 2.
    checkScore("maxEndDateCost 2 days late (dur 4)",
               scoreOf({{4, kNoDate, DAY_3, kNoDate, none, 0, DAY_1}}), -2, 0);

    // Duration 0: the job ends where it starts.
    checkScore("beforeIdealEndDateCost on time",
               scoreOf({{0, kNoDate, kNoDate, DAY_2, none, 0, DAY_2}}), 0, 0);
    // Ends on DAY_3, 2 days after the ideal date, so only afterIdealEndDateCost counts.
    checkScore("beforeIdealEndDateCost later (after fires)",
               scoreOf({{0, kNoDate, kNoDate, DAY_1, none, 0, DAY_3}}), 0, -2'000'000);
    checkScore("beforeIdealEndDateCost 2 days early",
               scoreOf({{0, kNoDate, kNoDate, DAY_3, none, 0, DAY_1}}), 0, -2);

    checkScore("afterIdealEndDateCost 1 day late",
               scoreOf({{1, kNoDate, kNoDate, DAY_2, none, 0, DAY_2}}), 0, -1'000'000);
    checkScore("afterIdealEndDateCost 3 days late",
               scoreOf({{1, kNoDate, kNoDate, DAY_1, none, 0, DAY_3}}), 0, -3'000'000);
    // Ends on Tuesday, 1 day before the ideal date, so only beforeIdealEndDateCost counts.
    checkScore("afterIdealEndDateCost earlier (before fires)",
               scoreOf({{1, kNoDate, kNoDate, DAY_3, none, 0, DAY_1}}), 0, -1);
    checkScore("afterIdealEndDateCost 2 days late (dur 4)",
               scoreOf({{4, kNoDate, kNoDate, DAY_3, none, 0, DAY_1}}), 0, -2'000'000);

    // Both jobs are on one crew, so an overlap is a crew conflict as well.
    checkScore("tagConflictCost no overlap",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, {"Downtown"}, 0, DAY_1},
                        {1, kNoDate, kNoDate, kNoDate, {"Downtown", "Crane"}, 0, DAY_3}}),
               0, 0);
    checkScore("tagConflictCost 1 tag 1 day",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, {"Downtown"}, 0, DAY_1},
                        {1, kNoDate, kNoDate, kNoDate, {"Downtown", "Crane"}, 0, DAY_1}}),
               -1, -1'000);
    checkScore("tagConflictCost disjoint tags",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, {"Downtown"}, 0, DAY_1},
                        {1, kNoDate, kNoDate, kNoDate, {"Uptown", "Crane"}, 0, DAY_1}}),
               -1, 0);
    checkScore("tagConflictCost 2 tags 1 day",
               scoreOf({{1, kNoDate, kNoDate, kNoDate, {"Downtown", "Crane"}, 0, DAY_2},
                        {1, kNoDate, kNoDate, kNoDate, {"Downtown", "Crane"}, 0, DAY_2}}),
               -1, -2'000);
    // [Mon, Sat) and [Tue, Fri) share 3 days; 3 x 2 tags = 6.
    checkScore("tagConflictCost 2 tags 3 days",
               scoreOf({{5, kNoDate, kNoDate, kNoDate, {"Downtown", "Crane"}, 0, DAY_1},
                        {3, kNoDate, kNoDate, kNoDate, {"Downtown", "Crane"}, 0, DAY_2}}),
               -3, -6'000);

    checkScore("unassigned contributes nothing",
               scoreOf({{1, DAY_3, kNoDate, kNoDate, none, 0, DAY_1},
                        {9, DAY_3, DAY_1, DAY_1, {"Downtown"}, -1, kNoDate}}),
               -2, 0);

    // From Monday, 5 working days end on Saturday and 6 on the next Tuesday. The ideal end is the
    // next Monday: 2 days early and 1 day late.
    checkScore("endDate skips weekend (before)",
               scoreOf({{5, kNoDate, kNoDate, NEXT_MONDAY, none, 0, DAY_1}}), 0, -2);
    checkScore("endDate skips weekend (after)",
               scoreOf({{6, kNoDate, kNoDate, NEXT_MONDAY, none, 0, DAY_1}}), 0, -1'000'000);
    std::printf("\n");
}

// A random instance for the incremental check and the solves.
MaintenanceSchedule buildRandomInstance(int jobCount, std::uint64_t seed) {
    MaintenanceSchedule s;
    s.fromDate = DAY_1;
    s.toDate = DAY_1 + 8 * 7;  // 8 weeks
    s.crews.push_back({"1", "Alpha crew"});
    s.crews.push_back({"2", "Beta crew"});
    s.crews.push_back({"3", "Gamma crew"});
    const std::vector<std::string> tagPool = {"Downtown", "Uptown", "Park", "Airport", "Subway"};
    std::mt19937_64 rng(seed);
    for (int i = 0; i < jobCount; ++i) {
        Job job;
        job.id = std::to_string(i);
        job.name = "Job " + std::to_string(i);
        job.durationInDays = static_cast<int>(rng() % 11);  // 0..10
        const std::int64_t anchor = s.fromDate + static_cast<std::int64_t>(rng() % 40);
        if (rng() % 4 != 0) job.minStartDate = anchor;
        if (rng() % 4 != 0) job.maxEndDate = anchor + 7 + static_cast<std::int64_t>(rng() % 14);
        if (rng() % 4 != 0) job.idealEndDate = anchor + 4 + static_cast<std::int64_t>(rng() % 9);
        const int tagCount = static_cast<int>(rng() % 3);  // 0..2 tags
        for (int t = 0; t < tagCount; ++t) job.tags.push_back(tagPool[rng() % tagPool.size()]);
        s.jobs.push_back(std::move(job));
    }
    return s;
}

// Incremental == full recompute over a random walk of changes (to unassigned too) and swaps, made
// through the Editor as the engine does.
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 24, /*seed*/ 7);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<MaintenanceSchedule> editor(s, calc);
    MaintenanceSchedule shadow = s;

    std::mt19937_64 rng(123);
    const int jobCount = static_cast<int>(s.jobs.size());
    const int value_count = s.crewDateCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A change; 10% of them to unassigned.
            const int job = static_cast<int>(rng() % jobCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(job, value);
        } else {
            // A swap.
            const int a = static_cast<int>(rng() % jobCount);
            const int b = static_cast<int>(rng() % jobCount);
            const int va = s.jobs[a].crewDate;
            const int vb = s.jobs[b].crewDate;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        for (int i = 0; i < jobCount; ++i) shadow.jobs[i].crewDate = s.jobs[i].crewDate;
        const Score full = ScoreCalculator::score(shadow);
        const Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    std::printf("\n");
}

// The hot cells of TagDays (which the solver's entity_hint draws from) == the (tag, day) cells with
// two jobs or more, over a random walk.
void verifyHotTagCells() {
    std::printf("== (b2) Verifying the incremental hot (tag, day) set ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 24, /*seed*/ 11);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<MaintenanceSchedule> editor(s, calc);

    std::mt19937_64 rng(4242);
    const int jobCount = static_cast<int>(s.jobs.size());
    const int value_count = s.crewDateCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    int sawHot = 0;
    const int steps = 2000;
    for (int step = 0; step < steps; ++step) {
        const int job = static_cast<int>(rng() % jobCount);
        editor.assign(job, unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % value_count));
        editor.score();

        // The reference: count the jobs of every cell.
        std::vector<int> counts(static_cast<std::size_t>(s.tagCount) * s.dayCount, 0);
        for (const Job& j : s.jobs) {
            if (j.crewDate < 0) continue;
            const int dateIndex = s.dateIndexOf(j.crewDate);
            const std::int64_t end = s.endDateFor(j.durationInDays, dateIndex);
            for (std::int64_t day = s.startDates[dateIndex]; day < end; ++day) {
                const int offset = static_cast<int>(day - s.dayBase);
                for (int tag : j.tagIds)
                    ++counts[static_cast<std::size_t>(tag) * s.dayCount + offset];
            }
        }
        std::vector<int> expected;
        for (std::size_t cell = 0; cell < counts.size(); ++cell) {
            if (counts[cell] >= 2) expected.push_back(static_cast<int>(cell));
        }
        std::vector<int> actual = calc.shared_context<TagDays>()->hotCells();
        std::sort(actual.begin(), actual.end());
        if (actual != expected) {
            if (++mismatches <= 3) {
                std::printf(
                        "  MISMATCH @step %d: %zu hot cells, expected "
                        "%zu\n",
                        step, actual.size(), expected.size());
            }
        }
        if (!expected.empty()) ++sawHot;
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, hot set == brute force");
    check(sawHot > steps / 10,
          "the walk actually produced tag conflicts (" + std::to_string(sawHot) + " steps)");
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 16, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early, so that ScoreChecks::Full covers ruin and recreate too.
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    bool corrupted = false;
    Score final{};
    try {
        Solver solver(config);
        solver.solve(s);
        final = s.score;
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(s);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

void verifyDemoAndPinnedSolve() {
    std::printf("== (d) SMALL demo reaches 0hard; pinning holds ==\n");
    MaintenanceSchedule s = generateDemoData(DemoData::SMALL, DAY_1);
    check(static_cast<int>(s.jobs.size()) == 14 && s.crewCount() == 3,
          "SMALL demo: 3 crews, 14 jobs");
    ScoreCalculator::prepare(s);

    // Job 0 is pinned to the first start of its window, on the Gamma crew.
    int pinnedValue = -1;
    for (int d = 0; d < s.dateCount(); ++d) {
        const Job& job = s.jobs[0];
        if (s.startDates[d] >= job.minStartDate &&
            s.endDateFor(job.durationInDays, d) <= job.maxEndDate) {
            pinnedValue = s.crewDateOf(d, 2);
            break;
        }
    }
    check(pinnedValue >= 0, "found a feasible pin for job 0");
    s.jobs[0].crewDate = pinnedValue;
    s.jobs[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(8);
    config.target_score =
            Score{0, -std::numeric_limits<double>::infinity()};  // stop at first feasible
    config.seed = 5;
    Solver solver(config);
    solver.solve(s);

    check(s.jobs[0].crewDate == pinnedValue, "pinned job kept its crewDate");
    bool allAssigned = true;
    for (const Job& job : s.jobs) {
        if (job.crewDate < 0) allAssigned = false;
    }
    check(allAssigned, "every job assigned after the solve");
    check(s.score.hard == 0, "SMALL demo reaches 0hard");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyConstraints();
    verifyIncremental();
    verifyHotTagCells();
    verifyFullAssertSolve();
    verifyDemoAndPinnedSolve();

    if (failures == 0) {
        std::printf("All maintenance-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d maintenance-scheduling check(s) FAILED.\n", failures);
    return 1;
}
