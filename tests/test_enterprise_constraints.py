"""The Enterprise constraints: declared here, checked here, sent to the API, never scored here.

`EnterpriseConstraint` (optimaru/_constraint.py) is the spec of a constraint that only the
optimaru Enterprise edition scores. A use case's `constraints` module lists its ready-made
instances in `enterprise_constraints()`. Every local path that scores a pick (a solve,
`constraint_costs()`, `score()`) raises `optimaru.EnterpriseOnlyError` for one, and the API
path sends it like any other pick.
"""

import dataclasses
import importlib
import json

import pytest

import optimaru
from optimaru import _api
from optimaru._constraint import EnterpriseConstraint, EnterpriseOnlyError

from ._api_server import ApiStandIn
from ._build import use_case_module
from ._problems import small_problem
from .test_api import KEY, request_of
from .test_constraints_contract import COSTS_OFF_THE_CORE_ONLY, _solved

#: The use cases that declare Enterprise constraints.
WITH_ENTERPRISE = [
    name
    for name in optimaru.__all__
    if hasattr(importlib.import_module(f"optimaru.{name}.constraints"), "enterprise_constraints")
]

#: Every (use case, ready-made Enterprise instance).
EVERY_SPEC = [
    pytest.param(use_case, spec, id=f"{use_case}.{spec.name}")
    for use_case in WITH_ENTERPRISE
    for spec in importlib.import_module(f"optimaru.{use_case}.constraints").enterprise_constraints()
]


def _constraints(use_case):
    return importlib.import_module(f"optimaru.{use_case}.constraints")


def test_the_product_use_cases_have_enterprise_constraints():
    assert set(WITH_ENTERPRISE) >= {
        "employee_scheduling",
        "order_picking",
        "pickup_delivery",
        "school_timetabling",
        "task_assigning",
        "vehicle_routing",
    }


def test_the_error_is_a_value_error_and_reachable_from_the_package():
    assert optimaru.EnterpriseOnlyError is EnterpriseOnlyError
    assert issubclass(EnterpriseOnlyError, ValueError)


@pytest.mark.parametrize("use_case", WITH_ENTERPRISE)
def test_enterprise_constraints_are_outside_the_catalog_and_the_defaults(use_case):
    module = use_case_module(use_case)
    constraints = _constraints(use_case)
    specs = constraints.enterprise_constraints()
    names = [spec.name for spec in specs]
    assert specs and len(set(names)) == len(names)
    catalog = {row.name for row in module.constraint_info()}
    assert not catalog & set(names)
    assert not {spec.name for spec in constraints.get_constraints()} & set(names)
    for spec in specs:
        assert isinstance(spec, EnterpriseConstraint) and spec.edition == "enterprise"
        assert getattr(constraints, spec.name) is spec  # the server finds it by name in the module
        assert type(spec).__name__ in constraints.__all__ and spec.name in constraints.__all__
        assert spec.default_level in ("hard", "medium", "soft")


@pytest.mark.parametrize(("use_case", "spec"), EVERY_SPEC)
def test_every_enterprise_spec_has_labels_and_descriptions_in_both_languages(use_case, spec):
    for attribute in ("label_en", "label_ko", "description_en", "description_ko"):
        assert getattr(type(spec), attribute).strip(), f"{type(spec).__name__}.{attribute} is empty"
    for parameter in type(spec).kinds:
        assert parameter in spec.params(), f"{type(spec).__name__}.kinds names no field {parameter!r}"


@pytest.mark.parametrize(("use_case", "spec"), EVERY_SPEC)
def test_a_pick_round_trips_through_the_api_body(use_case, spec):
    """What the client sends is what the server rebuilds: the default instance with the item's fields."""
    (item,) = _api._constraints_json([spec])
    assert item["name"] == spec.name
    fields = {name: value for name, value in item.items() if name != "name"}
    assert dataclasses.replace(spec, **fields) == spec


@pytest.mark.parametrize("use_case", WITH_ENTERPRISE)
def test_a_local_solve_refuses_an_enterprise_pick(use_case):
    module = use_case_module(use_case)
    constraints = _constraints(use_case)
    spec = constraints.enterprise_constraints()[0]
    with pytest.raises(EnterpriseOnlyError, match=rf"'{spec.name}' is available only in the optimaru Enterprise"):
        module.solve(
            small_problem(use_case), time_limit_seconds=0.2, constraints=[*constraints.get_constraints(), spec]
        )


