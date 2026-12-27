# Semiconductor fab scheduling

Schedule the lots of a wafer fab: pick a machine and a start time for every step of every lot, so that lots finish on time and early while setups, batches, transport, waiting limits and maintenance are respected. A lot may visit the same machines several times. It is a flexible job shop (Brucker and Schlie 1990) with the features of a fab added.

## Usage

```python
from optimaru import semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.models import (
    LotModel, MachineModel, MachineOptionModel, OperationModel, SemiconductorScheduleModel,
)

machines = [MachineModel(id="LITHO1", group="LITHO"), MachineModel(id="ETCH1", group="ETCH")]
lots = [
    LotModel(id=f"L{n}", product="P1", due_time=12, operations=[
        OperationModel(id="S1", family="PHOTO", eligible_machines=[MachineOptionModel(machine_id="LITHO1", duration=3)]),
        OperationModel(id="S2", family="OXIDE", eligible_machines=[MachineOptionModel(machine_id="ETCH1", duration=4)]),
    ])
    for n in (1, 2)
]
result = fab.solve(SemiconductorScheduleModel(machines=machines, lots=lots), time_limit_seconds=1.0, random_seed=42)
print(result.score_hard, result.score_soft, result.makespan)
for a in result.assignments:
    print(a.lot_id, a.operation_id, a.machine_id, a.start, a.end)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../README.md#one-way-to-solve). [python.md](python.md) has the rest of the Python API.

## Model

For every operation (one step of one lot) the solver decides two things: the machine, and its place in the order of work. A **decoder** then builds the schedule: it takes the operations in that order and gives each the earliest start that fits. The answer is `assignments`: `lot_id`, `operation_id`, `machine_id`, `start`, `end`, and `batch_id` on batch machines.

Times are whole numbers in one unit of your choice, 0 or more.

| Field | Meaning |
|---|---|
| machine `id`, `group` | its equipment group; setups and transport are given per group |
| machine `batch_capacity` (1) | how many lots of one family it runs at once |
| machine `minimum_batch_size` (1) | the batch size you prefer at least |
| machine and resource `unavailable` ([]) | downtime windows, `start` and `end` |
| `auxiliary_resources` ([]) | operators, reticles, fixtures: `id`, `capacity` (1), `unavailable` |
| `setup_times` ([]) | `duration` on machines of `machine_group` when `to_family` follows `from_family`; none given = 0 |
| `transport_times` ([]) | `duration` between two steps, from `from_group` to `to_group`; none given = 0 |
| lot `release_time` (0), `due_time` | the earliest start of its first step, and when it should be done |
| lot `priority` (1) | a higher number makes lateness cost more, and goes first when the order is a tie |
| lot `max_cycle_time` (none) | the longest time from release to completion |
| lot `product` | a label; the solver does not read it |
| lot `operations` | the route, in order. A route may return to a machine |
| operation `family` | its recipe, for batches and setups |
| operation `eligible_machines` | `machine_id`, `duration` and `preference_cost` (0) per machine |
| operation `required_resources` ([]) | resources held while it runs. An id listed twice uses two units |
| operation `min_queue_time` (0), `max_queue_time` (none) | the shortest and longest wait before the next step |
| `pinned_assignments` ([]) | operations already fixed to a machine, start and end |

A solved model also has `makespan`, `total_weighted_tardiness` and `total_cycle_time`. These raise `ValueError`:

- a repeated or unknown id, or an operation assigned or pinned twice;
- on a batch machine, two operations of one family with different durations;
- a pin on a machine the operation cannot use, or with another duration;
- a time, priority or cost beyond 2^62. One that grows past int64 later raises `OverflowError`.

A solve that fails leaves the schedule as it was.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (0 = no violation) |
|---|---|---|---|---|
| `machine_eligibility_cost` | `MachineEligibilityCost` | hard | 1 | operations without an assignment, on a machine no option names, or with the wrong duration (the LAST option of a repeated machine is read) |
| `lot_route_precedence_cost` | `LotRoutePrecedenceCost` | hard | 1 | first step before release + each step starting before the previous ends (time) |
| `machine_capacity_cost` | `MachineCapacityCost` | hard | 1 | overload area above 1 on machines without batches (lot-time) |
| `batch_capacity_cost` | `BatchCapacityCost` | hard | 1 | overload area above the batch capacity on batch machines |
| `batch_family_conflict_cost` | `BatchFamilyConflictCost` | hard | 1 | overlap time of different families on a batch machine |
| `missing_setup_time_cost` | `MissingSetupTimeCost` | hard | 1 | missing setup between consecutive runs (same-family batch pairs skipped) |
| `machine_unavailability_cost` | `MachineUnavailabilityCost` | hard | 1 | processing time inside machine downtime windows |
| `max_queue_time_cost` | `MaxQueueTimeCost` | hard | 1 | waiting beyond a step's `max_queue_time` |
| `min_queue_time_cost` | `MinQueueTimeCost` | hard | 1 | hold time short of a step's `min_queue_time` (an overlap counts with min 0) |
| `missing_transport_time_cost` | `MissingTransportTimeCost` | hard | 1 | transport time between groups that does not fit the wait (an overlap counts without an entry) |
| `auxiliary_resource_capacity_cost` | `AuxiliaryResourceCapacityCost` | hard | 1 | overload area above a resource's capacity (a resource listed twice is used twice) |
| `auxiliary_resource_unavailability_cost` | `AuxiliaryResourceUnavailabilityCost` | hard | 1 | resource use inside its unavailable windows |
| `pinned_assignments_cost` | `PinnedAssignmentsCost` | hard | 1 | pins whose operation is missing or moved (machine, start or end) |
| `max_cycle_time_cost` | `MaxCycleTimeCost` | hard | 1 | completion - release beyond `max_cycle_time` |
| `machine_preference_cost` | `MachinePreferenceCost` | soft | 1 | preference cost of the chosen options |
| `min_batch_size_cost` | `MinBatchSizeCost` | soft | 1 | lots missing below `minimum_batch_size` per (family, batch id or start) run |
| `machine_load_imbalance_cost` | `MachineLoadImbalanceCost` | soft | 1 | max - min load per equipment group with 2+ machines |
| `weighted_tardiness_cost` | `WeightedTardinessCost` | soft | **10** | priority x lateness of completed lots (= `total_weighted_tardiness`) |
| `cycle_time_cost` | `CycleTimeCost` | soft | 1 | completion - release of completed lots (= `total_cycle_time`) |
| `makespan_cost` | `MakespanCost` | soft | 1 | latest completion among the lots' last steps (= `makespan`) |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | operations that now have another machine or another place in the order than in the reference plan ([Replanning](../README.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Any of them can be hard or soft, and none is a reward. There is no medium level.

- Every one of the 20 is global: it has one total for the schedule. `fab.constraint_items(problem)` lists what is behind each total, per lot, machine, window and so on.
- An overlap of two steps of a lot is charged three times on purpose: by the route, the minimum queue time and the transport time constraint.
- The decoder keeps release times, downtime, capacities, batch families, setups, transport, minimum waits and pins whatever `constraints=` says. `max_queue_time`, `max_cycle_time` and `minimum_batch_size` act only through their constraint.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../README.md#constraints-names-and-knobs). Here they shape the one total of a constraint, not each lot:

```python
from optimaru.semiconductor_scheduling.constraints import MakespanCost, get_constraints

