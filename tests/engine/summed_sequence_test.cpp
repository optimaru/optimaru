// optimaru::SummedSequenceObjective, on a small routing problem of its own:
//   (a) its score against a full recompute, on random layouts and along a
//       random walk of list edits
//   (b) every preview against the applied score, with routes of two speeds
//       (a piece driven at another speed than its list's is read leg by
//       leg), with and without the segment term's deadlines binding
//   (c) a segment term that says it is inactive is skipped
//   (d) a solve under ScoreChecks::Full
//   (e) a term with knobs (TermInstance), against weighted_cost
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "optimaru/score/summed_sequence_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/testing/check.hpp"
#include "optimaru/testing/preview_parity.hpp"
#include "optimaru/utils/random.hpp"

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

// Jobs on a line, served by routes that start at a depot; the last list is
// the pool of jobs no route serves. A route drives at its speed (1 or 2
// seconds per unit) and may return to its depot.
struct Job {
    int x = 0;
    std::int64_t load = 0;
    std::int64_t service = 0;
    std::int64_t close = 0;  // the latest arrival without a charge
    std::int64_t penalty = 0;
};
struct Vehicle {
    int depot = 0;
    int speed = 1;
    bool returns = false;
    std::int64_t capacity = 0;
    std::int64_t departure = 0;
    std::int64_t deadline = 0;  // 0: none; else the latest end of the route
};
struct Plan {
    std::vector<Job> jobs;
    std::vector<Vehicle> vehicles;
    std::vector<std::vector<int>> lists;  // the vehicles', then the pool
};

}  // namespace

template <>
struct optimaru::SolutionTraits<Plan> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const Plan& s) { return static_cast<int>(s.lists.size()); }
    static int element_count(const Plan& s) { return static_cast<int>(s.jobs.size()); }
    static int list_size(const Plan& s, int l) {
        return static_cast<int>(s.lists[static_cast<std::size_t>(l)].size());
    }
    static int element_at(const Plan& s, int l, int p) {
        return s.lists[static_cast<std::size_t>(l)][static_cast<std::size_t>(p)];
    }
    static void insert_element(Plan& s, int l, int p, int e) {
        auto& list = s.lists[static_cast<std::size_t>(l)];
        list.insert(list.begin() + p, e);
    }
    static int remove_element(Plan& s, int l, int p) {
        auto& list = s.lists[static_cast<std::size_t>(l)];
        const int e = list[static_cast<std::size_t>(p)];
        list.erase(list.begin() + p);
        return e;
    }
    static void reverse_segment(Plan& s, int l, int first, int last) {
        auto& list = s.lists[static_cast<std::size_t>(l)];
        std::reverse(list.begin() + first, list.begin() + last + 1);
    }
    static int unassigned_list(const Plan& s) { return static_cast<int>(s.lists.size()) - 1; }
};

