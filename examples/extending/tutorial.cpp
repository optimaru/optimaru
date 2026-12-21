// SPDX-License-Identifier: Apache-2.0
//
// Adding constraints and a move, from the easiest way to the fastest one.
//
// A walk-through on a toy problem small enough to read in one sitting: jobs on
// machines. docs/extending-step-by-step.md explains each step; the code blocks
// there are copied from the regions marked `[tutorial:<name>]` below, and
// tests/test_tutorial.py checks that they still are.
//
//   cmake -B build -DOPTIMARU_USE_CASES=none && cmake --build build --target extending_tutorial
//   ./build/extending_tutorial            # checks every step (what ctest runs)
//   ./build/extending_tutorial --measure  # also times them and compares the move on and off
//
// It needs nothing but the engine headers in core/optimaru/: no use case, no Python.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/utils/random.hpp"

// ---------------------------------------------------------------------------
// The problem: every job goes on one machine.
// ---------------------------------------------------------------------------

// [tutorial:problem]
struct Shop {
    int machine_count = 0;
    std::vector<int> duration;                // per job, in minutes
    std::vector<std::vector<int>> conflicts;  // per job: the jobs it must not share a machine with
    std::vector<int> machine;                 // the decision: the machine of each job, -1 = none
};

// How the engine reads and writes a Shop: each job (entity) takes a machine (value).
template <>
struct optimaru::SolutionTraits<Shop> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const Shop& s) { return static_cast<int>(s.machine.size()); }
    static int value_count(const Shop& s) { return s.machine_count; }
    static int value_of(const Shop& s, int job) { return s.machine[job]; }
    static void assign(Shop& s, int job, int machine) { s.machine[job] = machine; }
};
// [/tutorial:problem]

namespace {

using Level = optimaru::Level;

// A random instance: `jobs` jobs on `machines` machines, each job in conflict
// with about `degree` others.
Shop makeShop(int jobs, int machines, int degree, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    Shop s;
    s.machine_count = machines;
    s.duration.resize(jobs);
    s.conflicts.resize(jobs);
    s.machine.assign(jobs, -1);
    for (int j = 0; j < jobs; ++j) s.duration[j] = optimaru::random_int(rng, 10, 90);
    for (int k = 0; k < jobs * degree / 2; ++k) {
        const int a = optimaru::random_index(rng, jobs);
        const int b = optimaru::random_index(rng, jobs);
        if (a == b) continue;
        s.conflicts[a].push_back(b);
        s.conflicts[b].push_back(a);
    }
    return s;
}

bool inConflict(const Shop& s, int a, int b) {
    for (int c : s.conflicts[a])
        if (c == b) return true;
    return false;
}

// ---------------------------------------------------------------------------
// Constraint 1, a unit constraint: two conflicting jobs on one machine.
// ---------------------------------------------------------------------------

// Step 2: one function. The engine calls cost() for the machines a move
// touched and keeps every other machine's cost from before, so this is all a
// correct constraint needs: no bookkeeping, no deltas.
// [tutorial:conflict-v1]
struct ConflictCost final : optimaru::UnitConstraint<Shop> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr Level kDefaultLevel = Level::Hard;
    explicit ConflictCost(double weight = kDefaultWeight)
        : UnitConstraint("conflictCost", weight, kDefaultLevel) {}

    // The raw cost of one machine: the conflicting pairs among its jobs.
    double cost(const Shop& s, int /*machine*/, const std::vector<int>& jobs) const override {
        double pairs = 0;
        for (std::size_t a = 0; a < jobs.size(); ++a)
            for (std::size_t b = a + 1; b < jobs.size(); ++b)
                if (inConflict(s, jobs[a], jobs[b])) pairs += 1;
        return pairs;
    }
};
// [/tutorial:conflict-v1]

// Step 4: the same constraint, plus the cost of one job joining or leaving a
// machine. A move now costs O(jobs on the machine) instead of O(jobs^2).
// [tutorial:conflict-v2]
struct FastConflictCost final : optimaru::UnitConstraint<Shop> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr Level kDefaultLevel = Level::Hard;
    explicit FastConflictCost(double weight = kDefaultWeight)
        : UnitConstraint("conflictCost", weight, kDefaultLevel) {}

    double cost(const Shop& s, int /*machine*/, const std::vector<int>& jobs) const override {
        double pairs = 0;
        for (std::size_t a = 0; a < jobs.size(); ++a)
            for (std::size_t b = a + 1; b < jobs.size(); ++b)
                if (inConflict(s, jobs[a], jobs[b])) pairs += 1;
        return pairs;
    }

    // cost(jobs with `job`) - cost(jobs without `job`): the pairs `job` makes
    // with the OTHER jobs on the machine. `jobs` may or may not hold `job`.
    bool supports_delta() const override { return true; }
    double delta_cost(const Shop& s, int /*machine*/, const std::vector<int>& jobs,
                      int job) const override {
        double pairs = 0;
        for (int other : jobs)
            if (other != job && inConflict(s, job, other)) pairs += 1;
        return pairs;
    }
};
// [/tutorial:conflict-v2]