@pytest.mark.parametrize("use_case", [name for name in WITH_ENTERPRISE if name not in COSTS_OFF_THE_CORE_ONLY])
def test_constraint_costs_and_score_refuse_an_enterprise_pick(use_case):
    module = use_case_module(use_case)
    constraints = _constraints(use_case)
    spec = constraints.enterprise_constraints()[-1]
    picks = [*constraints.get_constraints(), spec]
    with pytest.raises(EnterpriseOnlyError, match="OPTIMARU_API_KEY"):
        module.constraint_costs(_solved(use_case), picks)
    raw = module.constraint_costs(_solved(use_case))
    with pytest.raises(EnterpriseOnlyError, match="Enterprise edition"):
        constraints.score(raw, picks)


def test_school_timetablings_canonical_costs_refuse_an_enterprise_pick():
    school = use_case_module("school_timetabling")
    from optimaru.school_timetabling.constraints import get_constraints, teacher_room_change_cost

    with pytest.raises(EnterpriseOnlyError):
        school.solve_request(
            request_of("school-timetabling"), constraints=[*get_constraints(), teacher_room_change_cost]
        )


def test_parameters_are_checked_and_normalized():
    vrp = _constraints("vehicle_routing")
    spec = vrp.IncompatibleVisitsCost(pairs=[[0, 3], (2, 5)])
    assert spec.pairs == ((0, 3), (2, 5))
    assert hash(spec) == hash(vrp.IncompatibleVisitsCost(pairs=((0, 3), (2, 5))))
    with pytest.raises(ValueError, match=r"pairs must be a list of \[index, index\] pairs"):
        vrp.IncompatibleVisitsCost(pairs=[(0, "a")])
    with pytest.raises(ValueError, match="measure must be one of"):
        vrp.WorkloadBalanceCost(measure="weight")
    with pytest.raises(ValueError, match="used_only must be True or False"):
        vrp.WorkloadBalanceCost(used_only=1)
    with pytest.raises(ValueError, match="must be a finite number > 0"):
        vrp.MaxContinuousDrivingCost(max_driving_seconds=0)
    with pytest.raises(ValueError, match="must be a list of \\[index, label\\] pairs"):
        vrp.TerritoryCost(visit_zones=[(0, "")])
    with pytest.raises(ValueError, match=r"forbidden must be a list of \[index, index\] pairs"):
        _constraints("task_assigning").ForbiddenEmployeeCost(forbidden=[(-1, 0)])
    with pytest.raises(ValueError, match="minute of the day"):
        _constraints("employee_scheduling").MaxConsecutiveNightsCost(night_start_minute=1440)
    with pytest.raises(ValueError, match="value must be >= 1"):
        _constraints("employee_scheduling").MaxTotalMinutesCost(value=0)
    # The knobs are checked as on every spec.
    with pytest.raises(ValueError, match="weight must be finite and >= 0"):
        vrp.EmissionCost(weight=-1)


def test_an_employee_scheduling_request_may_name_an_enterprise_constraint():
    es = use_case_module("employee_scheduling")
    models = importlib.import_module("optimaru.employee_scheduling.models")
    request = request_of("employee-scheduling")
    body = request.model_dump(mode="json")
    body["model_input"]["constraints"].append({"name": "split_weekend_cost", "first_weekday": 5, "weight": 3})
    request = models.ScheduleRequest.model_validate(body)
    spec = request.model_input.constraints[-1].to_spec()
    assert spec == es.constraints.SplitWeekendCost(first_weekday=5, weight=3)
    with pytest.raises(EnterpriseOnlyError, match="'split_weekend_cost'"):
        es.solve_request(request)
    with pytest.raises(ValueError, match="first_weekday"):
        models.ScheduleRequest.model_validate(
            {
                **request.model_dump(mode="json"),
                "model_input": {
                    **request.model_input.model_dump(mode="json"),
                    "constraints": [{"name": "split_weekend_cost", "first_weekday": 7}],
                },
            }
        )


@pytest.fixture
def api(monkeypatch):
    monkeypatch.setattr(_api, "_POLL_FIRST", 0.01)
    with ApiStandIn(KEY) as stand_in:
        optimaru.use_api(KEY, url=stand_in.url)
        yield stand_in


def test_an_enterprise_pick_travels_to_the_api_with_its_parameters(api):
    vrp = use_case_module("vehicle_routing")
    from optimaru.vehicle_routing.constraints import IncompatibleVisitsCost, get_constraints

    pick = IncompatibleVisitsCost(pairs=[(0, 1)], weight=2)
    with pytest.raises(optimaru.ApiError, match="available only in the optimaru Enterprise edition"):
        vrp.solve_request(request_of("vehicle-routing"), constraints=[*get_constraints(), pick])

    (created,) = api.created()
    assert created.body["constraints"][-1] == {
        "name": "incompatible_visits_cost",
        "weight": 2,
        "exponent": 1.0,
        "offset": 0.0,
        "clip": True,
        "pairs": [[0, 1]],
    }
    ((_, keywords),) = api.calls
    assert keywords["constraints"][-1] == pick