namespace {

bool isPool(const Plan& plan, int list) { return list >= static_cast<int>(plan.vehicles.size()); }

struct Domain {
    using Solution = Plan;
    struct Route {
        int speed;
        int depot;  // -1: the pool, no legs to a depot
        bool returns;
        std::int64_t departure;
    };
    struct Junction {
        bool none;
        int from, to;  // positions on the line
        int speed;
    };
    static constexpr bool kAlikeListsScoreAlike = false;
    static int list_count(const Plan& plan) { return static_cast<int>(plan.lists.size()); }
    static const std::vector<int>& elements(const Plan& plan, int list) {
        return plan.lists[static_cast<std::size_t>(list)];
    }
    static Route route(const Plan& plan, int list) {
        if (isPool(plan, list)) return {1, -1, false, 0};
        const Vehicle& v = plan.vehicles[static_cast<std::size_t>(list)];
        return {v.speed, v.depot, v.returns, v.departure};
    }
    static Junction junction(const Plan& plan, const Route& route, int from, int to) {
        auto x = [&](int job) { return plan.jobs[static_cast<std::size_t>(job)].x; };
        if (from < 0) {
            if (to < 0 || route.depot < 0) return {true, 0, 0, route.speed};
            return {false, route.depot, x(to), route.speed};
        }
        if (to < 0) {
            if (!route.returns || route.depot < 0) return {true, 0, 0, route.speed};
            return {false, x(from), route.depot, route.speed};
        }
        return {false, x(from), x(to), route.speed};
    }
    static bool legs_fit(const Plan& plan, const Route& route, int source) {
        return route.speed == Domain::route(plan, source).speed;
    }
    static optimaru::Score score(std::int64_t hard, double medium, double soft) {
        return optimaru::Score{-hard, -medium * 1e6 - soft};
    }
    static std::int64_t drive(const Junction& j) {
        return j.none ? 0 : static_cast<std::int64_t>(std::abs(j.to - j.from)) * j.speed;
    }
};

struct LoadTerm {  // hard: load over capacity
    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    optimaru::Level level = optimaru::Level::Hard;
    std::int64_t weight = 3;
    Sum element(const Plan& plan, int job) const {
        return plan.jobs[static_cast<std::size_t>(job)].load;
    }
    std::int64_t cost(const Plan& plan, int list, Sum load) const {
        if (isPool(plan, list)) return 0;
        return std::max<std::int64_t>(
                0, load - plan.vehicles[static_cast<std::size_t>(list)].capacity);
    }
};

struct DriveTerm {  // soft: the seconds driven
    using Sum = std::int64_t;
    static constexpr bool kElements = false;
    static constexpr bool kLegs = true;
    optimaru::Level level = optimaru::Level::Soft;
    std::int64_t weight = 1;
    Sum leg(const Plan&, const Domain::Junction& j) const { return Domain::drive(j); }
    std::int64_t cost(const Plan& plan, int list, Sum driving) const {
        return isPool(plan, list) ? 0 : driving;
    }
};

struct PoolTerm {  // medium: the penalties of the jobs in the pool
    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    optimaru::Level level = optimaru::Level::Medium;
    std::int64_t weight = 1;
    Sum element(const Plan& plan, int job) const {
        return plan.jobs[static_cast<std::size_t>(job)].penalty;
    }
    std::int64_t cost(const Plan& plan, int list, Sum penalty) const {
        return isPool(plan, list) ? penalty : 0;
    }
};

// Hard: the seconds each job is reached past its close, and the seconds a
// route ends past its vehicle's deadline. No job waits, so a run's summary
// is its duration and the latest entry that keeps it on time.
struct DeadlineTerm {
    struct Seg {
        std::int64_t duration;  // first arrival -> departure from the last
        std::int64_t slack;     // the latest first arrival with no job late
    };
    using State = std::int64_t;  // the arrival at a job
    using Leg = std::int64_t;
    struct Acc {
        std::int64_t time = 0;
        bool late = false;
    };
    bool enabled = true;

