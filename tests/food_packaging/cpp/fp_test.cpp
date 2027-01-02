// Tests of the solve, its input checks and the deltas; single constraints are in
// fp_plugin_test.cpp.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "fp/constraints.hpp"
#include "fp/model/demo_data.hpp"
#include "fp/model/domain.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "fp/solver.hpp"
#include "fp_fixtures.hpp"
#include "optimaru/construct/construction.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace fp;
using namespace fp_test;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

// A random instance: 4 lines, 2 operators, a random cleanup matrix, one pinned prefix and one
// pinned unassigned job.
PackagingSchedule buildRandomInstance(int jobCount, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    PackagingSchedule s;
    s.fromMinute = 0;
    s.toMinute = 14 * 24 * 60;

    const int productCount = 4;
    for (int p = 0; p < productCount; ++p)
        s.products.push_back({std::to_string(p), "Product " + std::to_string(p)});
    s.cleanupMinutes.assign(productCount * productCount, 0);
    for (int prev = 0; prev < productCount; ++prev) {
        for (int cur = 0; cur < productCount; ++cur) {
            s.cleanupMinutes[prev * productCount + cur] =
                    prev == cur ? 0 : static_cast<Minutes>(rng() % 80);
        }
    }

    s.operators.push_back({"Operator 1"});
    s.operators.push_back({"Operator 2"});
    for (int l = 0; l < 4; ++l) {
        Line line;
        line.id = std::to_string(l);
        line.name = "Line " + line.id;
        line.startDateTime = 0;
        line.operator_index = l % 2;  // lines share operators
        s.lines.push_back(std::move(line));
    }

    for (int i = 0; i < jobCount; ++i) {
        Job job;
        job.id = std::to_string(i);
        job.name = "job" + job.id;
        job.productIndex = static_cast<int>(rng() % productCount);
        job.durationMinutes = 30 + static_cast<Minutes>(rng() % 270);
        job.minStartTime = 0;
        job.idealEndTime = static_cast<Minutes>(rng() % 4000);
        job.maxEndTime = job.idealEndTime + 500 + static_cast<Minutes>(rng() % 3000);
        s.jobs.push_back(std::move(job));
    }
    // Job 0 is pinned first on line 0. Job 1 is pinned unassigned (prepare puts it in the pool).
    s.jobs[0].pinned = true;
    s.lines[0].jobs.push_back(0);
    s.jobs[1].pinned = true;
    // The others go round-robin, every 7th to the pool.
    for (int i = 2; i < jobCount; ++i) {
        if (i % 7 == 0)
            s.unassignedJobs.push_back(i);
        else
            s.lines[i % 4].jobs.push_back(i);
    }
    return s;
}