# --- the docs ---------------------------------------------------------------------------------

ROOT = __import__("pathlib").Path(__file__).resolve().parents[1]
_NUMBERS = {11: "Eleven", 12: "Twelve", 13: "Thirteen"}


def _section(text: str) -> str:
    start = text.index("## Enterprise constraints\n")
    end = text.find("\n## ", start + 1)
    return text[start:] if end < 0 else text[start:end]


@pytest.mark.parametrize("use_case", WITH_ENTERPRISE)
def test_the_guide_lists_the_enterprise_constraints(use_case):
    specs = _constraints(use_case).enterprise_constraints()
    guide = (ROOT / "docs" / "use-cases" / use_case.replace("_", "-") / "README.md").read_text()
    section = _section(guide)
    rows = [line.split(" | ") for line in section.splitlines() if line.startswith("| `")]
    assert [(row[0].strip("|` "), row[1]) for row in rows] == [(spec.name, spec.default_level) for spec in specs]
    for row, spec in zip(rows, specs):
        assert row[2] == (", ".join(f"`{name}`" for name in spec.params()) or "none")
        assert row[3].rstrip(" |") == type(spec).description_en
    assert f"These {len(specs)} constraints" in section


def test_the_use_case_index_and_the_counts_follow_the_code():
    index = _section((ROOT / "docs" / "use-cases" / "README.md").read_text())
    listed = {
        line.split("](")[1].split("/")[0].replace("-", "_"): [
            name.strip("`| ") for name in line.split(" | ")[1].split(",")
        ]
        for line in index.splitlines()
        if line.startswith("| [")
    }
    assert listed == {
        use_case: [spec.name.strip() for spec in _constraints(use_case).enterprise_constraints()]
        for use_case in WITH_ENTERPRISE
    }
    total = sum(len(names) for names in listed.values())
    for path in ("README.md", "docs/pypi.md"):
        text = (ROOT / path).read_text().replace("\n", " ")
        assert f"{_NUMBERS[len(listed)]} use cases also declare constraints of the Enterprise edition" in text, path
        assert f"{total} in all" in text, path


def test_score_refuses_an_enterprise_pick_even_when_the_costs_hold_its_name():
    vrp = use_case_module("vehicle_routing")
    from optimaru.vehicle_routing.constraints import emission_cost, get_constraints, score

    raw = dict(vrp.constraint_costs(_solved("vehicle_routing")))
    raw["emission_cost"] = dict(raw["travel_time_cost"], name="emission_cost")  # as an API could report it
    with pytest.raises(EnterpriseOnlyError, match="'emission_cost'"):
        score(raw, [*get_constraints(), emission_cost])


def test_review_edges_of_the_parameter_checks():
    import numpy as np

    vrp = _constraints("vehicle_routing")
    assert vrp.WorkloadBalanceCost(used_only=np.bool_(False)).used_only is False
    loading = _constraints("container_loading")
    assert loading.CenterOfGravityHeightCost(max_height_ratio=0.5).max_height_ratio == 0.5
    with pytest.raises(ValueError, match=r"max_height_ratio must be a number in \[0, 1\]"):
        loading.CenterOfGravityHeightCost(max_height_ratio=50)


def test_school_timetabling_names_and_reports_enterprise_picks():
    use_case_module("school_timetabling")
    from optimaru.school_timetabling import convert
    from optimaru.school_timetabling.constraints import LateSubjectCost, get_constraints, spec_named

    assert spec_named("late_subject_cost", weight=2) == LateSubjectCost(weight=2)
    with pytest.raises(EnterpriseOnlyError):
        convert.selection_weights([*get_constraints(), LateSubjectCost()])


def test_an_employee_scheduling_enterprise_model_keeps_the_literal_offset_rule():
    use_case_module("employee_scheduling")
    from pydantic import ValidationError

    from optimaru.employee_scheduling.models import constraint_model

    model = constraint_model("max_consecutive_nights_cost")  # hard by default
    with pytest.raises(ValidationError, match="hard"):
        model(clip=False, offset=2)
    model(clip=False, offset=2, level="soft")


def test_a_build_that_scores_an_enterprise_constraint_is_not_refused_in_python(monkeypatch):
    """`scored_here` is the switch a build that scores the constraint sets on its class."""
    from optimaru._constraint import refuse_enterprise_picks

    vrp = _constraints("vehicle_routing")
    with pytest.raises(EnterpriseOnlyError):
        refuse_enterprise_picks([vrp.emission_cost])
    monkeypatch.setattr(vrp.EmissionCost, "scored_here", True)
    refuse_enterprise_picks([vrp.emission_cost])
    # This build has no component for it: the engine's pick reader still refuses it.
    with pytest.raises(EnterpriseOnlyError, match="'emission_cost'"):
        use_case_module("vehicle_routing").constraint_costs(_solved("vehicle_routing"), [vrp.emission_cost])