    Leg leg(const Plan&, const Domain::Junction& j) const { return Domain::drive(j); }
    Seg element(const Plan& plan, int job) const {
        const Job& j = plan.jobs[static_cast<std::size_t>(job)];
        return {j.service, j.close};
    }
    Seg join(const Plan&, const Seg& a, Leg leg, const Seg& b) const {
        return {a.duration + leg + b.duration, std::min(a.slack, b.slack - a.duration - leg)};
    }
    Acc start(const Plan&, const Domain::Route& route) const { return {route.departure, false}; }
    State enter(const Plan&, const Acc& acc, Leg leg) const { return acc.time + leg; }
    bool free(const Plan&, const Seg& run, State entry) const { return entry <= run.slack; }
    Acc pass(const Plan&, const Acc& acc, State entry, const Seg& run, bool free) const {
        return {entry + run.duration, acc.late || !free};
    }
    Acc close(const Plan&, const Acc& acc, Leg leg) const { return {acc.time + leg, acc.late}; }
    State next(const Plan& plan, State at, int from, Leg leg, int) const {
        return at + plan.jobs[static_cast<std::size_t>(from)].service + leg;
    }
    std::int64_t charge(const Plan& plan, State at, int job) const {
        return std::max<std::int64_t>(0, at - plan.jobs[static_cast<std::size_t>(job)].close);
    }
    bool active(const Plan&) const { return enabled; }
    template <typename Exact, typename Emit>
    void costs(const Plan& plan, int list, const Acc& whole, Exact&& exact, Emit&& emit) const {
        if (isPool(plan, list)) return;
        if (whole.late) emit(optimaru::Level::Hard, exact());
        const std::int64_t deadline = plan.vehicles[static_cast<std::size_t>(list)].deadline;
        if (deadline > 0 && whole.time > deadline)
            emit(optimaru::Level::Hard, 2 * (whole.time - deadline));
    }
};

using Calculator =
        optimaru::SummedSequenceObjective<Domain, LoadTerm, DriveTerm, PoolTerm, DeadlineTerm>;

// The same score, list by list, with nothing kept between calls.
optimaru::Score recompute(const Plan& plan, bool deadlines) {
    std::int64_t hard = 0, medium = 0, soft = 0;
    for (std::size_t l = 0; l < plan.lists.size(); ++l) {
        const std::vector<int>& list = plan.lists[l];
        if (isPool(plan, static_cast<int>(l))) {
            for (int job : list) medium += plan.jobs[static_cast<std::size_t>(job)].penalty;
            continue;
        }
        const Vehicle& v = plan.vehicles[l];
        std::int64_t load = 0, time = v.departure, driving = 0;
        int at = v.depot;
        for (int job : list) {
            const Job& j = plan.jobs[static_cast<std::size_t>(job)];
            const std::int64_t leg = static_cast<std::int64_t>(std::abs(j.x - at)) * v.speed;
            driving += leg;
            time += leg;
            if (deadlines) hard += std::max<std::int64_t>(0, time - j.close);
            time += j.service;
            load += j.load;
            at = j.x;
        }
        if (v.returns && !list.empty()) {
            const std::int64_t leg = static_cast<std::int64_t>(std::abs(v.depot - at)) * v.speed;
            driving += leg;
            time += leg;
        }
        hard += 3 * std::max<std::int64_t>(0, load - v.capacity);
        if (deadlines && v.deadline > 0 && time > v.deadline) hard += 2 * (time - v.deadline);
        soft += driving;
    }
    return Domain::score(hard, medium, soft);
}

// `tight`: closes and deadlines that bind; otherwise none does.
Plan randomPlan(int jobs, int vehicles, bool tight, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    Plan plan;
    for (int i = 0; i < jobs; ++i) {
        Job job;
        job.x = optimaru::random_int(rng, 0, 1000);
        job.load = optimaru::random_int(rng, 1, 20);
        job.service = optimaru::random_int(rng, 0, 30);
        job.close = tight ? optimaru::random_int(rng, 200, 4000) : 1000000000;
        job.penalty = optimaru::random_int(rng, 50, 500);
        plan.jobs.push_back(job);
    }
    for (int v = 0; v < vehicles; ++v) {
        Vehicle vehicle;
        vehicle.depot = optimaru::random_int(rng, 0, 1000);
        vehicle.speed = v % 2 == 0 ? 1 : 2;
        vehicle.returns = v % 3 != 2;
        vehicle.capacity = optimaru::random_int(rng, 40, 90);
        vehicle.departure = optimaru::random_int(rng, 0, 100);
        vehicle.deadline = tight && v % 2 == 1 ? optimaru::random_int(rng, 1500, 5000) : 0;
        plan.vehicles.push_back(vehicle);
    }
    plan.lists.assign(static_cast<std::size_t>(vehicles) + 1, {});
    for (int i = 0; i < jobs; ++i)
        plan.lists[static_cast<std::size_t>(optimaru::random_index(rng, vehicles + 1))].push_back(
                i);
    return plan;
}

void verifyRecompute() {
    std::printf("== (a) score == full recompute ==\n");
    for (bool tight : {false, true}) {
        const std::string kind = tight ? "deadlines bind" : "no deadline binds";
        Plan plan = randomPlan(40, 5, tight, tight ? 7 : 8);
        Calculator calculator;
        std::mt19937_64 rng(5);
        int layouts = 0;
        for (int round = 0; round < 50; ++round) {
            Plan copy = randomPlan(40, 5, tight, 100 + static_cast<std::uint64_t>(round));
            calculator.rebuild(copy);
            layouts += calculator.score() == recompute(copy, true) ? 1 : 0;
        }
        check(layouts == 50, kind + ": 50 random layouts score as the recompute");

        using Traits = optimaru::SolutionTraits<Plan>;
        calculator.rebuild(plan);
        int mismatches = 0;
        for (int step = 0; step < 500; ++step) {
            const int from = optimaru::random_index(rng, Traits::list_count(plan));
            if (Traits::list_size(plan, from) == 0) continue;
            const int to = optimaru::random_index(rng, Traits::list_count(plan));
            calculator.before_list_edit(from);
            const int job = Traits::remove_element(
                    plan, from, optimaru::random_index(rng, Traits::list_size(plan, from)));
            calculator.after_list_edit(from);
            calculator.before_list_edit(to);
            Traits::insert_element(
                    plan, to, optimaru::random_index(rng, Traits::list_size(plan, to) + 1), job);
            calculator.after_list_edit(to);
            if (!(calculator.score() == recompute(plan, true))) ++mismatches;
        }
        check(mismatches == 0, kind + ": the score follows 500 list edits");
    }
    std::printf("\n");
}

void verifyPreviews() {
    std::printf("== (b) previews == applied score ==\n");
    for (bool tight : {false, true}) {
        const std::string kind = tight ? "deadlines bind" : "no deadline binds";
        Plan plan = randomPlan(48, 6, tight, tight ? 11 : 12);
        Calculator calculator;
        optimaru::Editor<Plan> editor(plan, calculator);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/3, /*trials=*/4000);
        std::printf("    %d moves checked, %d declined\n", parity.checked, parity.declined);
        check(parity.all_equal() && parity.previewed > 2000 && parity.declined == 0,
              kind + ": every preview served and equal to the applied score");
        if (tight) check(calculator.penalties().hard > 0, "the deadlines are charged");
    }
    std::printf("\n");
}

