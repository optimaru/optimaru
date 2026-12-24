"""The fields of the problem and result models say what they mean, for the use cases that got their texts so far."""

import importlib

import pytest

MODELS = {
    "employee_scheduling": ("WorkerModel", "ShiftModel", "SchedulingInput", "ScheduleSolution"),
    "knapsack": ("KnapsackProblemModel",),
    "meeting_scheduling": ("MeetingScheduleModel",),
    "school_timetabling": ("TimetableProblemModel", "TimetableResultModel", "StartingSolutionModel"),
    "vehicle_routing": ("RoutingInput", "RouteSolution"),
}


@pytest.mark.parametrize(
    ("use_case", "name"), [(use_case, name) for use_case, names in MODELS.items() for name in names]
)
def test_every_field_has_a_description(use_case, name):
    pytest.importorskip(f"optimaru.{use_case}._core")
    model = getattr(importlib.import_module(f"optimaru.{use_case}.models"), name)
    schema = model.model_json_schema()
    parts = {name: schema, **schema.get("$defs", {})}
    missing = [
        f"{part}.{field}"
        for part, described in parts.items()
        # The parameters of employee scheduling's constraints have no texts yet.
        if not part.endswith("CostModel")
        for field, value in described.get("properties", {}).items()
        if not value.get("description")
    ]
    assert missing == []


@pytest.mark.parametrize(
    ("use_case", "name"),
    [
        ("employee_scheduling", "ScheduleRequest"),
        ("knapsack", "KnapsackRequest"),
        ("meeting_scheduling", "MeetingScheduleRequest"),
        ("school_timetabling", "TimetableRequest"),
        ("vehicle_routing", "RoutePlanRequest"),
    ],
)
def test_the_problem_of_a_request_has_a_description(use_case, name):
    pytest.importorskip(f"optimaru.{use_case}._core")
    model = getattr(importlib.import_module(f"optimaru.{use_case}.models"), name)
    assert model.model_fields["model_input"].description