// A random walk through the Editor, as the engine moves, with every constraint: incremental == a
// fresh assembly. `operators` gives each line's operator, -1 = none.
void verifyIncremental(const std::vector<int>& operators) {
    std::printf("== (a) Every constraint, incremental == a fresh assembly ==\n");
    PackagingSchedule s = buildRandomInstance(/*jobCount*/ 30, /*seed*/ 7);
    for (std::size_t l = 0; l < operators.size(); ++l) s.lines[l].operator_index = operators[l];
    ScoreCalculator::prepare(s);

    using Descriptor = optimaru::SolutionTraits<PackagingSchedule>;
    DecomposedCalculator calculator;
    everyConstraint().into(calculator);
    optimaru::Editor<PackagingSchedule> editor(s, calculator);

    std::mt19937_64 rng(123);
    const int list_count = Descriptor::list_count(s);
    int mismatches = 0;
    const int steps = 2000;
    for (int step = 0; step < steps; ++step) {
        const int kind = static_cast<int>(rng() % 5);
        if (kind < 3) {
            // Relocate a random element, possibly to the pool.
            int from = static_cast<int>(rng() % list_count);
            while (Descriptor::list_size(s, from) == 0) from = static_cast<int>(rng() % list_count);
            const int fromPos = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(s, from)));
            const int element = editor.remove(from, fromPos);
            const int to = static_cast<int>(rng() % list_count);
            const int toPos = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(s, to) + 1));
            editor.insert(to, toPos, element);
        } else if (kind == 3) {
            // Swap two elements, possibly of one list.
            int l1 = static_cast<int>(rng() % list_count);
            while (Descriptor::list_size(s, l1) == 0) l1 = static_cast<int>(rng() % list_count);
            int l2 = static_cast<int>(rng() % list_count);
            while (Descriptor::list_size(s, l2) == 0) l2 = static_cast<int>(rng() % list_count);
            const int p1 = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(s, l1)));
            const int p2 = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(s, l2)));
            if (l1 == l2 && p1 == p2) continue;
            const int e1 = Descriptor::element_at(s, l1, p1);
            const int e2 = Descriptor::element_at(s, l2, p2);
            editor.remove(l1, p1);
            editor.insert(l1, p1, e2);
            editor.remove(l2, p2);
            editor.insert(l2, p2, e1);
        } else {
            // 2-opt: reverse a random segment.
            int l = static_cast<int>(rng() % list_count);
            while (Descriptor::list_size(s, l) < 2) l = static_cast<int>(rng() % list_count);
            const int size = Descriptor::list_size(s, l);
            int first = static_cast<int>(rng() % static_cast<std::uint64_t>(size));
            int last = static_cast<int>(rng() % static_cast<std::uint64_t>(size));
            if (first > last) std::swap(first, last);
            if (first == last) continue;
            editor.reverse(l, first, last);
        }

        const optimaru::Score incremental = editor.score();
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        fresh.rebuild(s);
        const optimaru::Score full = fresh.score();
        if (!optimaru::scores_agree(incremental, full)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s fresh=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random list moves, incremental == fresh");

    // The pinned jobs did not move.
    check(!s.lines[0].jobs.empty() && s.lines[0].jobs[0] == 0,
          "pinned job 0 still first on line 0 after the walk");
    check(!s.unassignedJobs.empty() && s.unassignedJobs[0] == 1,
          "pinned job 1 still parked in the pool");
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (b) FULL_ASSERT solve ==\n");
    PackagingSchedule s = buildRandomInstance(/*jobCount*/ 14, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early, so that ruin and recreate runs under ScoreChecks::Full too.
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
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(s);
        check(final == recomputed, "solver-reported score == full recompute");
    }
    std::printf("\n");
}

void verifyPinnedSolve() {
    std::printf("== (c) Pinned jobs and the unassigned pool ==\n");
    {
        // What the solver asks before it sets the late acceptance stages
        // (optimaru::nothing_placed): with only pinned jobs in the lists, nothing is placed yet.
        const auto pinnedOnly = [] {
            PackagingSchedule fresh = buildRandomInstance(/*jobCount*/ 20, /*seed*/ 21);
            for (Line& line : fresh.lines) line.jobs.clear();
            fresh.unassignedJobs.clear();
            fresh.lines[0].jobs.push_back(0);  // job 0 is pinned first on line 0
            return fresh;
        };
        PackagingSchedule fresh = pinnedOnly();
        ScoreCalculator::prepare(fresh);  // parks job 1, pinned to no line, in the pool
        const bool parkedPinned = fresh.unassignedJobs == std::vector<int>{1};
        check(parkedPinned && optimaru::nothing_placed(fresh),
              "only the pinned jobs, one on a line and one in the pool: nothing is placed");
        PackagingSchedule started = pinnedOnly();
        started.lines[1].jobs.push_back(2);
        ScoreCalculator::prepare(started);
        check(!optimaru::nothing_placed(started),
              "one job that is not pinned on a line: something is placed");
        PackagingSchedule parked = pinnedOnly();
        parked.unassignedJobs.push_back(3);
        ScoreCalculator::prepare(parked);
        check(!optimaru::nothing_placed(parked),
              "one job that is not pinned in the pool: something is placed");
    }
    PackagingSchedule s = buildRandomInstance(/*jobCount*/ 20, /*seed*/ 21);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(3);
    config.step_limit = 20000;
    config.seed = 5;
    Solver solver(config);
    solver.solve(s);

    check(!s.lines[0].jobs.empty() && s.lines[0].jobs[0] == 0,
          "pinned job 0 kept position 0 of line 0");
    check(s.jobs[0].lineIndex == 0, "pinned job 0 derived lineIndex == 0");
    check(s.jobs[1].lineIndex == -1 && std::find(s.unassignedJobs.begin(), s.unassignedJobs.end(),
                                                 1) != s.unassignedJobs.end(),
          "pinned job 1 stayed unassigned (in the pool)");

    // Every job is in exactly one list.
    std::vector<int> membership(s.jobs.size(), 0);
    for (int l = 0; l < s.listCountWithPool(); ++l) {
        for (const int j : s.rawList(l)) ++membership[j];
    }
    bool eachOnce = true;
    for (std::size_t j = 0; j < s.jobs.size(); ++j) eachOnce = eachOnce && membership[j] == 1;
    check(eachOnce, "every job in exactly one list after the solve");

    const Score recomputed = ScoreCalculator::score(s);
    check(s.score == recomputed, "reported score == full recompute");
    std::printf("\n");
}

