# Bed allocation

Give every hospital stay a bed for its nights: one patient per bed, in a room that fits the patient's gender, age and equipment, and as close to their specialty and room wishes as possible.

Derived from the Timefold Quickstarts `bed-allocation` example (Apache-2.0), translated and modified; see the repository [NOTICE](../../../NOTICE).

## Usage

```python
from optimaru import bed_allocation as ba
from optimaru.bed_allocation.demo import generate_demo_data

plan = generate_demo_data()                       # models.BedPlanModel
result = ba.solve(plan, time_limit_seconds=5.0, random_seed=42)
print(result.score_hard, result.score_medium, result.score_soft)
```

`generate_demo_data()` has 1 department, 10 rooms, 13 beds and 80 stays over 28 nights. The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one thing per stay: `bed_id`. `None` in a result means the stay got no bed. That is allowed at a cost, so every hard constraint can be met by leaving stays without a bed.

| Field | Meaning |
|---|---|
| department `specialty_to_priority` ({}) | the specialties it offers and their priority, 1 = best |
| department `minimum_age`, `maximum_age` (None) | the ages it takes |
| room `department_id`, `capacity` | where it is, and its size for `patient_preferred_maximum_room_capacity`. How many patients it holds follows from its beds |
| room `gender_limitation` ("ANY_GENDER") | also `"MALE_ONLY"`, `"FEMALE_ONLY"`, or `"SAME_GENDER"`: patients there on the same night share a gender |
| room `equipment` ([]) | names of your choice |
| bed `room_id` | the room it stands in |
| stay `arrival_date`, `departure_date` | both days count: nights = departure - arrival + 1 |
| stay `patient_gender` ("MALE"), `patient_age` | `"MALE"` or `"FEMALE"`; years |
| stay `specialty` ("") | `""` asks for none, and neither specialty constraint charges it |
| stay `patient_required_equipment`, `patient_preferred_equipment` ([]) | what the room must have, and what the patient would like |
| stay `patient_preferred_maximum_room_capacity` (None) | the largest room the patient would like |

Ids are unique among departments, rooms, beds and stays; a repeated or unknown id raises `ValueError`.

## Constraints

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost per bed (0 = no violation) |
|---|---|---|---|---|
| `bed_conflict_cost` | `BedConflictCost` | hard | 1000 | shared nights summed over every pair of stays in the bed |
| `female_in_male_room_cost` | `FemaleInMaleRoomCost` | hard | 50 | nights of its female stays when the room is `MALE_ONLY` |
| `male_in_female_room_cost` | `MaleInFemaleRoomCost` | hard | 50 | nights of its male stays when the room is `FEMALE_ONLY` |
| `department_min_age_cost` | `DepartmentMinAgeCost` | hard | 100 | nights of its stays younger than the department's `minimum_age` |
| `department_max_age_cost` | `DepartmentMaxAgeCost` | hard | 100 | nights of its stays older than the department's `maximum_age` |
| `required_patient_equipment_cost` | `RequiredPatientEquipmentCost` | hard | 50 | per stay whose room misses a required item: nights x required items the room **has** (see below) |
| `unassigned_stays_cost` | `UnassignedStaysCost` | **medium** | 1 | nights of the stays without a bed |
| `preferred_max_room_capacity_cost` | `PreferredMaxRoomCapacityCost` | soft | 8 | nights of its stays whose preferred maximum is below the room capacity |
| `department_specialty_cost` | `DepartmentSpecialtyCost` | soft | 10 | nights of its stays whose specialty the department does not offer |
| `department_specialty_priority_cost` | `DepartmentSpecialtyPriorityCost` | soft | 10 | (priority - 1) x nights of its stays offered at priority > 1 |
| `preferred_patient_equipment_cost` | `PreferredPatientEquipmentCost` | soft | 50 | nights x preferred items the room lacks, over its stays |
| `mixed_gender_room_cost` | `MixedGenderRoomCost` (global) | hard | 1000 | one total: shared nights of every opposite-gender pair in one `SAME_GENDER` room |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | stays the reference plan put in the bed that are now in another bed or without one ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

All are on by default except `disruption_cost`. Any of them can take any of the three levels, and none is a reward.

- **Medium** lies between hard and soft: one medium unit counts as 10^9 soft units. A weight is in units of its level, so `UnassignedStaysCost(level="hard")` costs one hard unit per night and `level="soft"` one soft unit.
- **`required_patient_equipment_cost` counts what the room has, not what it lacks.** A room that misses some of the required items costs nights x the ones present; a room with none of them costs 0. The tests pin this.
- A stay whose specialty the department does not offer pays `department_specialty_cost` only, not the priority cost.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here they shape the cost of each bed (an empty one too), the one total of `mixed_gender_room_cost`, and for `unassigned_stays_cost` all stays without a bed together:

```python
from optimaru.bed_allocation.constraints import UnassignedStaysCost, get_constraints

ba.solve(plan, constraints=[
    *get_constraints(),
    UnassignedStaysCost(exponent=2, offset=10),    # + (unassigned nights beyond 10)^2
])
```

## How it searches

- **Start**: the stays in their order, each on its best bed.
- **Moves**: put a stay in another bed or in none (`moves.change_weight`, 0.75), swap the beds of two stays (`moves.swap_weight`, 0.25), now and then a descent over all beds, ruin and recreate, and a [Kempe chain](../../adding-a-move.md#a-kempe-chain-move).
- **The Kempe chain** (`custom_moves.kempe_chain`, on by default) lets two beds trade the stays that share nights, so neither is booked twice.
- **Nearby stays**: `selection.nearby_probability` (0.4) of the swaps pick a partner among the `selection.nearby_size` (20) stays with the most similar dates.
- **`acceptance.late_acceptance_size`**: 0 is automatic, 8 x the number of stays, between 8,000 and 12,000. The search runs [in stages](../../solving.md#late-acceptance-in-stages).

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)). A stay without a bed has no id to keep, so the start places it again, in a bed or in none.

```python
again = ba.solve(ba.with_initial_solution(plan, result), time_limit_seconds=5.0)
```

`recommend_placements` and `explain_placements` say what putting a stay in each bed, or in none, does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/bed_allocation/cpp/ba/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: a stay's value is a bed index, `bed_count()` = no bed, -1 = undecided), and `kMediumFold` |
| `score/constraint/` | one component per constraint, and in `common.hpp` the counts per night they share; `constraints.hpp` makes the default set from these files |
| `score/calculation/score_calculator.cpp` | the lookups the components read, and the score of a finished plan built from nothing |
| `move/custom/` | one move per file, each with its switch in `custom_moves`; copy `kempe_chain_move.hpp` for a move of your own. The build registers it, and `ba_plugin_test` checks its scores |
| `solver.cpp` | the engine setup; register a ruin of your own on the engine there. `engineConfig.construction.difficulty` orders the stays for the start |

Build and test:

```sh
OPTIMARU_USE_CASES=bed_allocation uv sync && uv run pytest -q tests/bed_allocation
cmake -B build -DOPTIMARU_USE_CASES=bed_allocation && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/bed_allocation/ba_demo 10      # the demo instance, 10 seconds
```

## Benchmark

[`benchmarks/bed-allocation`](../../../benchmarks/bed-allocation/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances, scored by the same evaluator. On 2026-12-27 (30 s per solver, 20 instances) the engine had the better score on 12, CP-SAT on 1, and 7 were ties.