// ---------------------------------------------------------------------------
// Constraint 2, a global constraint: uneven machine loads.
// ---------------------------------------------------------------------------
//
// The cost is the sum over machines of (load - mean load)^2, written
// sum(load^2) - total^2 / machines. It belongs to no single machine, so it is
// a GlobalConstraint: it keeps what it needs and is told what changed.

// Step 5: keep each machine's load and recount a machine when it changes.
// [tutorial:balance-v1]
struct LoadBalanceCost final : optimaru::GlobalConstraint<Shop> {
    static constexpr double kDefaultWeight = 0.01;
    static constexpr Level kDefaultLevel = Level::Soft;
    explicit LoadBalanceCost(double weight = kDefaultWeight)
        : GlobalConstraint("loadBalanceCost", weight, kDefaultLevel) {}

    void reset(const Shop& s, const std::vector<std::vector<int>>& jobs_per_machine) override {
        load_.assign(jobs_per_machine.size(), 0);
        for (std::size_t m = 0; m < jobs_per_machine.size(); ++m)
            on_unit_changed(s, static_cast<int>(m), jobs_per_machine[m]);
    }
    void on_unit_changed(const Shop& s, int machine, const std::vector<int>& jobs) override {
        std::int64_t load = 0;
        for (int job : jobs) load += s.duration[job];
        load_[machine] = load;
    }
    double cost() const override {
        std::int64_t total = 0, squares = 0;
        for (std::int64_t load : load_) {
            total += load;
            squares += load * load;
        }
        return static_cast<double>(squares) -
               static_cast<double>(total) * static_cast<double>(total) / load_.size();
    }

private:
    std::vector<std::int64_t> load_;
};
// [/tutorial:balance-v1]

// Step 6: hear each job join or leave instead, and keep the two sums the cost
// is made of. Every change and the cost are O(1).
// [tutorial:balance-v2]
struct FastLoadBalanceCost final : optimaru::MemberChangeGlobalConstraint<Shop> {
    static constexpr double kDefaultWeight = 0.01;
    static constexpr Level kDefaultLevel = Level::Soft;
    explicit FastLoadBalanceCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("loadBalanceCost", weight, kDefaultLevel) {}

    void reset(const Shop& s, const std::vector<std::vector<int>>& jobs_per_machine) override {
        load_.assign(jobs_per_machine.size(), 0);
        total_ = squares_ = 0;
        for (std::size_t m = 0; m < jobs_per_machine.size(); ++m)
            for (int job : jobs_per_machine[m])
                on_member_changed(s, static_cast<int>(m), jobs_per_machine[m], job, true);
    }
    void on_member_changed(const Shop& s, int machine, const std::vector<int>& /*jobs*/, int job,
                           bool joined) override {
        const std::int64_t before = load_[machine];
        const std::int64_t after = before + (joined ? s.duration[job] : -s.duration[job]);
        load_[machine] = after;
        total_ += after - before;
        squares_ += after * after - before * before;
    }
    double cost() const override {
        return static_cast<double>(squares_) -
               static_cast<double>(total_) * static_cast<double>(total_) / load_.size();
    }

private:
    std::vector<std::int64_t> load_;
    std::int64_t total_ = 0, squares_ = 0;
};
// [/tutorial:balance-v2]

// ---------------------------------------------------------------------------
// A move of the problem's own: level the loads.
// ---------------------------------------------------------------------------

// Step 8. The built-in change and swap moves pick jobs and machines at
// random; this one takes a job off the most loaded machine and puts it on the
// least loaded one, unless that would bring two conflicting jobs together.
// [tutorial:move]
class LevelLoadMove final : public optimaru::MoveOperator<Shop> {
public:
    const char* name() const override { return "levelLoad"; }