void verifyOperatorAssignment() {
    std::printf("== (d) Operator assignment (Line.operator stand-in) ==\n");
    {
        PackagingSchedule s = handSchedule(5);
        addLine(s, -1, {});
        addLine(s, -1, {});
        addLine(s, -1, {});
        assignMissingOperators(s);
        check(s.lines[0].operator_index == 0 && s.lines[1].operator_index == 1 &&
                      s.lines[2].operator_index == 2,
              "seeding is injective while operators remain (0,1,2)");
    }
    std::printf("\n");
}

void verifyDemo() {
    std::printf("== (e) demo instance (seed 37) ==\n");
    PackagingSchedule s = generateDemoData();
    check(static_cast<int>(s.products.size()) == 60, "60 products (10 ingredients x 6)");
    check(s.lineCount() == 5 && s.operators.size() == 5 && s.jobs.size() == 100,
          "5 lines, 5 operators, 100 jobs");

    bool sortedByName = true;
    for (std::size_t i = 1; i < s.jobs.size(); ++i)
        sortedByName = sortedByName && s.jobs[i - 1].name <= s.jobs[i].name;
    check(sortedByName, "jobs sorted by name");

    bool windowsOk = true;
    for (const Job& job : s.jobs) {
        windowsOk = windowsOk && job.durationMinutes >= 120 && job.durationMinutes < 300 &&
                    job.minStartTime >= 0 && job.minStartTime % (24 * 60) == 0 &&
                    job.idealEndTime % (24 * 60) == 16 * 60 &&
                    job.maxEndTime >= job.idealEndTime + 24 * 60;
    }
    check(windowsOk, "job durations and time windows match the generator");

    bool cleanupOk = true;
    const int productCount = static_cast<int>(s.products.size());
    for (int prev = 0; prev < productCount; ++prev) {
        for (int cur = 0; cur < productCount; ++cur) {
            const Minutes cleanup = s.cleanup(prev, cur);
            if (prev == cur)
                cleanupOk = cleanupOk && cleanup == 0;
            else
                cleanupOk = cleanupOk && (cleanup == 10 || (cleanup >= 30 && cleanup < 60));
        }
    }
    check(cleanupOk, "cleanup matrix: self 0, others 10 or [30, 60)");

    Solver::Config config;
    config.time_limit = std::chrono::seconds(15);
    config.target_score = {0,
                           -std::numeric_limits<double>::infinity()};  // stop at the first feasible
    config.seed = 1;
    Solver solver(config);
    solver.solve(s);
    check(s.score.hard == 0, "demo reaches 0hard (got " + s.score.str() + ")");
    check(s.score == ScoreCalculator::score(s), "reported score == full recompute");
    std::printf("\n");
}

