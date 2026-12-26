# optimaru.container_loading (Python)

How to call the container loading solver from Python. The model, its fields and the constraints are in the [guide](README.md); what is the same in every use case is in [Use cases](../README.md).

## Solve a model

```python
from optimaru import container_loading as cl
from optimaru.container_loading.models import ContainerLoadingProblemModel

model = ContainerLoadingProblemModel.model_validate(data)    # data: the problem as JSON
solved = cl.solve(model, time_limit_seconds=5.0, random_seed=42)
print(solved.score_hard, solved.containers_used, solved.unplaced_items)
for item in solved.items:
    print(item.id, item.container, item.x, item.y, item.z)
```

- `solve` returns a new model with the [outputs](README.md#the-json-model) filled in; yours is not changed.
- **hard** = minus everything that breaks a rule: unplaced items, weight and stacking limits, unloading order, stop zones, balance limits, segregation, axle loads and group rules. 0 means every rule holds.
- **soft** = `-(cost of the containers in use + priorities of the optional items left out + containers a group is in beyond its first)`.

## Choose and weigh constraints

```python
from optimaru.container_loading.constraints import UsedLengthCost, get_constraints, score

cl.constraint_info()      # every constraint with its default level and weight
picks = [UsedLengthCost(weight=0.001) if spec.name == "used_length_cost" else spec for spec in get_constraints()]
solved = cl.solve(model, time_limit_seconds=1.0, constraints=picks)

core = solved.to_core()
raw = cl.constraint_costs(core)      # raw costs per container; the three global constraints: [total]
score(raw), score(raw, picks)        # the score of those costs, without solving
```

- [Constraints: names and knobs](../README.md#constraints-names-and-knobs) explains the knobs and the fields of `constraint_costs`.
- `stacking_rule_cost`, `balance_limit_cost`, `segregation_cost`, `axle_load_cost`, `optional_item_cost` and `shipping_cost` look only at the containers they concern. Their entries list those as `units`, and `clip=False` shifts only them.

## Cartons by their freight

Give the problem `rate_tables`, each carton type a `dim_divisor` and its own weight as `tare_weight`, and pick `ShippingCost` with a weight:

```python
from optimaru import container_loading as cl
from optimaru.container_loading.constraints import ShippingCost, get_constraints

model = cl.models.ContainerLoadingProblemModel.model_validate({
    "containers": [
        {"id": "small", "length": 300, "width": 200, "height": 200, "cost": 400, "max_weight": 19_800,
         "tare_weight": 200, "dim_divisor": 6000, "quantity": None},
        {"id": "large", "length": 600, "width": 400, "height": 400, "cost": 100, "max_weight": 19_500,
         "tare_weight": 500, "dim_divisor": 6000, "quantity": None},
    ],
    "items": [{"id": "book", "length": 250, "width": 180, "height": 100, "weight": 1_800}],
    "rate_tables": [{"breaks": [{"max_weight": 2_000, "price": 3_000}, {"max_weight": 5_000, "price": 4_000},
                                {"max_weight": 20_000, "price": 9_000}]}],
})
picks = [ShippingCost(weight=1) if c.name == "shipping_cost" else c for c in get_constraints()]
solved = cl.solve(model, time_limit_seconds=1.0, constraints=picks)
(carton,) = solved.containers[0].instances   # the small carton: 400 + 3,000 to ship
print(carton.id, carton.billed_weight, carton.shipping_cost, solved.shipping_cost)
# small#1 2000 3000.0 3000.0
```

The book bills 2,000 in the small carton and 16,000 in the large one, so the small one wins although it costs more. Each `max_weight` keeps the carton within the table's last break (20,000).

## Solver settings

`cl.SolverConfig` holds every setting of the engine; [`_core.pyi`](../../../optimaru/container_loading/_core.pyi) lists them, and [Search](README.md#search) says what this use case's own do. Pass it as `config=`:

```python
config = cl.SolverConfig()
config.stop.step_limit = 50_000         # repeatable with a seed; 0 = no step limit
config.run.random_seed = 42
solved = cl.solve(model, config=config)
```

The default time limit is 30 seconds. It also ends a solve that has a step limit. `time_limit_seconds=0` returns the start, or the solution you started from.

## The engine object

`model.to_core()` gives the compiled problem, which `solve` solves in place. You can also build it directly:

```python
from optimaru import container_loading as cl

problem = cl.ContainerLoadingProblem(
    containers=[cl.Container("van", 3000, 1700, 1800, max_weight=1_200_000)],
    items=[
        cl.Item("stop-2-pallet", 1200, 800, 900, weight=250_000, rotations=cl.Rotation.UPRIGHT, unload_order=2),
        cl.Item("stop-1-glass", 600, 400, 300, weight=8_000, rotations=cl.Rotation.UPRIGHT,
                max_load_on_top=0, unload_order=1),
        cl.Item("stop-1-carton", 600, 400, 400, weight=15_000, unload_order=1),
    ],
)
cl.solve(problem, time_limit_seconds=1.0, random_seed=0)   # in-place solve
print(problem.score)                                       # 0hard/-1soft
for item in problem.items:
    print(item.id, item.sequence, (item.x, item.y, item.z))
print(problem.loading(), problem.containers[0].used_length, problem.containers[0].fill_ratio)
```

- `problem.loading()` is the decision: one list of item indices per container. Write it with `problem.set_loading([...])`. `problem.items[i]` and `problem.containers[i]` are copies.
- A solve keeps the lists the problem comes with, and places only the items in no list.
- `cl.calculate_score(problem)` places and scores the lists; `cl.update_placements(problem)` only places them. Both, and every solve, write the positions and the containers' outputs.
- After `solve(problem, constraints=...)` the problem keeps those weights for the decoder. A copy from the JSON model starts from the defaults again ([why it matters](README.md#how-boxes-are-placed)).
- `ContainerLoadingProblemModel.from_core(problem)` converts back. After you solved `model.to_core()` yourself, `models.solved_model(model, core)` builds the solved model, with the `instances` of a type with a [quantity](README.md#container-types-with-a-quantity).

## JSON in, JSON out

```python
from optimaru.container_loading import solve_request
from optimaru.container_loading.models import ContainerLoadingRequest

request = ContainerLoadingRequest.model_validate_json(text)  # or ContainerLoadingRequest(model_input=model, time_limit_seconds=5.0)
solved = solve_request(request)
```

[One way to solve](../README.md#one-way-to-solve) lists the fields of a request. With an API key set, only models are solved on the API: [Solving on the optimaru API](../README.md#solving-on-the-optimaru-api).

## Replanning

Pick `DisruptionCost` with the earlier plan to change as little of it as possible ([how it counts](../README.md#replanning-with-minimal-disruption)):

```python
from optimaru.container_loading import disruption
from optimaru.container_loading.constraints import DisruptionCost, get_constraints

picks = [*get_constraints(), DisruptionCost(reference=solved, weight=1)]
again = cl.solve(changed_model, constraints=picks)
disruption(again, solved)       # DisruptionReport(changed=..., by_unit={...}, reordered=...)
```

## Parameters and their costs

A model that sets a field without the cost it acts through is refused with `ValueError`: see the [guide](README.md#parameters-and-their-costs). `models.parameter_uses(model)` lists what a model sets.
