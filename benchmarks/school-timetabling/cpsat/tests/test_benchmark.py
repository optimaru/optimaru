"""The instance generator of the comparison and the JSON it writes for the published table."""

import json

import pytest

from school_timetabling_cpsat import benchmark, gen_canonical
from school_timetabling_cpsat.model import TimetableProblem


def test_a_size_is_a_preset_or_a_class_count() -> None:
    assert [gen_canonical.class_count(size) for size in ("S", "M", "L", "9", "60")] == [6, 12, 24, 9, 60]
    for size in ("XL", "0", "10", "-3", "4.5"):
        with pytest.raises(ValueError):
            gen_canonical.class_count(size)
    # A preset is the school of its class count.
    assert gen_canonical.generate("S") == gen_canonical.generate("6")


def test_the_ladder_is_twenty_schools() -> None:
    sizes = gen_canonical.expand_sizes("ladder")
    assert len(sizes) == 20 and sizes[:2] == ["3", "6"] and sizes[-1] == "60"
    # The comparison's instances are these schools (`canonical_<classes>`).
    assert gen_canonical.LADDER == tuple(range(3, 61, 3))
    assert gen_canonical.expand_sizes("s, 9,LADDER")[:3] == ["S", "9", "3"]
    with pytest.raises(ValueError, match="unknown size 'XL'"):
        gen_canonical.expand_sizes("S,XL")


@pytest.mark.parametrize("classes", gen_canonical.LADDER)
def test_every_school_of_the_ladder_is_a_valid_problem(classes: int) -> None:
    # generate() checks the loads itself: every class fills its week, no teacher is over the cap.
    problem = gen_canonical.generate(str(classes))
    assert len(problem["class_groups"]) == classes
    assert len(problem["teachers"]) >= classes  # one homeroom teacher per class
    TimetableProblem.model_validate(problem)


def test_the_comparison_runs_the_ladder() -> None:
    names = list(benchmark.instances())
    assert names == [f"canonical_{classes}" for classes in gen_canonical.LADDER]
    school = benchmark.instances()["canonical_6"]()
    # The S preset is the 6-class rung.
    assert school.problem == gen_canonical.generate("S") and school.timetable is None
    assert benchmark.describe(school) == "6 classes / 15 teachers / 72 courses"


def test_the_comparison_writes_the_shared_runners_json(capsys) -> None:
    argv = ["--instance", "canonical_3", "--seconds", "2", "--workers", "2", "--json"]
    assert benchmark.main(argv) == 0

    (result,) = json.loads(capsys.readouterr().out)
    assert (result["case"], result["instance"]) == ("school-timetabling", "canonical_3")
    assert result["size"] == "3 classes / 11 teachers / 39 courses"
    assert (result["budget"], result["seed"], result["workers"]) == (2.0, 1, 2)
    engine, cpsat = result["runs"]
    assert (engine["solver"], cpsat["solver"]) == ("engine", "cp-sat")
    # The engine places every lesson of the smallest school at once, and validate.py agrees
    # with the score it reports itself.
    assert engine["score_names"] == ["hard", "soft"] and engine["score"][0] == 0 and engine["score"][1] <= 0
    assert engine["self_report"] == engine["score"] and engine["crosscheck"] == ""
    # A CP-SAT run without a timetable has no score, and says why.
    assert (cpsat["score"] is None) == (cpsat["status"] not in ("OPTIMAL", "FEASIBLE"))


def test_the_validator_counts_hard_violations_and_weighs_the_soft_ones() -> None:
    from school_timetabling_cpsat.validator import HARD, constraint_costs
    from school_timetabling_cpsat.validator.constraints import score

    school = benchmark.instances()["canonical_3"]()
    # Nothing placed: every lesson is missing, which validate.py reports as hard violations.
    school.timetable = {"status": "FEASIBLE", "lessons": []}
    costs = constraint_costs(school)
    assert costs[HARD] > 0
    assert score(costs).hard == -costs[HARD]
    weighed = score({HARD: 0, "teacher_gap_cost": 2, "class_gap_cost": 1})
    assert weighed == (0, -(2 * 20 + 10)) and weighed._fields == ("hard", "soft")


def test_partial_timetabling_writes_its_table(tmp_path) -> None:
    from school_timetabling_cpsat import partial_compare

    argv = ["--sizes", "3", "--seconds", "1", "--workers", "2", "--out-dir", str(tmp_path)]
    assert partial_compare.main(argv) == 0
    table = (tmp_path / "RESULTS_track3.md").read_text()
    assert "| partial_3 | cpsat |" in table and "| partial_3 | engine |" in table