void verifyMappingAndValidation() {
    std::printf("== (f) Score mapping and input validation ==\n");
    {
        const Score samples[] = {{0, 0, 0},
                                 {-3, -5, -7},
                                 {0, -123456, -9999999999LL},
                                 {-42, 0, -1},
                                 {0, -900000, -9999999999LL}};
        bool ok = true;
        for (const Score& score : samples) {
            const Score back = fromEngineScore(toEngineScore(score));
            ok = ok && back == score;
        }
        check(ok, "hard/medium/soft <-> engine hard/soft roundtrip is exact");
        // The fold is 10^10 and packs like the int64 `medium * kMediumUnit + soft`.
        bool packed = kMediumFold.kind == optimaru::MediumFold::Kind::IntoSoft &&
                      kMediumFold.unit == 1e10 && kMediumUnit == 10000000000LL &&
                      optimaru::MediumFoldOf<PackagingSchedule>::value.unit == kMediumFold.unit;
        for (const Score& score : samples) {
            const optimaru::Score engine = toEngineScore(score);
            packed = packed && engine.hard == score.hard &&
                     engine.soft == static_cast<double>(score.medium * kMediumUnit + score.soft);
        }
        check(packed, "medium fold = into_soft(10^10), identical to the int64 packing");
        check(toEngineScore({-1, 0, 0}) < toEngineScore({0, -900000, 0}) &&
                      toEngineScore({0, -1, 0}) < toEngineScore({0, 0, -9999999999LL}),
              "level dominance survives the mapping");
    }
    {
        // Scoring a pair with no cleanup entry throws.
        PackagingSchedule s = handSchedule(1);
        s.cleanupMinutes[PB * 3 + PA_S] = kMissingCleanup;
        addLine(s, 0, {{PB, 100}, {PA_S, 100}});
        bool threw = false;
        try {
            ScoreCalculator::score(s);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "missing cleanup entry throws on first use");
    }
    {
        PackagingSchedule s = handSchedule(1);
        addLine(s, 0, {{PA_S, 100}, {PA_S, 100, BIG, BIG, true}});
        bool threw = false;
        try {
            ScoreCalculator::prepare(s);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "pinned job after an unpinned one is rejected");
    }
    {
        PackagingSchedule s = handSchedule(1);
        addLine(s, 0, {{PA_S, 100}});
        s.unassignedJobs.push_back(0);
        bool threw = false;
        try {
            ScoreCalculator::prepare(s);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "job in two lists is rejected");
    }
    {
        // refresh() sees the new job and the new pin; prepare() alone keeps the old engine view.
        PackagingSchedule s = handSchedule(1);
        addLine(s, 0, {{PA_S, 100}, {PA_S, 100}});
        ScoreCalculator::score(s);
        Job extra = s.jobs[0];
        extra.id = "extra";
        s.jobs.push_back(extra);
        s.lines[0].jobs.push_back(2);
        s.jobs[0].pinned = true;
        ScoreCalculator::refresh(s);
        check(s.jobToEngine.size() == 3 && s.engineToJob.size() == 2 && s.jobToEngine[0] == -1 &&
                      s.pinnedPrefixLen[0] == 1,
              "refresh rebuilds the engine view after jobs and pins changed");
        s.lines[0].jobs.push_back(99);
        bool threw = false;
        try {
            ScoreCalculator::refresh(s);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "refresh validates a list changed after the first prepare");
    }
    {
        // The constraints throw too, and a solve whose search could meet the pair
        // is refused.
        PackagingSchedule s = handSchedule(1);
        s.cleanupMinutes[PB * 3 + PA_S] = kMissingCleanup;
        addLine(s, 0, {{PB, 100}, {PA_S, 100}});
        ScoreCalculator::prepare(s);
        bool assemblyThrew = false;
        try {
            DecomposedCalculator calculator;
            defaultConstraints().into(calculator);
            calculator.rebuild(s);
            calculator.score();
        } catch (const std::invalid_argument&) {
            assemblyThrew = true;
        }
        check(assemblyThrew, "missing cleanup entry throws in the constraints too");
        bool solveThrew = false;
        try {
            PackagingSchedule fresh = handSchedule(1);
            fresh.cleanupMinutes[PB * 3 + PA_S] = kMissingCleanup;
            addLine(fresh, 0, {{PA_S, 100}, {PB, 100}});  // a fine order to start from
            Solver::Config config;
            config.time_limit = std::chrono::milliseconds(50);
            config.step_limit = 20000;
            Solver(config).solve(fresh);
        } catch (const std::invalid_argument&) {
            solveThrew = true;
        }
        check(solveThrew, "a solve that could meet a missing cleanup pair is refused up front");
        // One job per product, both pinned: nothing can meet the pair.
        PackagingSchedule pinned = handSchedule(1);
        pinned.cleanupMinutes[PB * 3 + PA_S] = kMissingCleanup;
        addLine(pinned, 0, {{PA_S, 100, BIG, BIG, true}, {PB, 100, BIG, BIG, true}});
        ScoreCalculator::prepare(pinned);
        bool accepted = true;
        try {
            ScoreCalculator::requireCleanupForSearch(pinned);
        } catch (const std::invalid_argument&) {
            accepted = false;
        }
        check(accepted, "a missing pair no search can reach is accepted");
    }
    {
        PackagingSchedule s = handSchedule(1);
        addLine(s, 0, {{PA_S, kMaxChainMinutes}, {PA_S, 1}});
        bool threw = false;
        try {
            ScoreCalculator::prepare(s);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "durations adding up past 2^31 minutes are refused");
        PackagingSchedule late = handSchedule(1);
        addLine(late, 0, {{PA_S, 100, kMaxTime + 1, BIG}});
        threw = false;
        try {
            ScoreCalculator::prepare(late);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "a time outside +-2^40 minutes is refused");
    }
    std::printf("\n");
}