// Runs of 3 to 6 jobs from the middle of one list, forward and reversed,
// moved within it and into another: the sparse tables, not the arrays kept
// for runs at either end of a list.
void verifyMiddleRuns() {
    std::printf("== (b) middle runs ==\n");
    Plan plan = randomPlan(48, 3, /*tight=*/true, 23);
    plan.lists.assign(4, {});
    for (int i = 0; i < 48; ++i) plan.lists[static_cast<std::size_t>(i % 2)].push_back(i);
    Calculator calculator;
    optimaru::Editor<Plan> editor(plan, calculator);
    int checked = 0, wrong = 0;
    for (int begin = 2; begin < 14; ++begin) {
        for (int length = 3; length <= 6; ++length) {
            for (int to : {0, 1}) {
                optimaru::Score preview;
                const int at = to == 0 ? 0 : 7;
                if (!calculator.preview_segment_move(0, begin, length, to, at, preview)) continue;
                // Applied one job at a time through the editor's hooks.
                std::vector<int> run;
                for (int k = 0; k < length; ++k) run.push_back(editor.remove(0, begin));
                for (int k = 0; k < length; ++k)
                    editor.insert(to, at + k, run[static_cast<std::size_t>(k)]);
                ++checked;
                wrong += optimaru::scores_agree(preview, calculator.score()) ? 0 : 1;
                for (int k = 0; k < length; ++k) editor.remove(to, at);
                for (int k = 0; k < length; ++k)
                    editor.insert(0, begin + k, run[static_cast<std::size_t>(k)]);
            }
            optimaru::Score reversed;
            if (calculator.preview_reverse(0, begin, begin + length - 1, reversed)) {
                editor.reverse(0, begin, begin + length - 1);
                ++checked;
                wrong += optimaru::scores_agree(reversed, calculator.score()) ? 0 : 1;
                editor.reverse(0, begin, begin + length - 1);
            }
        }
    }
    check(checked == 144 && wrong == 0,
          "144 moves and reversals of middle runs preview the applied score");
    std::printf("\n");
}

