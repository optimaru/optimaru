"""The MCP server (optimaru/mcp/): its six tools as functions, and over the SDK's in-process client."""

import asyncio
import functools
import json

import pytest

import optimaru
from optimaru import mcp

from ._api_server import MODEL_USE_CASES, REQUEST_USE_CASES, package_of
from ._build import use_case_module
from .test_api import KEY, api, model_of, request_of  # noqa: F401  (api is a fixture)

SLUGS = sorted([*MODEL_USE_CASES, *REQUEST_USE_CASES])


def _input_of(slug: str) -> dict:
    problem = model_of(slug) if slug in MODEL_USE_CASES else request_of(slug)
    return problem.model_dump(mode="json")


def _hard_of(slug: str, solution: dict) -> int:
    """The hard score a solution reports in its own fields."""
    if "score_hard" in solution:
        return solution["score_hard"]
    if "hard_score" in solution:
        return solution["hard_score"]
    if isinstance(solution.get("score"), str):
        return int(solution["score"].split("hard")[0])
    if solution.get("status") == "FEASIBLE":  # school timetabling reports feasibility only
        return 0
    pytest.fail(f"{slug}: no hard score in {sorted(solution)}")


def test_lists_every_use_case():
    listed = mcp.list_use_cases()
    assert [row["use_case"] for row in listed] == sorted(optimaru.__all__)
    assert all(row["summary"].endswith(".") and len(row["summary"]) > 20 for row in listed)
    assert all(row["family"] != "Other" for row in listed)


def test_a_use_case_is_named_either_way():
    assert mcp._package_name("vehicle-routing") == mcp._package_name("vehicle_routing") == "vehicle_routing"
    with pytest.raises(ValueError, match="unknown use case"):
        mcp._package_name("travelling_salesman")


@pytest.mark.parametrize("slug", SLUGS)
def test_describe_solve_and_score_every_use_case(slug):
    package = use_case_module(package_of(slug))
    described = mcp.describe_use_case(slug)
    assert described["input_kind"] == ("problem" if slug in MODEL_USE_CASES else "request")
    expected = MODEL_USE_CASES.get(slug) or REQUEST_USE_CASES[slug][0]
    assert described["input_model"] == expected
    assert described["input_schema"]["type"] == "object"
    assert [row["name"] for row in described["constraints"]] == [row.name for row in package.constraint_info()]
    json.dumps(described)  # what the client gets is JSON

    answer = mcp.solve(slug, _input_of(slug), time_limit_seconds=0.05, random_seed=1)
    assert answer["solved_on"] == "this machine" and answer["time_limit_seconds"] == 0.05
    json.dumps(answer)

    request = None if slug in MODEL_USE_CASES else _input_of(slug)
    scored = mcp.score_solution(slug, answer["solution"], request=request)
    assert scored["score"]["hard"] == _hard_of(slug, answer["solution"])
    assert {row["name"] for row in scored["constraints"]} <= {row.name for row in package.constraint_info()}
    json.dumps(scored)

    if package_of(slug) == "semiconductor_scheduling":  # its values are decode priorities, not places
        with pytest.raises(NotImplementedError):
            mcp.explain(slug, answer["solution"], request=request)
        return
    explained = mcp.explain(slug, answer["solution"], request=request, top=3)
    json.dumps(explained)
    assert explained["score"] == answer["solution"].get("score", explained["score"])
    rows = explained["placed"] + explained["unplaced"]
    assert rows and all(len(explained[key]) <= 3 for key in ("placed", "unplaced", "skipped"))
    assert explained["counts"]["placed"] >= len(explained["placed"])
    target = rows[0]["id"]
    recommended = mcp.recommend(slug, answer["solution"], target, request=request, top=2)
    json.dumps(recommended)
    assert 1 <= len(recommended["rows"]) <= 2
    assert recommended["rows"][0]["score_change"] >= recommended["rows"][-1]["score_change"]