// Move previews == the move applied and scored afresh.
using Lists = optimaru::SolutionTraits<PackagingSchedule>;

// A component without a preview of its own: only cost() on the candidate members.
struct WalkedLateness final : detail::PerLineConstraint {
    WalkedLateness() : detail::PerLineConstraint("walkedLateness", 3.0, optimaru::Level::Soft) {}
    double cost(const PackagingSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        std::int64_t late = 0;
        detail::walkChain(schedule, unit, members, [&](int job, Minutes, Minutes, Minutes end) {
            late += std::max<Minutes>(0, end - schedule.jobs[job].maxEndTime);
        });
        return static_cast<double>(late);
    }
};

// One random preview; `applied` becomes the schedule after the move. False when the drawn move does
// not fit.
bool previewAndApply(DecomposedCalculator& calculator, const PackagingSchedule& schedule,
                     std::mt19937_64& rng, optimaru::Score& previewed, PackagingSchedule& applied) {
    const int lists = Lists::list_count(schedule);
    auto below = [&](int n) { return static_cast<int>(rng() % static_cast<std::uint64_t>(n)); };
    auto sizeOf = [&](int l) { return Lists::list_size(schedule, l); };
    applied = schedule;
    auto take = [&](int l, int from, int count) {
        std::vector<int> run;
        for (int i = 0; i < count; ++i) run.push_back(Lists::remove_element(applied, l, from));
        return run;
    };
    auto put = [&](int l, int at, const std::vector<int>& run) {
        for (const int element : run) Lists::insert_element(applied, l, at++, element);
    };
    const int l1 = below(lists);
    const int l2 = below(lists);
    switch (below(5)) {
        case 0: {  // segment move, within or between lists
            if (sizeOf(l1) == 0) return false;
            const int start = below(sizeOf(l1));
            const int length = 1 + below(std::min(3, sizeOf(l1) - start));
            const std::vector<int> run = take(l1, start, length);
            const int at = below(Lists::list_size(applied, l2) + 1);
            put(l2, at, run);
            return calculator.preview_segment_move(l1, start, length, l2, at, previewed);
        }
        case 1: {  // swap two elements
            if (sizeOf(l1) == 0 || sizeOf(l2) == 0) return false;
            const int p1 = below(sizeOf(l1));
            const int p2 = below(sizeOf(l2));
            if (l1 == l2 && p1 == p2) return false;
            const int e1 = Lists::element_at(schedule, l1, p1);
            const int e2 = Lists::element_at(schedule, l2, p2);
            take(l1, p1, 1);
            put(l1, p1, {e2});
            take(l2, p2, 1);
            put(l2, p2, {e1});
            return calculator.preview_swap(l1, p1, l2, p2, previewed);
        }
        case 2: {  // reverse a run
            if (sizeOf(l1) < 2) return false;
            const int first = below(sizeOf(l1) - 1);
            const int last = first + 1 + below(sizeOf(l1) - first - 1);
            Lists::reverse_segment(applied, l1, first, last);
            return calculator.preview_reverse(l1, first, last, previewed);
        }
        case 3: {  // tail swap
            if (l1 == l2) return false;
            const int c1 = below(sizeOf(l1) + 1);
            const int c2 = below(sizeOf(l2) + 1);
            const std::vector<int> tail1 = take(l1, c1, sizeOf(l1) - c1);
            const std::vector<int> tail2 = take(l2, c2, sizeOf(l2) - c2);
            put(l1, c1, tail2);
            put(l2, c2, tail1);
            return calculator.preview_tail_swap(l1, c1, l2, c2, previewed);
        }
        default: {  // insert a job that is in no list
            std::vector<char> placed(schedule.engineToJob.size(), 0);
            for (int l = 0; l < lists; ++l)
                for (int p = 0; p < sizeOf(l); ++p) placed[Lists::element_at(schedule, l, p)] = 1;
            const auto free = std::find(placed.begin(), placed.end(), 0);
            if (free == placed.end()) return false;
            const int element = static_cast<int>(free - placed.begin());
            const int at = below(sizeOf(l1) + 1);
            put(l1, at, {element});
            return calculator.preview_insert(l1, at, element, previewed);
        }
    }
}