result = fab.solve(result, time_limit_seconds=1.0, constraints=[
    *get_constraints(),
    MakespanCost(weight=100, offset=480),        # + 100 x (every unit of time beyond 480)
])
```

## How it searches

- **Start**: every operation on its default machine, in the order of the lots and their routes.
- **Moves**: change one operation (`moves.change_weight`, 1.0), and swap the places of two operations of different lots (`custom_moves.priority_swap`, on; `custom_moves.share`, 0.45, sets how often).
- **`selection.machine_move_probability`** (0.55): how often a change picks another machine. Otherwise it moves the operation up to 8 places in the order.
- **`acceptance.rule`**: `SIMULATED_ANNEALING` here, not late acceptance. It starts at 1% of the start's soft score (`acceptance.simulated_annealing_temperature_fraction`, 0.01) and cools down over the time or step limit. [Choosing the acceptance rule](../README.md#choosing-the-acceptance-rule) has the others.
- **`perturbation.enabled`** (off): ruin and recreate is slow here, because every value it tries is one decode.

A solve with a seed and a step limit repeats only while the step limit, not the clock, sets the temperature. Give it a generous time limit.

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../README.md#starting-from-an-existing-solution)). Assignments are matched by lot and operation. An unknown id, a machine the operation cannot use or a wrong duration raises `ValueError`.

```python
warm = fab.solve(fab.with_initial_solution(result, result), time_limit_seconds=1.0)
```

- **A complete solution** is scored as you give it, and comes back unchanged unless the search finds a better one. The search itself works on decoded schedules, so it may not stay near yours.
- **A partial solution** keeps its machines and order, but its start times are computed again. Operations it leaves out come last, on their default machine.

`recommend_placements` and `explain_placements` raise `NotImplementedError` here: the solver decides an order, not places.

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/semiconductor_scheduling/cpp/fab/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: one number per operation, `rank * K + slot`, for its place in the order and its machine; `K` is the most options any operation has) |
| `model/decoder.hpp` | the decoder. `reference_semiconductor_scheduling.py` in the tests has the same one in Python, and tests compare the two |
| `score/constraint/` | one component per constraint, each with its formula; `constraints.hpp` assembles the default set |
| `score/calculation/evaluator.cpp` | the view all constraints read: it decodes again from the first changed step and scores again only what moved |
| `score/calculation/score_calculator.cpp` | the full recompute, the reference the components are checked against |
| `move/custom/priority_swap.hpp` | `PrioritySwapMove`, an example of a move |
| `solver.cpp` | the engine setup; `beginSearch()` is the start, and `registerMoves()` the place for a move of your own |

Build and test:

```sh
OPTIMARU_USE_CASES=semiconductor_scheduling uv sync && uv run pytest -q tests/semiconductor_scheduling
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPTIMARU_USE_CASES=semiconductor_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
```

## Benchmark

[`benchmarks/semiconductor-scheduling`](../../../benchmarks/semiconductor-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 11, CP-SAT on 5, and 4 were ties.