def test_picks_reweight_what_is_scored():
    use_case_module("knapsack")
    answer = mcp.solve("knapsack", _input_of("knapsack"), time_limit_seconds=0.05, random_seed=1)
    plain = mcp.score_solution("knapsack", answer["solution"])
    doubled = mcp.score_solution(
        "knapsack",
        answer["solution"],
        constraints=[
            {"name": row["name"], "weight": 2 * row["default_weight"]}
            for row in mcp.describe_use_case("knapsack")["constraints"]
            if row["default_enabled"]  # not disruption_cost, which needs a reference plan
        ],
    )
    assert doubled["score"]["soft"] == 2 * plain["score"]["soft"] != 0
    with pytest.raises(ValueError, match="unknown constraint"):
        mcp.score_solution("knapsack", answer["solution"], constraints=[{"name": "no_such_cost"}])
    with pytest.raises(ValueError, match="has no setting"):
        mcp.score_solution("knapsack", answer["solution"], constraints=[{"name": "selected_value_cost", "colour": 1}])


def test_a_request_use_case_scores_against_its_request():
    use_case_module("vehicle_routing")
    request = _input_of("vehicle-routing")
    answer = mcp.solve("vehicle-routing", request, time_limit_seconds=0.05)
    with pytest.raises(ValueError, match="pass the request too"):
        mcp.score_solution("vehicle-routing", answer["solution"])


def test_recommend_and_explain_are_bounded():
    use_case_module("knapsack")
    answer = mcp.solve("knapsack", _input_of("knapsack"), time_limit_seconds=0.05, random_seed=1)
    item = answer["solution"]["items"][0]["id"]
    assert len(mcp.recommend("knapsack", answer["solution"], item, top=10_000)["rows"]) == 2  # True, False
    assert mcp._rows(10_000, 5) == mcp.MAX_ROWS and mcp._rows(None, 5) == 5
    with pytest.raises(ValueError, match="top"):
        mcp.recommend("knapsack", answer["solution"], item, top=0)
    with pytest.raises(ValueError, match="no item with id"):
        mcp.recommend("knapsack", answer["solution"], "no-such-item")
    explained = mcp.explain("knapsack", answer["solution"], top=1)
    assert len(explained["placed"]) <= 1 and sum(explained["counts"].values()) == len(answer["solution"]["items"])
    assert explained["change"] == "reassign"


@pytest.mark.parametrize("slug, elements", [("vehicle-routing", "visits"), ("pickup-delivery", "deliveries")])
def test_recommend_runs_the_request_parameter_check(slug, elements):
    use_case_module(slug.replace("-", "_"))
    request = _input_of(slug)
    answer = mcp.solve(slug, request, time_limit_seconds=0.05)
    request["model_input"]["vehicles"][0]["max_stops"] = 1
    target = request["model_input"][elements][0]["id"]
    with pytest.raises(ValueError, match="sets max_stops, but the constraints leave out max_stops_cost"):
        mcp.recommend(slug, answer["solution"], target, request=request, constraints=[{"name": "travel_time_cost"}])


def test_the_time_limit_is_capped(monkeypatch):
    use_case_module("knapsack")
    monkeypatch.setenv(mcp.MAX_SECONDS_VARIABLE, "0.05")
    answer = mcp.solve("knapsack", _input_of("knapsack"), time_limit_seconds=3600)
    assert answer["time_limit_seconds"] == 0.05
    for bad in ("0", "-1", "nan", "inf", "soon"):
        monkeypatch.setenv(mcp.MAX_SECONDS_VARIABLE, bad)
        with pytest.raises(ValueError, match=mcp.MAX_SECONDS_VARIABLE):
            mcp.max_seconds()
    monkeypatch.delenv(mcp.MAX_SECONDS_VARIABLE)
    with pytest.raises(ValueError, match="positive"):
        mcp.solve("knapsack", _input_of("knapsack"), time_limit_seconds=0)