void verifyPreviews() {
    std::printf("== (g) Move previews == the move applied ==\n");
    struct Case {
        const char* label;
        std::function<ConstraintAssembly()> assembly;
    };
    const std::vector<Case> cases = {
            {"every constraint", [] { return everyConstraint(); }},
            {"shaped and re-weighted",
             [] {
                 ConstraintAssembly assembly = defaultConstraints();
                 assembly.exponent("afterIdealEndTimeCost", 1.5);
                 assembly.exponent("operatorCleaningConflictCost", 2.0);
                 assembly.offset("unassignedJobsCost", 200.0);
                 assembly.weight("maxEndTimeCost", 3.0);
                 // Jumps at 0, so the list is written out and cost() asked.
                 assembly.offset("squaredMakespanCost", -5.0);
                 return assembly;
             }},
            {"with a component that has only cost()",
             [] {
                 ConstraintAssembly assembly = defaultConstraints();
                 assembly.emplace<WalkedLateness>();
                 return assembly;
             }},
    };
    for (const Case& c : cases) {
        PackagingSchedule schedule = buildRandomInstance(/*jobCount*/ 30, /*seed*/ 11);
        // Some jobs in no list, for preview_insert.
        for (int l = 1; l < 4; ++l) schedule.lines[l].jobs.pop_back();
        ScoreCalculator::prepare(schedule);
        std::mt19937_64 rng(31);
        DecomposedCalculator calculator;
        c.assembly().into(calculator);
        calculator.rebuild(schedule);
        optimaru::Editor<PackagingSchedule> editor(schedule, calculator);
        const auto listOf = [](const PackagingSchedule& s, int l) {
            std::vector<int> elements;
            for (int p = 0; p < Lists::list_size(s, l); ++p)
                elements.push_back(Lists::element_at(s, l, p));
            return elements;
        };
        check(calculator.has_previews(), std::string(c.label) + ": previews are served");
        int asked = 0;
        int mismatches = 0;
        for (int i = 0; i < 3000; ++i) {
            optimaru::Score previewed;
            PackagingSchedule applied;
            if (!previewAndApply(calculator, schedule, rng, previewed, applied)) continue;
            ++asked;
            DecomposedCalculator fresh;
            c.assembly().into(fresh);
            fresh.rebuild(applied);
            if (!optimaru::scores_agree(previewed, fresh.score())) ++mismatches;
            // Now and then make the move, so that the next previews start from refreshed caches.
            if (i % 5 == 0) {
                for (int l = 0; l < Lists::list_count(schedule); ++l) {
                    if (listOf(schedule, l) == listOf(applied, l)) continue;
                    editor.begin_list_edit(l);
                    while (Lists::list_size(schedule, l) > 0) Lists::remove_element(schedule, l, 0);
                    for (int p = 0; p < Lists::list_size(applied, l); ++p)
                        Lists::insert_element(schedule, l, p, Lists::element_at(applied, l, p));
                    editor.end_list_edit(l);
                }
                if (!optimaru::scores_agree(calculator.score(), fresh.score())) ++mismatches;
            }
        }
        check(asked > 1500 && mismatches == 0,
              std::string(c.label) + ": " + std::to_string(asked) +
                      " previews of every kind == the move applied and scored afresh");
    }
    std::printf("\n");
}

}  // namespace

// A stopped construction puts its tail in the pool the traits name
// (construct/cheapest_insertion.hpp).
static_assert(optimaru::has_unassigned_list_v<optimaru::SolutionTraits<fp::PackagingSchedule>,
                                              fp::PackagingSchedule>,
              "the traits name the unassigned pool");

int main() {
    verifyIncremental({0, 1, 0, 1});
    verifyIncremental({-1, -1, -1, -1});  // without operators all lines count as sharing one
    verifyIncremental({0, 0, 1, -1});
    verifyFullAssertSolve();
    verifyPinnedSolve();
    verifyOperatorAssignment();
    verifyDemo();
    verifyMappingAndValidation();
    verifyPreviews();

    if (failures == 0) {
        std::printf("All food-packaging checks PASSED.\n");
        return 0;
    }
    std::printf("%d food-packaging check(s) FAILED.\n", failures);
    return 1;
}
