# Extending, step by step

For anyone adding a constraint or a move to optimaru in C++. One small program,
[`examples/extending/tutorial.cpp`](../examples/extending/tutorial.cpp), takes a constraint from the easiest way to
write it to the fastest, and then adds a move:

```sh
cmake -B build -DOPTIMARU_USE_CASES=none && cmake --build build --target extending_tutorial
./build/extending_tutorial             # checks every step
./build/extending_tutorial --measure   # and prints the figures below
```

Stop at the first step that does what you need. Step 2 is already correct; steps 4 and 6 only make it faster.

| Step | You write | You get |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | nothing | another weight, level or shape |
| [2](#2-a-new-constraint-as-one-function) | `UnitConstraint::cost()`, one plain function | a new constraint, correct |
| [3](#3-check-it) | a solve with `ScoreChecks::Full` | proof that the score stays right |
| [4](#4-make-it-cheaper-per-move-delta_cost) | `delta_cost()` | about 13 times the steps per second here |
| [5](#5-a-constraint-across-units-globalconstraint) | `GlobalConstraint`: `reset()`, `on_unit_changed()`, `cost()` | a constraint over all units |
| [6](#6-make-it-o1-membership-changes) | `MemberChangeGlobalConstraint::on_member_changed()` | O(1) per change |
| [7](#7-reweight-the-built-in-moves) | nothing | a search that suits the problem better |
| [8](#8-a-move-of-your-own) | a `MoveOperator`: `apply()`, `undo_last()` | a step the built-in moves cannot take |
| [9](#9-into-a-use-case-and-python) | the same code in a use case's files | the constraint and the move in Python |

The full contracts are in [Extending a use case](extending.md).

## The problem

Jobs go on machines. Two jobs in conflict must not share a machine (hard), and the machines' loads should be even
(soft). `SolutionTraits` shows this to the engine: each job is an entity, each machine a value.

<!-- tutorial:problem -->
```cpp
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
```

The score is kept per **unit**, here one machine; its jobs are the **members**. After a move only the machines that
changed are scored again.

## 1. Change a constraint that exists

Every constraint takes the same knobs per solve: `weight`, `level` (hard, medium, soft), `exponent`, `offset` and
`clip`. In Python they are the arguments of a pick. Only the constraints you pass are scored, so start from the
defaults and replace the one you change:

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import VehicleCapacityCost, get_constraints

picks = [
    *[spec for spec in get_constraints() if spec.name != "vehicle_capacity_cost"],  # the others as they are
    VehicleCapacityCost(level="soft", weight=50),                                  # hard by default
]
result = vrp.solve_request(request, constraints=picks)
```

In C++ they are set on the assembly:

<!-- tutorial:knobs -->
```cpp
auto assembly = constraints(Variant::AllFast);
assembly.soft("conflictCost").weight("conflictCost", 50.0);  // hard -> soft, weight 1 -> 50
assembly.drop("loadBalanceCost");                            // not wanted in this solve
```

## 2. A new constraint as one function

Write what one unit costs, from scratch: here, the conflicting pairs among one machine's jobs.

<!-- tutorial:conflict-v1 -->
```cpp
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
```

- Return `0` for no violation and a positive number for a penalty. A hard cost should be a whole number.
- A reward returns `0` or less, sets `reward = true` in its constructor and cannot be hard.
- `cost()` reads only its arguments. Build lookup tables once per solve in `on_reset(solution)`.
- In a use case, give a new constraint the default weight `0.0`: it stays off until a caller picks it.

## 3. Check it

With `ScoreChecks::Full` the engine recomputes the whole score after every move and throws `ScoreMismatchError` if
the incremental one differs. Use it on a small problem, since it is slow, for every version of a constraint and every
move.

<!-- tutorial:solve -->
```cpp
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
```

In Python: `config.run.full_assert = True`, or `solve(..., full_assert=True)`.

## 4. Make it cheaper per move: `delta_cost()`

This is for solutions that give entities values. When the cost is a sum over members and pairs of members, say what
one job adds next to the *other* members, and the engine no longer calls `cost()` on the whole unit:

<!-- tutorial:conflict-v2 -->
```cpp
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
```

It must be exact: `cost(members with job) - cost(members without job) == delta_cost(...)`. A cost with a clamp or a
maximum, such as an overload above a capacity, is no such sum: keep it at step 2, or keep its sums in a global
(step 5). On lists (routes) the counterpart is `piecewise_cost()`, in the
[component contract](extending.md#2-the-component).

## 5. A constraint across units: `GlobalConstraint`

The load balance is the sum over machines of `(load - mean load)²`, which equals
`sum(load²) - total² / machines`. It belongs to no single machine, so the constraint keeps the loads itself:

<!-- tutorial:balance-v1 -->
```cpp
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
```

`reset()` builds everything, `on_unit_changed()` recounts one unit, and `cost()` is called at every score. Keep the
sums in integers where you can: they then stay exact after any number of changes.

## 6. Make it O(1): membership changes

Where entities take values, a global can hear each job join or leave instead. Keep the two sums the cost is made of:

<!-- tutorial:balance-v2 -->
```cpp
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
```

Every change must be exactly reversible: a rejected move is undone by the opposite joins and leaves.

## 7. Reweight the built-in moves

Try other weights before you write a move. The engine has change and swap for values, and relocate, swap, 2-opt,
Or-opt, 2-opt\* and CROSS-exchange for lists. The weights are `settings.moves` in C++ (as in `solve()` above)
and `config.moves` in Python, `config.moves.swap_weight` in bin packing for example.

## 8. A move of your own

A move is for a step the built-in ones cannot take. This one takes a job off the most loaded machine and puts it on
the least loaded one, unless that brings two conflicting jobs together:

<!-- tutorial:move -->
```cpp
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
```

- Write only through `ctx.editor`: `assign` here, `insert`, `remove` and `reverse` on lists. Put several writes
  between `begin_batch()` and `end_batch()`.
- `undo_last()` restores exactly what the last `apply()` changed.
- Draw only from `rng`, with the functions of `optimaru/utils/random.hpp`, so a solve with a seed repeats.
- Return `false`, with nothing changed, when there is no move to make: a small move then takes the step. Keep the
  search for a move short.

A move that only gives entities new values, as this one does, is shorter as an `optimaru::BatchMove`: you list the
changes in `propose()` and the engine writes and undoes them ([Adding a move](extending.md#adding-a-move)).

`solver.add_move_operator(...)` registers the move (in `solve()` above). All registered moves get an equal part of
their share of the steps unless you pass a weight as the second argument
([how a move is chosen](how-it-solves.md#6-move-choice)). Check it under `ScoreChecks::Full`, then measure with and
without it on the same seeds.

## 9. Into a use case and Python

The same code, in fixed places, for a use case `<uc>` with the C++ namespace `<ns>`:

| In the program | In a use case |
| --- | --- |
| `Shop`, `SolutionTraits<Shop>` | `optimaru/<uc>/cpp/<ns>/model/domain.hpp` |
| `ConflictCost`, `LoadBalanceCost` | one file each, `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp`, on the base in `common.hpp` there |
| `constraints()` | `defaultConstraints()` in `optimaru/<uc>/cpp/<ns>/constraints.hpp`: what Python can pick from |
| the knobs of step 1 | a spec class, `optimaru/<uc>/_constraints/<subject>_cost.py`; its import and default instance (`_DEFAULTS`) in `optimaru/<uc>/constraints.py` |
| `LevelLoadMove`, `add_move_operator` | `optimaru/<uc>/cpp/<ns>/move/custom/`, registered in `solver.cpp`, with a switch in the `custom_moves` group (`optimaru/_config.py`) |
| the checks in `main()` | `tests/<uc>/cpp/<ns>_plugin_test.cpp` and `tests/<uc>/test_constraint_specs.py` |

A constraint with a default weight above 0 is on by default. It must then also go into the use case's full recompute,
`score/calculation/score_calculator.cpp`, which the plugin test compares the assembly with.

Every use case has these steps in its own code in `docs/use-cases/<slug>/extending.md`
([bed allocation](use-cases/bed-allocation/extending.md), for one).

## Measured

optimaru 0.22.0 on 26 December 2026, on an Apple M4 Max that was also doing other work, one thread. The instance has
2000 jobs on 40 machines, each job in conflict with about eight others.

Speed over 2 million steps with the same seed. All three end on the same plan.

| Steps | Million steps per second |
| --- | --- |
| 2 + 5: `cost()` and `on_unit_changed()` | 0.17 |
| 4: + `delta_cost()` | 2.26 |
| 6: + `on_member_changed()` | 2.50 |

A machine holds about 50 jobs. `delta_cost()` looks at one job against them, `cost()` at every pair. Step 6 gains more
with many units.

Quality: the soft score after 50,000 steps (higher is better; every plan has 0 hard).

| Moves | Seeds 1 to 5 | Time, all five |
| --- | --- | --- |
| built-in (change 0.75, swap 0.25) | -5.84, -7.16, -7.72, -4.94, -5.54 | 0.16 s |
| 7: change 0.25, swap 0.75 | -5.12, -4.80, -5.22, -7.02, -5.20 | 0.19 s |
| 8: + `LevelLoadMove` | -0.62, -0.38, -0.52, -1.00, -0.60 | 0.38 s |

The move takes more than twice the time, since it counts every machine's load, and still wins by far at the same number
of steps.
