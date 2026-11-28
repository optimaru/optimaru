"""The comparison on the generated ladder (`pickup-delivery-compare`) and its independent scorer."""

import json

import pytest

from pickup_delivery_cpsat import benchmark
from pickup_delivery_cpsat.evaluator import DISTANCE, UNSERVED, VEHICLES, constraint_costs
from pickup_delivery_cpsat.evaluator.constraints import score
from pickup_delivery_cpsat.public_benchmark import synthetic_instance


def test_the_ladder_is_ten_sizes_on_two_instance_seeds() -> None:
    ladder = benchmark.instances()
    assert list(ladder)[:4] == ["r10", "r10-2", "r15", "r15-2"] and len(ladder) == 20
    assert ladder.repeats == {f"r{size}-2" for size in benchmark.SIZES}
    plan = ladder["r40-2"]()
    # `r<size>-2` is instance seed 1, the instance `--synthetic 40 --synthetic-seeds 1` runs.
    assert plan.instance == synthetic_instance(40, 1) and plan.solution is None
    assert benchmark.describe(plan) == "40 requests / 14 vehicles"


class _Stop:
    def __init__(self, stop_id: int) -> None:
        self.stop_id = str(stop_id)


class _Solution:
    def __init__(self, routes: dict) -> None:
        self.routes = routes


def test_the_scorer_counts_left_out_requests_and_refuses_half_a_request() -> None:
    plan = benchmark.instances()["r10"]()
    (pickup, dropoff), *_ = plan.selected
    # One request on a route of its own, the other nine left out.
    plan.solution = _Solution({"V1": [_Stop(pickup.id), _Stop(dropoff.id)], "V2": []})
    costs = constraint_costs(plan)
    assert (costs[UNSERVED], costs[VEHICLES]) == (9, 1) and costs[DISTANCE] > 0
    assert score(costs) == (-9, -costs[DISTANCE]) and score(costs)._fields == ("hard", "soft")
    plan.solution = _Solution({"V1": [_Stop(pickup.id)]})
    with pytest.raises(ValueError, match="without the other stop"):
        constraint_costs(plan)


def test_the_comparison_writes_the_shared_runners_json(capsys) -> None:
    assert benchmark.main(["--instance", "r10", "--seconds", "1", "--solver", "engine", "--json"]) == 0
    (result,) = json.loads(capsys.readouterr().out)
    assert (result["case"], result["instance"], result["size"]) == (
        "pickup-delivery",
        "r10",
        "10 requests / 4 vehicles",
    )
    (engine,) = result["runs"]
    # Every request served; the engine's own driving time is the scorer's distance.
    assert engine["score_names"] == ["hard", "soft"] and engine["score"][0] == 0 and engine["score"][1] < 0
    assert engine["self_report"] == engine["score"] and engine["crosscheck"] == ""