    bool apply(optimaru::OperatorContext<Shop>& ctx, std::mt19937_64& rng,
               std::vector<int>& touched) override {
        const Shop& s = ctx.editor.solution();  // read freely; write only through the editor
        std::vector<std::int64_t> load(s.machine_count, 0);
        for (std::size_t job = 0; job < s.machine.size(); ++job)
            if (s.machine[job] >= 0) load[s.machine[job]] += s.duration[job];
        int heaviest = 0, lightest = 0;
        for (int m = 1; m < s.machine_count; ++m) {
            if (load[m] > load[heaviest]) heaviest = m;
            if (load[m] < load[lightest]) lightest = m;
        }
        if (heaviest == lightest) return false;  // nothing to level: the move mix takes the step

        std::vector<int> candidates;  // the jobs that may go: no conflict on the lightest machine
        for (std::size_t job = 0; job < s.machine.size(); ++job)
            if (s.machine[job] == heaviest && !hasConflictOn(s, static_cast<int>(job), lightest))
                candidates.push_back(static_cast<int>(job));
        if (candidates.empty()) return false;

        job_ = candidates[optimaru::random_index(rng, static_cast<int>(candidates.size()))];
        from_ = heaviest;
        ctx.editor.assign(job_, lightest);  // the editor keeps the score current
        touched.push_back(job_);            // what the move changed (the tabu acceptor reads it)
        return true;
    }

    void undo_last(optimaru::OperatorContext<Shop>& ctx) override {
        ctx.editor.assign(job_, from_);  // exactly what apply() changed, back
    }

private:
    static bool hasConflictOn(const Shop& s, int job, int machine) {
        for (int other : s.conflicts[job])
            if (s.machine[other] == machine) return true;
        return false;
    }
    int job_ = -1;
    int from_ = -1;
};
// [/tutorial:move]

// ---------------------------------------------------------------------------
// Assembling, solving, checking
// ---------------------------------------------------------------------------

enum class Variant { Easy, FastConflict, AllFast };

const char* variantName(Variant v) {
    switch (v) {
        case Variant::Easy:
            return "steps 2+5: cost() and on_unit_changed()";
        case Variant::FastConflict:
            return "step 4: + delta_cost()";
        default:
            return "step 6: + on_member_changed()";
    }
}

optimaru::ConstraintAssembly<Shop> constraints(Variant v) {
    optimaru::ConstraintAssembly<Shop> assembly;
    if (v == Variant::Easy)
        assembly.emplace<ConflictCost>();
    else
        assembly.emplace<FastConflictCost>();
    if (v == Variant::AllFast)
        assembly.emplace<FastLoadBalanceCost>();
    else
        assembly.emplace<LoadBalanceCost>();
    return assembly;
}

struct Run {
    optimaru::Score score;
    std::vector<int> machine;
    double seconds = 0;
};

Run solve(Shop shop, optimaru::ConstraintAssembly<Shop> assembly, std::int64_t steps,
          std::uint64_t seed, bool full_checks, bool with_move, double change_weight = 0.75) {
    // [tutorial:solve]
    optimaru::Settings settings;
    settings.stop.step_limit = steps;
    settings.stop.time_limit = std::chrono::minutes(10);
    settings.run.seed = seed;
    if (full_checks)  // compare every incremental score with a full recompute
        settings.run.score_checks = optimaru::ScoreChecks::Full;
    settings.moves.change_weight = change_weight;  // step 7: the built-in moves' weights
    settings.moves.swap_weight = 1.0 - change_weight;

    optimaru::DecomposedObjective<Shop> objective;
    std::move(assembly).into(objective);

    optimaru::Solver<Shop> solver(settings);
    if (with_move) solver.add_move_operator(std::make_unique<LevelLoadMove>());
    const optimaru::Score score = solver.solve(shop, objective);
    // [/tutorial:solve]
    Run run;
    run.score = score;
    run.machine = shop.machine;
    return run;
}

Run timedSolve(const Shop& shop, Variant v, std::int64_t steps, std::uint64_t seed, bool with_move,
               double change_weight = 0.75) {
    const auto start = std::chrono::steady_clock::now();
    Run run = solve(shop, constraints(v), steps, seed, false, with_move, change_weight);
    run.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return run;
}