void verifyInactive() {
    std::printf("== (c) an inactive segment term ==\n");
    Plan plan = randomPlan(30, 4, /*tight=*/true, 13);
    DeadlineTerm off;
    off.enabled = false;
    Calculator calculator{LoadTerm{}, DriveTerm{}, PoolTerm{}, off};
    optimaru::Editor<Plan> editor(plan, calculator);
    check(calculator.score() == recompute(plan, false) &&
                  !(recompute(plan, false) == recompute(plan, true)),
          "its costs are left out, where they would count");
    const optimaru::testing::PreviewParity parity =
            optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/4, /*trials=*/2000);
    check(parity.all_equal() && parity.declined == 0, "the previews leave it out too");
    std::printf("\n");
}

// A term with knobs: the load over capacity, priced by four instances (a whole
// weight on hard, a fractional weight with an exponent, a literal offset that
// charges a raw 0, a whole weight on soft), against weighted_cost per vehicle.
struct KnobLoadTerm {
    static constexpr int kSlots = 1;
    std::vector<optimaru::TermInstance> instances[kSlots];
    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    Sum element(const Plan& plan, int job) const {
        return plan.jobs[static_cast<std::size_t>(job)].load;
    }
    template <typename Emit>
    void costs(const Plan& plan, int list, Sum load, Emit&& emit) const {
        if (isPool(plan, list)) return;
        emit(0, std::max<std::int64_t>(
                        0, load - plan.vehicles[static_cast<std::size_t>(list)].capacity));
    }
};
using Knobbed = optimaru::SummedSequenceObjective<Domain, KnobLoadTerm, DriveTerm, PoolTerm>;

const std::vector<optimaru::TermInstance> kKnobs = {
        {"over", 3.0, optimaru::Level::Hard, 1.0, 0.0, true},
        {"overSq", 0.37, optimaru::Level::Soft, 1.5, 0.0, true},
        {"literal", 1.0, optimaru::Level::Soft, 1.0, 3.0, false},
        {"whole", 2.0, optimaru::Level::Soft, 1.0, 0.0, true}};
// The same slot with a weight of 2^32 (past the integer path: weighed in
// doubles) and a weight-0 instance with a literal offset (costs exactly 0).
const std::vector<optimaru::TermInstance> kWideKnobs = {
        {"over", 3.0, optimaru::Level::Hard, 1.0, 0.0, true},
        {"wide", 4294967296.0, optimaru::Level::Soft, 1.0, 0.0, true},
        {"off", 0.0, optimaru::Level::Soft, 2.0, 5.0, false},
        {"whole", 2.0, optimaru::Level::Soft, 1.0, 0.0, true}};

optimaru::Score recomputeKnobbed(const Plan& plan,
                                 const std::vector<optimaru::TermInstance>& knobs) {
    std::int64_t hard = 0, medium = 0;
    double soft = 0.0;
    for (std::size_t l = 0; l < plan.lists.size(); ++l) {
        if (isPool(plan, static_cast<int>(l))) {
            for (int job : plan.lists[l])
                medium += plan.jobs[static_cast<std::size_t>(job)].penalty;
            continue;
        }
        const Vehicle& v = plan.vehicles[l];
        std::int64_t load = 0, driving = 0;
        int at = v.depot;
        for (int job : plan.lists[l]) {
            const Job& j = plan.jobs[static_cast<std::size_t>(job)];
            driving += static_cast<std::int64_t>(std::abs(j.x - at)) * v.speed;
            load += j.load;
            at = j.x;
        }
        if (v.returns && !plan.lists[l].empty())
            driving += static_cast<std::int64_t>(std::abs(v.depot - at)) * v.speed;
        const auto raw = static_cast<double>(std::max<std::int64_t>(0, load - v.capacity));
        for (const optimaru::TermInstance& k : knobs) {
            const double value =
                    optimaru::weighted_cost(k.weight, raw, k.exponent, k.offset, k.clip);
            if (k.level == optimaru::Level::Hard) {
                hard += std::llround(value);
            } else {
                soft += value;
            }
        }
        soft += static_cast<double>(driving);
    }
    return Domain::score(hard, static_cast<double>(medium), soft);
}