def test_the_row_kinds_check_every_entry_and_normalize():
    from optimaru._constraint import _parameter

    assert _parameter("c", "p", "label_pairs", [["a", "b"], ("c", "d")]) == (("a", "b"), ("c", "d"))
    assert _parameter("c", "p", "label_numbers", [["a", 2], ("b", 0.5)]) == (("a", 2), ("b", 0.5))
    assert _parameter("c", "p", "index_pair_numbers", [[0, 3, 2.5]]) == ((0, 3, 2.5),)
    assert _parameter("c", "p", "whole", 0) == 0
    assert _parameter("c", "p", "index_counts", [[0, 3]]) == ((0, 3),)
    assert _parameter("c", "p", "label_counts", [["a", 0]]) == (("a", 0),)
    assert _parameter("c", "p", "label_pairs", None) is None
    for kind, bad in [
        ("label_pairs", [("a", "")]),
        ("label_pairs", [("a", "b", "c")]),
        ("label_pairs", "ab"),
        ("label_numbers", [("a", -1)]),
        ("label_numbers", [(0, 1)]),
        ("index_pair_numbers", [(0, 1)]),
        ("index_pair_numbers", [(0, -1, 1)]),
        ("index_pair_numbers", [(0, 1, float("inf"))]),
        ("index_counts", [(0, 2.5)]),
        ("label_counts", [("a", 2.5)]),
        ("label_counts", [("a", -1)]),
        ("whole", -1),
        ("whole", 1.5),
        ("whole", True),
    ]:
        with pytest.raises(ValueError, match="p must be"):
            _parameter("c", "p", kind, bad)


def test_parameters_that_bound_each_other_are_checked_together():
    school = _constraints("school_timetabling")
    with pytest.raises(ValueError, match="first_period must be <= last_period"):
        school.TeacherLunchBreakCost(first_period=6, last_period=5)
    with pytest.raises(ValueError, match="min_per_day must be <= max_per_day"):
        school.ClassDailyPeriodsCost(min_per_day=7, max_per_day=6)
    assert school.ClassDailyPeriodsCost(min_per_day=7, max_per_day=None).max_per_day is None
    with pytest.raises(ValueError, match="min_gap_seconds must be <= max_gap_seconds"):
        _constraints("vehicle_routing").VisitTimeGapCost(min_gap_seconds=600, max_gap_seconds=300)
    with pytest.raises(ValueError, match="per_vehicle must be a list of \\[index, count\\] pairs"):
        _constraints("vehicle_routing").MinStopsCost(per_vehicle=[(0, 2.5)])


def test_a_parameter_of_a_few_words_is_an_enum_in_the_employee_scheduling_schema():
    models = importlib.import_module("optimaru.employee_scheduling.models")
    constraints = _constraints("employee_scheduling")
    worded = [
        (type(spec), name, words)
        for spec in constraints.enterprise_constraints()
        for name, words in type(spec).kinds.items()
        if isinstance(words, tuple)
    ]
    assert {(cls.__name__, name) for cls, name, _ in worded} == {
        ("RollingWindowCost", "measure"),
        ("ShiftNearDayOffCost", "days"),
        ("MaxDistinctLocationsCost", "period"),
    }
    for cls, name, words in worded:
        model = models.CONSTRAINT_MODELS[cls.name]
        assert model.model_json_schema()["properties"][name]["enum"] == list(words)
        with pytest.raises(ValueError):
            model(name=cls.name, **{name: "no such word"})


def test_box_sizing_declares_its_enterprise_constraints():
    constraints = _constraints("box_sizing")
    assert [spec.name for spec in constraints.enterprise_constraints()] == [
        "min_box_fill_cost",
        "allowed_box_cost",
        "parcel_clearance_cost",
    ]
    assert constraints.AllowedBoxCost(allowed=[[0, 1]]).allowed == ((0, 1),)
    with pytest.raises(ValueError):
        constraints.MinBoxFillCost(min_ratio=0)
    with pytest.raises(ValueError):
        constraints.ParcelClearanceCost(clearance=-1)


@pytest.mark.parametrize("use_case, spec", EVERY_SPEC)
def test_parameter_kinds_describes_every_declared_kind(use_case, spec):
    described = type(spec).parameter_kinds()
    assert json.loads(json.dumps(described)) == described
    assert list(described) == list(type(spec).kinds)
    for name, row in described.items():
        kind = type(spec).kinds[name]
        if isinstance(kind, tuple):
            assert row == {"choices": list(kind)}
            assert getattr(spec, name) in kind
        else:
            assert row["kind"] == kind and row["expects"]