int failures = 0;
void check(bool ok, const std::string& what) {
    std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// Step 1: a constraint that exists, changed instead of written. In Python
// these are the knobs of a pick (ConflictCost(weight=5, level="soft")); in C++
// they are the assembly's.
void stepOneKnobs(const Shop& base) {
    std::printf("== step 1: change a constraint that exists ==\n");
    // [tutorial:knobs]
    auto assembly = constraints(Variant::AllFast);
    assembly.soft("conflictCost").weight("conflictCost", 50.0);  // hard -> soft, weight 1 -> 50
    assembly.drop("loadBalanceCost");                            // not wanted in this solve
    // [/tutorial:knobs]
    // On one machine the conflicts cannot be avoided: they now cost soft, 50 a pair.
    Shop one = base;
    one.machine_count = 1;
    const Run run = solve(one, std::move(assembly), 2000, 1, true, false);
    check(run.score.hard == 0 && run.score.soft < 0 &&
                  static_cast<std::int64_t>(run.score.soft) % 50 == 0,
          "conflicts on the soft level at weight 50: " + run.score.str());
}

}  // namespace

int main(int argc, char** argv) {
    const bool measure = argc > 1 && std::strcmp(argv[1], "--measure") == 0;
    const Shop small = makeShop(60, 6, 4, 11);

    stepOneKnobs(small);  // step 1 changes the knobs of the default constraints

    std::printf("== steps 2 to 6: every version is correct ==\n");
    // ScoreChecks::Full recomputes the whole score after every move and throws
    // ScoreMismatchError if the constraint's incremental answer differs.
    for (Variant v : {Variant::Easy, Variant::FastConflict, Variant::AllFast}) {
        bool ok = true;
        try {
            solve(small, constraints(v), 20000, 3, true, true);
        } catch (const std::exception& error) {
            std::printf("    %s\n", error.what());
            ok = false;
        }
        check(ok, std::string(variantName(v)) + ": incremental score == full recompute");
    }

    std::printf("== steps 4 and 6 change the speed, not the search ==\n");
    // Same seed, same step limit: the faster versions compute the same numbers,
    // so the search takes the same path and ends on the same plan.
    const Shop medium = makeShop(300, 15, 6, 12);
    const Run easy = timedSolve(medium, Variant::Easy, 60000, 5, false);
    for (Variant v : {Variant::FastConflict, Variant::AllFast}) {
        const Run fast = timedSolve(medium, v, 60000, 5, false);
        check(fast.score == easy.score && fast.machine == easy.machine,
              std::string(variantName(v)) + ": the same plan as steps 2+5 (" + fast.score.str() +
                      ")");
    }

    std::printf("== step 8: the move keeps the score right ==\n");
    {
        bool ok = true;
        Run with, without;
        try {
            with = solve(small, constraints(Variant::AllFast), 20000, 4, true, true);
            without = solve(small, constraints(Variant::AllFast), 20000, 4, true, false);
        } catch (const std::exception& error) {
            std::printf("    %s\n", error.what());
            ok = false;
        }
        check(ok, "LevelLoadMove under ScoreChecks::Full");
        check(ok && with.machine != without.machine,
              "LevelLoadMove is applied: the same seed ends on another plan");
    }

    if (measure) {
        const Shop large = makeShop(2000, 40, 8, 13);
        const std::int64_t steps = 2000000;
        std::printf("== measure: %lld steps on 2000 jobs, 40 machines, one thread ==\n",
                    static_cast<long long>(steps));
        for (Variant v : {Variant::Easy, Variant::FastConflict, Variant::AllFast}) {
            const Run run = timedSolve(large, v, steps, 1, false);
            std::printf("  %-42s %6.2f M steps/s  %s\n", variantName(v),
                        static_cast<double>(steps) / run.seconds / 1e6, run.score.str().c_str());
        }
        std::printf("== measure: the move mix and the move, 5 seeds x 50000 steps ==\n");
        struct Setup {
            const char* name;
            double change_weight;
            bool with_move;
        };
        for (const Setup& setup : {Setup{"built-in moves (change 0.75, swap 0.25)", 0.75, false},
                                   Setup{"step 7: change 0.25, swap 0.75", 0.25, false},
                                   Setup{"step 8: + LevelLoadMove", 0.75, true}}) {
            std::printf("  %s\n   ", setup.name);
            double seconds = 0;
            for (std::uint64_t seed = 1; seed <= 5; ++seed) {
                const Run run = timedSolve(large, Variant::AllFast, 50000, seed, setup.with_move,
                                           setup.change_weight);
                seconds += run.seconds;
                std::printf(" %s", run.score.str().c_str());
            }
            std::printf("  (%.2f s)\n", seconds);
        }
    }

    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all checks passed\n");
    return 0;
}