def test_a_request_runs_one_start_without_the_debugging_check(monkeypatch):
    use_case_module("vehicle_routing")
    from optimaru.vehicle_routing import models

    seen = []
    original = models.solve_request

    @functools.wraps(original)
    def spy(request, **keywords):
        seen.append(request)
        return original(request, **keywords)

    monkeypatch.setattr(models, "solve_request", spy)
    request = _input_of("vehicle-routing") | {"parallel_solver_count": 4, "full_assert": True, "time_limit_seconds": 99}
    mcp.solve("vehicle-routing", request, time_limit_seconds=0.05, random_seed=5)
    (sent,) = seen
    assert (sent.parallel_solver_count, sent.full_assert, sent.time_limit_seconds, sent.random_seed) == (
        1,
        False,
        0.05,
        5,
    )


def test_with_a_key_the_solve_goes_to_the_api(api):  # noqa: F811
    use_case_module("knapsack")
    answer = mcp.solve("knapsack", _input_of("knapsack"), time_limit_seconds=0.05, random_seed=2)
    assert answer["solved_on"] == "optimaru API"
    (created,) = api.created()
    assert created.path == "/api/use-cases/knapsack/solve/jobs"
    assert created.body["time_limit_seconds"] == 0.05 and created.body["random_seed"] == 2


def test_the_server_over_an_in_process_client():
    pytest.importorskip("mcp.client")
    from mcp import Client

    use_case_module("knapsack")
    problem = _input_of("knapsack")

    async def session():
        async with Client(mcp.create_server()) as client:
            tools = {tool.name: tool for tool in (await client.list_tools()).tools}
            listed = await client.call_tool("list_use_cases", {})
            solved = await client.call_tool(
                "solve", {"use_case": "knapsack", "problem": problem, "time_limit_seconds": 0.05}
            )
            wrong = await client.call_tool("describe_use_case", {"use_case": "travelling_salesman"})
            solution = solved.structured_content["solution"]
            explained = await client.call_tool("explain", {"use_case": "knapsack", "solution": solution})
            item = solution["items"][0]["id"]
            recommended = await client.call_tool(
                "recommend", {"use_case": "knapsack", "solution": solution, "target": item, "top": 1}
            )
            return tools, listed, solved, wrong, explained, recommended

    tools, listed, solved, wrong, explained, recommended = asyncio.run(session())
    assert not explained.is_error and explained.structured_content["change"] == "reassign"
    assert not recommended.is_error and len(recommended.structured_content["rows"]) == 1
    assert set(tools) == {"list_use_cases", "describe_use_case", "solve", "score_solution", "recommend", "explain"}
    assert all(tool.annotations.read_only_hint for tool in tools.values())
    assert "problem" in tools["solve"].input_schema["required"]
    assert not listed.is_error and "knapsack" in json.dumps(listed.structured_content)
    assert not solved.is_error and solved.structured_content["solution"]
    assert wrong.is_error and "unknown use case 'travelling_salesman'" in wrong.content[0].text


def test_describe_lists_the_enterprise_constraints_and_a_local_solve_refuses_them():
    use_case_module("vehicle_routing")
    use_case_module("knapsack")
    described = mcp.describe_use_case("vehicle-routing")
    names = [row["name"] for row in described["enterprise_constraints"]]
    assert "emission_cost" in names and len(names) == 31
    emission = next(row for row in described["enterprise_constraints"] if row["name"] == "emission_cost")
    assert emission["parameters"]["grams_per_meter"] == 0.2 and emission["label"]
    json.dumps(described)
    assert mcp.describe_use_case("knapsack")["enterprise_constraints"] == []
    with pytest.raises(optimaru.EnterpriseOnlyError):
        mcp.solve(
            "vehicle-routing",
            _input_of("vehicle-routing"),
            time_limit_seconds=0.1,
            constraints=[{"name": "travel_time_cost"}, {"name": "emission_cost", "load_factor": 0.2}],
        )


def test_score_solution_reads_a_disruption_reference_given_as_json():
    use_case_module("knapsack")
    first = mcp.solve("knapsack", _input_of("knapsack"), time_limit_seconds=0.05, random_seed=1)["solution"]
    picks = [{"name": "disruption_cost", "reference": first}]
    assert mcp.score_solution("knapsack", first, constraints=picks)["score"]["soft"] == 0