void verifyKnobs(const char* title, const std::vector<optimaru::TermInstance>& knobs) {
    std::printf("== (e) a term with knobs: %s ==\n", title);
    Plan plan = randomPlan(40, 5, /*tight=*/false, 29);
    Knobbed calculator;
    std::get<0>(calculator.terms()).instances[0] = knobs;
    calculator.rebuild(plan);
    const optimaru::Score initial = calculator.score();
    check(optimaru::scores_agree(initial, recomputeKnobbed(plan, knobs)),
          "whole and fractional weights, an exponent and a literal offset: as weighted_cost");
    // 2000 list edits, then each undone in reverse: the total returns to where it began.
    using Traits = optimaru::SolutionTraits<Plan>;
    std::mt19937_64 rng(31);
    struct Edit {
        int from, at, to, into;
    };
    std::vector<Edit> edits;
    int wrong = 0;
    for (int step = 0; step < 2000; ++step) {
        const int from = optimaru::random_index(rng, Traits::list_count(plan));
        if (Traits::list_size(plan, from) == 0) continue;
        const int at = optimaru::random_index(rng, Traits::list_size(plan, from));
        const int to = optimaru::random_index(rng, Traits::list_count(plan));
        calculator.before_list_edit(from);
        const int job = Traits::remove_element(plan, from, at);
        calculator.after_list_edit(from);
        const int into = optimaru::random_index(rng, Traits::list_size(plan, to) + 1);
        calculator.before_list_edit(to);
        Traits::insert_element(plan, to, into, job);
        calculator.after_list_edit(to);
        edits.push_back({from, at, to, into});
        if (step % 50 == 0)
            wrong += optimaru::scores_agree(calculator.score(), recomputeKnobbed(plan, knobs)) ? 0
                                                                                               : 1;
    }
    check(wrong == 0, "the knobbed score follows the edits");
    for (auto e = edits.rbegin(); e != edits.rend(); ++e) {
        calculator.before_list_edit(e->to);
        const int job = Traits::remove_element(plan, e->to, e->into);
        calculator.after_list_edit(e->to);
        calculator.before_list_edit(e->from);
        Traits::insert_element(plan, e->from, e->at, job);
        calculator.after_list_edit(e->from);
    }
    const optimaru::Score back = calculator.score();
    check(back.hard == initial.hard && std::fabs(back.soft - initial.soft) <=
                                               1e-9 * std::max(1.0, std::fabs(initial.soft)),
          "after the edits are undone the total is where it began");
    optimaru::Editor<Plan> editor(plan, calculator);
    const optimaru::testing::PreviewParity parity =
            optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/6, /*trials=*/3000);
    check(parity.all_equal() && parity.declined == 0, "its previews equal the applied score");
    std::printf("\n");
}

void verifySolve() {
    std::printf("== (d) a solve under ScoreChecks::Full ==\n");
    Plan plan = randomPlan(30, 4, /*tight=*/true, 17);
    const optimaru::Score before = recompute(plan, true);
    Calculator calculator;
    optimaru::Settings settings;
    settings.run.score_checks = optimaru::ScoreChecks::Full;
    settings.stop.step_limit = 3000;
    settings.run.seed = 1;
    bool corrupted = false;
    try {
        optimaru::Solver<Plan> solver(settings);
        solver.solve(plan, calculator);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  %s\n", e.what());
    }
    check(!corrupted, "every step and preview agrees with the full recompute");
    check(recompute(plan, true) > before, "the solve improves the plan");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyRecompute();
    verifyPreviews();
    verifyMiddleRuns();
    verifyInactive();
    verifyKnobs("four instances in one slot", kKnobs);
    verifyKnobs("a weight past the integer path, and a weight 0", kWideKnobs);
    verifySolve();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
