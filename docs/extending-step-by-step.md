# Extending, step by step

One small program takes a new constraint from the easiest way to write it to the fastest, and then
adds a move: [`examples/extending/tutorial.cpp`](../examples/extending/tutorial.cpp). It needs
only the engine headers, builds in seconds and checks every step it shows:

```sh
cmake -B build -DOPTIMARU_USE_CASES=none && cmake --build build --target extending_tutorial
./build/extending_tutorial             # the checks (ctest runs them too)
./build/extending_tutorial --measure   # and the speed and quality figures below
```

Each step is complete by itself: stop at the first one that does what you need. A constraint that
is only written as a plain function (step 2) is already correct and already only re-costs what a
move touched; steps 4 and 6 make it faster without changing a single result. The contracts behind
the steps are in [Extending a use case](extending.md); [step 9](#9-into-a-use-case-and-python) maps
the toy program onto a use case's files, and every use case has a guide that does the same steps in
its own code (`docs/use-cases/<slug>/extending.md`).

| Step | What you write | What it buys |
| --- | --- | --- |
| [1](#1-change-a-constraint-that-exists) | nothing: knobs on a constraint that exists | another weight, level, shape, or no constraint |
| [2](#2-a-new-constraint-as-one-function) | `UnitConstraint::cost()`, one plain function | a new constraint, correct |
| [3](#3-check-it) | a solve with `ScoreChecks::Full` | proof that the score stays right |
| [4](#4-make-it-cheaper-per-move-delta_cost) | `delta_cost()` | 8.6 times the steps per second here |
| [5](#5-a-constraint-across-units-globalconstraint) | `GlobalConstraint`: `reset()`, `on_unit_changed()`, `cost()` | a constraint that belongs to no single unit |
| [6](#6-make-it-o1-membership-changes) | `MemberChangeGlobalConstraint::on_member_changed()` | O(1) per change |
| [7](#7-reweight-the-built-in-moves) | nothing: the built-in moves' weights | a search better suited to the problem |
| [8](#8-a-move-of-your-own) | a `MoveOperator`: `apply()`, `undo_last()` | a step the built-in moves cannot take |
| [9](#9-into-a-use-case-and-python) | the same code in a use case's files | the constraint and the move in Python |

## The problem

Jobs go on machines. Two jobs in conflict must not share a machine (hard), and the machines'
loads should be even (soft). The engine sees the problem only through `SolutionTraits`: each job is
an entity, each machine a value.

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

The score is kept per **unit**: here one machine, with the jobs on it as its **members**. A move
changes one or two jobs, so only the machines they leave and join are scored again. That is what
makes step 2 enough for a correct constraint.

## 1. Change a constraint that exists

No code. Every constraint takes the same five knobs per solve: `weight`, `level` (hard, medium,
soft), `exponent`, `offset` and `clip`, and can be dropped or picked several times. In Python they
are the arguments of a pick. Only the constraints you pass are scored, so start from the defaults
and replace the one you change:

```python
from optimaru import vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import VehicleCapacityCost, get_constraints

picks = [
    *[spec for spec in get_constraints() if spec.name != "vehicle_capacity_cost"],  # the others as they are
    VehicleCapacityCost(level="soft", weight=50),                                  # hard by default
]
result = vrp.solve_request(request, constraints=picks)
```

In C++ they are the assembly's, as in the program:

<!-- tutorial:knobs -->
```cpp
auto assembly = constraints(Variant::AllFast);
assembly.soft("conflictCost").weight("conflictCost", 50.0);  // hard -> soft, weight 1 -> 50
assembly.drop("loadBalanceCost");                            // not wanted in this solve
```

## 2. A new constraint as one function

Write what one unit costs, from scratch: the conflicting pairs among one machine's jobs. That is
the whole constraint. It does not keep state and does not know about moves; the engine asks it
again for the machines a move touched and keeps every other machine's cost.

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

- The raw cost is `0` for no violation and positive for a penalty; a reward (a quantity to
  maximize) is `<= 0` and sets `reward = true`. A hard cost should be a whole number.
- `cost()` reads only `(solution, unit, members)`. Lookup tables built once per solve go in
  `on_reset(solution)`.
- `kDefaultWeight` and `kDefaultLevel` are the defaults a caller's knobs override (step 1). In a
  use case a new constraint starts at weight `0.0`, off until a caller picks it, so the default
  solves and the published results stay as they were.

The cost of one move is now that of `cost()` on two machines: O(jobs per machine²) here.

## 3. Check it

Solve with `ScoreChecks::Full`. After every move the engine recomputes the whole score from
scratch and throws `ScoreMismatchError` if the incremental one differs. Run it on every version of
a constraint, and on every move you add:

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

In Python the same check is `config.run.full_assert = True`, or `solve(..., full_assert=True)`.

## 4. Make it cheaper per move: `delta_cost()`

On the assignment shape a move makes one job leave a machine and join another. When the cost is a
sum of per-member and per-pair terms, the engine can fold the change into the unit's cached cost
instead of asking `cost()` over the whole unit. `delta_cost()` gives the cost of one job with the
*other* members:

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

The contract is exactness: `cost(members with job) - cost(members without job) == delta_cost(...)`.
A cost with a clamp or a maximum (an overload above a capacity) is not such a sum: keep it at
step 2, or keep the sums it is made of in a global (step 5). On the sequence shape (routes) the
counterpart is the piecewise preview, `piecewise_cost()`; see the
[component contract](extending.md#2-the-component).

The program solves the same instance with the same seed at both steps and checks that they end on
the same plan, move for move: this step changes the speed, not the search.

## 5. A constraint across units: `GlobalConstraint`

The load balance is the sum over machines of `(load - mean load)²`, written
`sum(load²) - total² / machines`. It belongs to no single machine, so it is a global constraint: it
keeps what it needs, is told which unit changed, and returns its total when asked.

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

`reset()` builds everything from the members of every unit; `on_unit_changed()` recounts one unit;
`cost()` is asked at every score. Keep the aggregates integral where you can (counts, sums of
whole numbers), so the total is exact however many changes it has seen.

## 6. Make it O(1): membership changes

On the assignment shape a global can hear each job join or leave instead of whole units. Derive
from `MemberChangeGlobalConstraint` and keep the two sums the cost is made of:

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

Every change must be exactly reversible: a rejected move is undone by the inverse joins and leaves.

## 7. Reweight the built-in moves

Before writing a move, check the ones the engine already has. On the assignment shape they are
change (one entity to another value) and swap (two entities trade values); on the sequence shape,
relocate, swap, 2-opt, Or-opt, 2-opt\* and CROSS-exchange. Their weights are `settings.moves` in
C++ (`MoveMix`) and the `moves` group of `SolverConfig` in Python (`config.moves.swap_weight`
in bin packing, for one). The program's `solve()` above sets them; the measurements below compare
two mixes.

## 8. A move of your own

A move is for a step the built-in ones cannot take. Here: take a job off the most loaded machine
and put it on the least loaded one, unless that brings two conflicting jobs together.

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

- Write only through `ctx.editor` (`assign` here; `insert`, `remove` and `reverse` on routes), so
  the score stays current. Group several writes in `begin_batch()` / `end_batch()`.
- `undo_last()` restores exactly what the last `apply()` changed.
- Draw only from `rng`, through `optimaru/utils/random.hpp`, so a seeded solve repeats.
- A move that only gives entities new values, as this one does, can be an `optimaru::BatchMove`
  instead: it writes `propose()`, the list of changes, and the engine scores, writes and undoes it
  ([Adding a move](extending.md#adding-a-move)).
- Return `false` when there is no move to make, without changing anything. A small move then
  takes the step instead, so a move that is possible only now and then costs no steps. It still
  costs the time `apply()` spends looking: keep that search short.

`solver.add_move_operator(...)` registers it (in `solve()` above). Each of a use case's moves is
an entry of the step's move table, next to the built-in strategies and the small moves, with an
equal part of the use case's share of the steps, so there is no weight to tune for a start (a
second argument gives one: [how a step's move is chosen](how-it-solves.md#6-move-choice)). Check the
move under `ScoreChecks::Full` (the program does) and measure it on and off with the same seeds.

## 9. Into a use case and Python

A use case is the same code in fixed places. For a use case `<uc>` with the C++ namespace `<ns>`:

| In the program | In a use case |
| --- | --- |
| `Shop`, `SolutionTraits<Shop>` | `optimaru/<uc>/cpp/<ns>/model/domain.hpp` |
| `ConflictCost`, `LoadBalanceCost` | one file each: `optimaru/<uc>/cpp/<ns>/score/constraint/<subject>_cost.hpp`, on the use case's base in `score/constraint/common.hpp` |
| `constraints()` | `defaultConstraints()` in `optimaru/<uc>/cpp/<ns>/constraints.hpp`, which is also what Python can pick from |
| the knobs of step 1 | a spec class in a file of its own, `optimaru/<uc>/_constraints/<subject>_cost.py` (`name`, labels, descriptions), and, in `optimaru/<uc>/constraints.py`, its import and its default instance in `_DEFAULTS` |
| `LevelLoadMove` and `add_move_operator` | `optimaru/<uc>/cpp/<ns>/move/custom/`, registered in `registerMoves()` in `solver.cpp`, with a switch in the `custom_moves` group (`optimaru/_config.py`) |
| the checks in `main()` | `tests/<uc>/cpp/<ns>_plugin_test.cpp` and `tests/<uc>/test_constraint_specs.py` |

A constraint on by default also goes into the use case's hand-written default calculators
(`score/calculation/score_calculator.cpp`, `score/calculation/incremental_calculator.cpp`), which `solve()` without picks
uses; its plugin test checks that both agree. Vehicle routing, task assigning, employee
scheduling, knapsack, box sizing, bin packing, assembly line balancing, quadratic assignment,
max-cut, semiconductor scheduling, conference scheduling, tournament scheduling, flight crew
scheduling, maintenance scheduling, sports league scheduling, meeting scheduling, facility
location and bed allocation have no incremental calculator: every solve scores on the
constraint assembly, so a weight above 0 turns the constraint on (those with a full recompute
also add it there, the reference their plugin test compares with). The full list is in
[Extending a use case](extending.md), and `docs/use-cases/<slug>/extending.md` walks through
these steps in one use case's real files, from a Python pick to a constraint that is on by
default ([bed allocation's](use-cases/bed-allocation/extending.md), for one).

## Measured

`./build/extending_tutorial --measure` on an Apple M4 Max, one thread, optimaru 0.12.1. The
instance has 2000 jobs on 40 machines, each job in conflict with about eight others.

Speed, 2 million steps, the same seed (each version ends on the same plan):

| Steps | Million steps per second |
| --- | --- |
| 2 + 5: `cost()` and `on_unit_changed()` | 0.16 |
| 4: + `delta_cost()` | 1.38 |
| 6: + `on_member_changed()` | 1.49 |

Step 4 is the big one: a machine holds about 50 jobs, and `delta_cost()` looks at one job against
them instead of every pair. Step 6 saves the count of one machine's load and a pass over 40 loads
per score: little here, more with many units.

Quality, the soft score after 50,000 steps (higher is better; every plan has 0 hard), seeds 1 to 5:

| Moves | Seeds 1 to 5 | Time, all five |
| --- | --- | --- |
| built-in (change 0.75, swap 0.25) | -7.58, -5.10, -7.52, -6.28, -5.56 | 0.22 s |
| 7: change 0.25, swap 0.75 | -5.66, -3.74, -6.72, -3.30, -6.08 | 0.28 s |
| 8: + `LevelLoadMove` | -0.26, -0.30, -0.28, -0.44, -0.30 | 0.31 s |

The move costs more per step (it counts every machine's load) and still wins by far at the same
number of steps, because it goes straight at what the soft score measures.
