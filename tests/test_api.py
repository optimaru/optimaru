"""Solving on the optimaru API (optimaru/_api.py): one setting moves solve() and solve_request() there.

The API is a stand-in on a local port (tests/_api_server.py) that solves with this checkout the
way the hosted API does, so what the client sends is checked against what a server reads back.
"""

import importlib
import inspect
import re
import socket

import pytest

import optimaru
from optimaru import _api

from ._api_server import MODEL_USE_CASES, REQUEST_USE_CASES, ApiStandIn, package_of
from ._build import use_case_module
from ._problems import score_of, small_problem

KEY = "om_test_key"


@pytest.fixture
def api(monkeypatch):
    """The stand-in, with the package switched onto it."""
    monkeypatch.setattr(_api, "_POLL_FIRST", 0.01)
    with ApiStandIn(KEY) as stand_in:
        optimaru.use_api(KEY, url=stand_in.url)
        yield stand_in


def model_of(slug: str):
    """The small problem of a use case as its pydantic model."""
    package = package_of(slug)
    use_case_module(package)
    model = getattr(importlib.import_module(f"optimaru.{package}.models"), MODEL_USE_CASES[slug])
    problem = small_problem(package)
    return problem if isinstance(problem, model) else model.from_core(problem)


def request_of(slug: str):
    """A small request of a use case the API solves with solve_request()."""
    package = package_of(slug)
    use_case_module(package)
    models = importlib.import_module(f"optimaru.{package}.models")
    if slug == "employee-scheduling":
        from optimaru.employee_scheduling.demo import generate_demo_data

        return generate_demo_data(workers=6, days=4).model_copy(update={"time_limit_seconds": 0.2})
    if slug == "order-picking":
        place = models.LocationModel(column="D", shelving_row=1, side="RIGHT", row=4)
        start = models.LocationModel(column="A", shelving_row=1, side="LEFT", row=0)
        items = [models.ProductModel(id=f"p{i}", name=f"Product {i}", volume=1200, location=place) for i in range(3)]
        return models.OrderPickingRequest(
            time_limit_seconds=0.2,
            trolleys=[models.TrolleyModel(id="1", bucket_count=4, bucket_capacity=48000, location=start)],
            orders=[models.OrderModel(id="order1", items=items)],
        )
    if slug == "school-timetabling":
        from .school_timetabling.conftest import demo_problem

        return models.TimetableRequest(model_input=demo_problem(), time_limit_seconds=0.2)
    if slug == "pickup-delivery":

        def stop(name):
            return models.StopModel(id=name, location=(37.5, 127.0), max_end_time=10**7, service_duration=60)

        deliveries = [
            models.DeliveryModel(id=f"r{i}", demand=1, pickup=stop(f"r{i}p"), dropoff=stop(f"r{i}d")) for i in range(3)
        ]
        vehicles = [models.VehicleModel(id="v1", capacity=4, start_depot="D")]
        places = ["D"] + [stop.id for delivery in deliveries for stop in (delivery.pickup, delivery.dropoff)]
        seconds = {a: {b: 60 * abs(i - j) for j, b in enumerate(places)} for i, a in enumerate(places)}
        model_input = models.PdpInput(
            depots=[models.DepotModel(id="D", location=(37.5, 127.0))],
            vehicles=vehicles,
            deliveries=deliveries,
            profiles={"default": models.TravelProfile(durations=seconds)},
        )
        return models.PdpRequest(time_limit_seconds=0.2, model_input=model_input)
    assert slug == "vehicle-routing"
    visits = [
        models.VisitModel(
            id=f"C{i}", location=(37.50 + i * 0.01, 127.0), demand=2, max_end_time=20 * 3600, service_duration=600
        )
        for i in range(5)
    ]
    vehicles = [models.VehicleModel(id=f"V{i}", capacity=6, start_depot="D") for i in range(2)]
    depots = [models.DepotModel(id="D", location=(37.5, 127.0))]
    return models.RoutePlanRequest(
        time_limit_seconds=0.2, model_input=models.RoutingInput(depots=depots, vehicles=vehicles, visits=visits)
    )


# --- the setting ----------------------------------------------------------------------------


def test_without_a_key_nothing_is_sent():
    assert _api._settings() is None
    knapsack = use_case_module("knapsack")
    solved = knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert solved.score_hard == 0


def test_the_environment_variable_alone_moves_a_solve_to_the_api(monkeypatch):
    knapsack = use_case_module("knapsack")
    monkeypatch.setattr(_api, "_POLL_FIRST", 0.01)
    with ApiStandIn(KEY) as stand_in:
        monkeypatch.setenv("OPTIMARU_API_KEY", KEY)
        monkeypatch.setenv("OPTIMARU_API_URL", stand_in.url + "/")
        solved = knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
        assert solved.score_hard == 0
        (created,) = stand_in.created()
        assert created.path == "/api/use-cases/knapsack/solve/jobs"
        assert created.headers["x-api-key"] == KEY
        assert created.headers["user-agent"].startswith("optimaru-python/")


def test_the_api_is_at_app_optimaru_com_unless_told_otherwise(monkeypatch):
    monkeypatch.setenv("OPTIMARU_API_KEY", KEY)
    assert _api._settings() == (KEY, "https://app.optimaru.com")
    monkeypatch.setenv("OPTIMARU_API_URL", "https://api.example.com/")
    assert _api._settings() == (KEY, "https://api.example.com")
    optimaru.use_api("om_other", url="https://other.example.com")
    assert _api._settings() == ("om_other", "https://other.example.com")


def test_use_api_without_a_key_reads_the_environment(monkeypatch):
    with pytest.raises(ValueError, match="OPTIMARU_API_KEY"):
        optimaru.use_api()
    monkeypatch.setenv("OPTIMARU_API_KEY", " om_from_env ")
    optimaru.use_api(url="http://localhost:8000")
    assert _api._settings() == ("om_from_env", "http://localhost:8000")
    monkeypatch.delenv("OPTIMARU_API_KEY")
    with pytest.raises(optimaru.ApiError, match="OPTIMARU_API_KEY"):
        _api._settings()


def test_use_local_wins_over_the_environment(monkeypatch):
    monkeypatch.setenv("OPTIMARU_API_KEY", KEY)
    optimaru.use_local()
    assert _api._settings() is None
    optimaru.use_api()
    assert _api._settings() == (KEY, "https://app.optimaru.com")


@pytest.mark.parametrize("key", ["", "   ", 7, b"om_bytes"])
def test_use_api_refuses_a_key_that_is_not_one(key):
    with pytest.raises((TypeError, ValueError)):
        optimaru.use_api(key)
    assert _api._settings() is None


@pytest.mark.parametrize("url", ["http://api.example.com", "ftp://localhost", "app.optimaru.com", "https://"])
def test_the_key_only_travels_over_https_or_to_localhost(monkeypatch, url):
    with pytest.raises(ValueError, match="https"):
        optimaru.use_api(KEY, url=url)
    monkeypatch.setenv("OPTIMARU_API_KEY", KEY)
    monkeypatch.setenv("OPTIMARU_API_URL", url)
    with pytest.raises(ValueError, match="https"):
        _api._settings()


@pytest.mark.parametrize("key", ["om_live_a\nb", "om live", "om_live_\u00e9"])
def test_a_key_that_cannot_go_into_a_header_is_refused_without_showing_it(monkeypatch, key):
    with pytest.raises(ValueError, match="printable ASCII") as raised:
        optimaru.use_api(key)
    assert key.strip() not in str(raised.value)
    monkeypatch.setenv("OPTIMARU_API_KEY", key)
    with pytest.raises(ValueError, match="OPTIMARU_API_KEY must be printable ASCII") as raised:
        _api._settings()
    assert key.strip() not in str(raised.value)


@pytest.mark.parametrize(
    "url", ["https://user:secret@app.example.com", "https://app.example.com/?k=1", "https://app.example.com/#x"]
)
def test_an_url_that_carries_more_than_an_address_is_refused(url):
    with pytest.raises(ValueError) as raised:
        optimaru.use_api(KEY, url=url)
    assert "secret" not in str(raised.value)


def test_plain_http_to_localhost_skips_a_proxy_from_the_environment(api, monkeypatch):
    """Through a proxy the key and the problem would cross the network in the clear."""
    _api._opener.cache_clear()
    monkeypatch.setenv("http_proxy", "http://127.0.0.1:9")  # nothing listens there
    monkeypatch.setenv("no_proxy", "")
    knapsack = use_case_module("knapsack")
    try:
        assert knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05).score_hard == 0
    finally:
        _api._opener.cache_clear()
    assert api.created()


def test_an_error_body_of_another_shape_is_still_an_api_error(api):
    api.refuse = (422, {"code": "VALIDATION_ERROR", "message": "invalid", "detail": [{"loc": "body", "msg": 3}]}, {})
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="422 VALIDATION_ERROR"):
        knapsack.solve(model_of("knapsack"))
    api.refuse = (500, b"[" * 100000, {})
    with pytest.raises(optimaru.ApiError, match="500"):
        knapsack.solve(model_of("knapsack"))


@pytest.mark.parametrize("reason", [[], {}])
def test_a_non_string_error_reason_preserves_the_api_error(reason):
    import json

    detail = {"reason": reason}
    error = _api._error_of(503, json.dumps({"code": "QUEUE_UNAVAILABLE", "detail": detail}), {})
    assert (error.status, error.code, error.detail) == (503, "QUEUE_UNAVAILABLE", detail)


def test_an_unreadable_error_body_preserves_the_http_status(monkeypatch):
    import http.client
    import io
    import urllib.error
    from email.message import Message

    class TruncatedBody(io.BytesIO):
        def read(self, *args):
            raise http.client.IncompleteRead(b'{"detail":')

    headers = Message()
    headers["Retry-After"] = "7"

    class Opener:
        def open(self, request, *, timeout):
            raise urllib.error.HTTPError(request.full_url, 503, "Unavailable", headers, TruncatedBody())

    monkeypatch.setattr(_api, "_opener", lambda direct: Opener())
    with pytest.raises(optimaru.ApiError, match="503") as raised:
        _api._send("GET", "https://app.example.com/job", KEY)
    assert (raised.value.status, raised.value.retry_after) == (503, 7.0)


def test_an_upper_case_scheme_is_still_plain_http_and_skips_a_proxy(monkeypatch):
    optimaru.use_api(KEY, url="HTTP://LocalHost:8000")
    assert _api._settings() == (KEY, "http://localhost:8000")
    monkeypatch.setenv("OPTIMARU_API_URL", "HTTPS://App.Example.com/")
    optimaru.use_api(KEY)
    assert _api._settings() == (KEY, "https://app.example.com")


def test_an_ipv6_localhost_is_a_localhost():
    optimaru.use_api(KEY, url="http://[::1]:8000/")
    assert _api._settings() == (KEY, "http://[::1]:8000")


def test_solves_from_several_threads_each_get_their_own_answer(api):
    from concurrent.futures import ThreadPoolExecutor

    knapsack = use_case_module("knapsack")
    problem = model_of("knapsack")
    config = knapsack.SolverConfig()
    config.stop.step_limit = 50
    with ThreadPoolExecutor(4) as pool:
        solved = list(pool.map(lambda seed: knapsack.solve(problem, random_seed=seed, config=config), range(8)))
    assert len(api.created()) == 8
    assert sorted(request.body["random_seed"] for request in api.created()) == list(range(8))
    for seed, model in enumerate(solved):
        here = knapsack.solve.__wrapped__(problem, random_seed=seed, config=config)
        assert model.model_dump(mode="json") == here.model_dump(mode="json")


def test_a_retry_after_given_as_a_date_is_read():
    from datetime import datetime, timedelta, timezone
    from email.utils import format_datetime

    when = format_datetime(datetime.now(timezone.utc) + timedelta(seconds=30), usegmt=True)
    error = _api._error_of(503, "", {"Retry-After": when})
    assert 25 <= error.retry_after <= 31
    assert _api._error_of(503, "", {"Retry-After": "soon"}).retry_after is None


def test_a_set_of_mixed_values_travels_in_an_order_of_its_own():
    assert _api._plain({3, 1, 2}, "x") == [1, 2, 3]
    mixed = _api._plain({1, "a"}, "x")
    assert sorted(mixed, key=repr) == mixed and set(mixed) == {1, "a"}


def test_the_settings_are_not_use_cases():
    assert {"use_api", "use_local", "ApiError"} <= set(dir(optimaru))
    assert not {"use_api", "use_local", "ApiError"} & set(optimaru.__all__)


# --- every use case is on the API ------------------------------------------------------------------


def test_every_use_case_is_on_the_api():
    served = [package_of(slug) for slug in (*MODEL_USE_CASES, *REQUEST_USE_CASES)]
    assert sorted(served) == sorted(optimaru.__all__)


def test_a_request_solve_belongs_to_the_package_its_decorator_is_in(monkeypatch):
    """The decorator names no package: under another name, a copy of this one decorates its own models."""

    def solve_request(request, constraints=None):
        return request

    solve_request.__module__ = "optimaru.vehicle_routing.models"
    assert callable(_api.request_solve("vehicle-routing", "VrpResponse")(solve_request))

    monkeypatch.setattr(_api, "__name__", "vendored._api")
    with pytest.raises(TypeError, match=r"of vendored\.<use case>\.models, not of optimaru\.vehicle_routing\.models"):
        _api.request_solve("vehicle-routing", "VrpResponse")(solve_request)
    solve_request.__module__ = "vendored.vehicle_routing.models"
    assert callable(_api.request_solve("vehicle-routing", "VrpResponse")(solve_request))
    for elsewhere in ("vendored.vehicle_routing.other", "vendored.models", "vendored.a.vehicle_routing.models"):
        solve_request.__module__ = elsewhere
        with pytest.raises(TypeError, match="request_solve decorates"):
            _api.request_solve("vehicle-routing", "VrpResponse")(solve_request)

    # A copy nested in another package: the package is the one _api is in, not the top-level name.
    monkeypatch.setattr(_api, "__name__", "outer.vendored._api")
    solve_request.__module__ = "outer.vendored.vehicle_routing.models"
    assert callable(_api.request_solve("vehicle-routing", "VrpResponse")(solve_request))
    solve_request.__module__ = "outer.other.models"
    with pytest.raises(TypeError, match=r"of outer\.vendored\.<use case>\.models"):
        _api.request_solve("vehicle-routing", "VrpResponse")(solve_request)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_function_that_solves_here_stays_reachable(use_case):
    module = use_case_module(use_case)
    assert callable(module.solve.__wrapped__)
    if package_of(use_case) not in map(package_of, MODEL_USE_CASES):
        assert callable(module.solve_request.__wrapped__)


@pytest.mark.parametrize("slug", MODEL_USE_CASES)
def test_solve_of_a_model_returns_what_it_returns_here(api, slug):
    module = use_case_module(package_of(slug))
    problem = model_of(slug)
    before = problem.model_dump(mode="json")
    # A step limit and a seed make the search the same one on both sides.
    config = module.SolverConfig()
    config.stop.step_limit = 200

    solved = module.solve(problem, time_limit_seconds=30, random_seed=3, config=config)

    assert type(solved) is type(problem) and solved is not problem
    assert problem.model_dump(mode="json") == before
    assert score_of(solved)
    (created,) = api.created()
    assert created.path == f"/api/use-cases/{slug}/solve/jobs"
    assert created.body == {
        "problem": before,
        "time_limit_seconds": 30,
        "random_seed": 3,
        "config": {"stop": {"step_limit": 200}},
    }
    here = module.solve.__wrapped__(problem, time_limit_seconds=30, random_seed=3, config=config)
    assert solved.model_dump(mode="json") == here.model_dump(mode="json")


@pytest.mark.parametrize("slug", MODEL_USE_CASES)
def test_a_compiled_problem_is_refused_not_solved_here(api, slug):
    module = use_case_module(package_of(slug))
    model_name = MODEL_USE_CASES[slug]
    with pytest.raises(TypeError, match=rf"takes a {model_name}.*{model_name}\.from_core\(problem\).*use_local"):
        module.solve(model_of(slug).to_core(), time_limit_seconds=0.05)
    assert not api.requests


@pytest.mark.parametrize("slug", MODEL_USE_CASES)
def test_solve_request_of_a_model_use_case_goes_the_same_way(api, slug):
    module = use_case_module(package_of(slug))
    models = importlib.import_module(f"optimaru.{package_of(slug)}.models")
    problem = model_of(slug)
    request_type = next(
        value
        for value in vars(models).values()
        if isinstance(value, type) and issubclass(value, _models().SolveRequest) and value is not _models().SolveRequest
    )
    request = request_type(model_input=problem, time_limit_seconds=30, solver_parameters={"stop": {"step_limit": 50}})

    solved = module.solve_request(request)

    assert type(solved) is type(problem)
    (created,) = api.created()
    assert created.body == {
        "problem": problem.model_dump(mode="json"),
        "time_limit_seconds": 30.0,
        "random_seed": 0,
        "parallel_solver_count": 1,
        "config": {"stop": {"step_limit": 50}},
    }


def _models():
    from optimaru import _models

    return _models


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_solve_request_returns_the_response_model(api, slug):
    module = use_case_module(package_of(slug))
    models = importlib.import_module(f"optimaru.{package_of(slug)}.models")
    request = request_of(slug)
    before = request.model_dump(mode="json")

    solution = module.solve_request(request)

    assert type(solution) is getattr(models, REQUEST_USE_CASES[slug][1])
    assert request.model_dump(mode="json") == before
    (created,) = api.created()
    assert created.path == f"/api/use-cases/{slug}/solve/jobs"
    assert created.body == {"request": before}
    here = module.solve_request.__wrapped__(request)
    assert set(solution.model_dump(mode="json")) == set(here.model_dump(mode="json"))


def problem_model_of(slug: str):
    """What solve() takes as a model in a use case of solve_request(), and the request it comes from."""
    request = request_of(slug)
    # Order picking's request holds the problem itself: there the request is the model.
    return (request if slug == "order-picking" else request.model_input), request


def described_request(slug: str, *, time_limit_seconds: float, random_seed: int, step_limit: int):
    """The request solve(model, time_limit_seconds=, random_seed=, config=<a step limit>) stands for."""
    problem, request = problem_model_of(slug)
    fields = {
        "time_limit_seconds": time_limit_seconds,
        "random_seed": random_seed,
        "solver_parameters": {"stop": {"step_limit": step_limit}},
    }
    if slug == "order-picking":
        return type(request)(**{**dict(request), **fields})
    return type(request)(model_input=problem, **fields)


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_solve_of_the_problem_model_is_the_request_its_keywords_describe(api, slug):
    """solve(model, ...) is solve_request() of the request with those settings, so it goes to the API as one."""
    module = use_case_module(package_of(slug))
    models = importlib.import_module(f"optimaru.{package_of(slug)}.models")
    problem, request = problem_model_of(slug)
    before = problem.model_dump(mode="json")
    config = module.SolverConfig()
    config.stop.step_limit = 50
    config.run.random_seed = 9  # the keyword next to it wins, as in a compiled solve

    solution = module.solve(problem, time_limit_seconds=3, random_seed=4, config=config)

    assert type(solution) is getattr(models, REQUEST_USE_CASES[slug][1])
    assert problem.model_dump(mode="json") == before
    (created,) = api.created()
    assert created.path == f"/api/use-cases/{slug}/solve/jobs"
    described = described_request(slug, time_limit_seconds=3, random_seed=4, step_limit=50)
    assert created.body == {"request": described.model_dump(mode="json")}


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_solve_of_the_problem_model_solves_here_as_solve_request_does(slug):
    module = use_case_module(package_of(slug))
    problem, request = problem_model_of(slug)
    config = module.SolverConfig()
    config.stop.step_limit = 200

    solution = module.solve(problem, time_limit_seconds=20, random_seed=1, config=config)

    again = module.solve_request(described_request(slug, time_limit_seconds=20, random_seed=1, step_limit=200))
    assert type(solution) is type(again)
    timings = {"wall_time_seconds"}  # school timetabling reports how long the solve took
    assert solution.model_dump(mode="json", exclude=timings) == again.model_dump(mode="json", exclude=timings)


def test_solve_of_the_problem_model_sends_config_values_as_json_carries_them(api):
    """An enum setting travels by its name and the first-feasible target as the request's own field."""
    module = use_case_module("vehicle_routing")
    problem, _ = problem_model_of("vehicle-routing")
    config = module.SolverConfig()
    config.acceptance.rule = module.AcceptorType.HILL_CLIMBING
    config.stop.target_score = (0, -(2**63), -(2**63))

    module.solve(problem, time_limit_seconds=3, config=config)

    (created,) = api.created()
    request = created.body["request"]
    assert request["solver_parameters"] == {"acceptance": {"rule": "HILL_CLIMBING"}}
    assert request["stop_at_first_feasible"] is True
    # The same call solves here: the name becomes the member again.
    optimaru.use_local()
    assert module.solve(problem, time_limit_seconds=0.2, config=config).feasible


def test_solve_of_an_order_picking_request_adds_config_to_its_own_parameters(monkeypatch):
    module = use_case_module("order_picking")
    request = request_of("order-picking").model_copy(update={"solver_parameters": {"stop": {"step_limit": 80}}})
    config = module.SolverConfig()
    config.perturbation.min_ruin_fraction = 0.2
    seen = {}
    solve_request = module.solve_request

    def spy(sent, constraints=None):
        seen["request"] = sent
        return solve_request(sent, constraints=constraints)

    monkeypatch.setattr(module, "solve_request", spy)
    module.solve(request, config=config)
    assert seen["request"].solver_parameters == {"stop": {"step_limit": 80}, "perturbation": {"min_ruin_fraction": 0.2}}
    with pytest.raises(ValueError):
        module.solve(request, time_limit_seconds=-1)


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_solve_takes_the_problem_model_by_its_name_and_every_shared_keyword(api, slug):
    module = use_case_module(package_of(slug))
    problem, _ = problem_model_of(slug)
    name = next(iter(inspect.signature(module.solve).parameters))

    module.solve(
        **{name: problem}, time_limit_seconds=3, parallel_solver_count=2, stop_at_first_feasible=True, full_assert=True
    )

    (created,) = api.created()
    request = created.body["request"]
    assert (request["parallel_solver_count"], request["stop_at_first_feasible"], request["full_assert"]) == (
        2,
        True,
        True,
    )


def test_solve_of_the_problem_model_refuses_what_a_request_cannot_carry():
    module = use_case_module("vehicle_routing")
    problem, _ = problem_model_of("vehicle-routing")
    config = module.SolverConfig()
    config.run.on_new_best = lambda step, score: None
    with pytest.raises(TypeError, match="on_new_best"):
        module.solve(problem, config=config)
    # A score with a float level can hold a target JSON cannot carry (order picking's is one).
    module = use_case_module("order_picking")
    config = module.SolverConfig()
    config.stop.target_score = (-5, float("-inf"))
    with pytest.raises(ValueError, match="stop_at_first_feasible"):
        module.solve(request_of("order-picking"), config=config)


#: The settings that are an object of the use case's own. JSON cannot carry one among a request's solver
#: parameters, so solve(model) gives it a field of the request: (use case, group, name) -> that field.
OWN_REQUEST_FIELD = {("school-timetabling", "cost", "weights"): "weights"}


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_every_config_setting_is_one_a_request_carries(slug):
    """solve(model, config=...) describes a request, and a request goes to the API as JSON: a setting JSON
    cannot carry would solve here and be refused with a key set, unless the request has a field for it."""
    module = use_case_module(package_of(slug))
    _, request = problem_model_of(slug)
    for group, settings in module.SolverConfig().to_dict().items():
        for name, value in settings.items():
            field = OWN_REQUEST_FIELD.get((slug, group, name))
            if field is not None:
                assert field in type(request).model_fields
                continue
            try:
                _api._plain(_models()._parameter_value(value), f"config.{group}.{name}")
            except ValueError:
                pass  # an infinite default (no target score): a default never travels


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_solve_of_the_problem_model_refuses_a_callback(slug):
    module = use_case_module(package_of(slug))
    problem, _ = problem_model_of(slug)
    with pytest.raises(TypeError, match="on_new_best"):
        module.solve(problem, on_new_best=lambda step, score: None)


@pytest.mark.parametrize("slug", REQUEST_USE_CASES)
def test_solve_of_a_compiled_problem_names_solve_request(api, slug):
    package = package_of(slug)
    module = use_case_module(package)
    with pytest.raises(TypeError, match=r"solve_request\(\).*use_local"):
        module.solve(small_problem(package), time_limit_seconds=0.05)
    assert not api.requests


def test_school_timetablings_selection_travels_as_its_picks(api):
    school = use_case_module("school_timetabling")
    from optimaru.school_timetabling.constraints import TeacherGapCost, get_constraints

    request = request_of("school-timetabling")
    picks = [
        TeacherGapCost(weight=40) if spec.name == "teacher_gap_cost" else spec
        for spec in get_constraints()
        if spec.name != "teacher_workday_cost"
    ]
    solved = school.solve_request(request, constraints=picks)

    (created,) = api.created()
    assert [item["name"] for item in created.body["constraints"]] == [spec.name for spec in picks]
    assert next(item for item in created.body["constraints"] if item["name"] == "teacher_gap_cost")["weight"] == 40
    ((_, keywords),) = api.calls
    assert keywords["constraints"] == picks
    # The result is weighed as the selection weighs it: the gaps at 40, the workdays left out.
    weights = dict(school.constraints.default_weights(), teacher_gap_cost=40, teacher_workday_cost=0)
    assert solved.objective_value == sum(weights[name] * count for name, count in solved.penalties.items())


def test_school_timetablings_config_weights_travel_as_the_requests_weights(api):
    """`config.cost.weights` is a compiled object, which JSON cannot carry: solve(model) sends it by name."""
    school = use_case_module("school_timetabling")
    problem, _ = problem_model_of("school-timetabling")
    config = school.SolverConfig()
    config.stop.step_limit = 200
    config.cost.weights = school.ObjectiveWeights(teacher_gap_cost=40, teacher_workday_cost=0)

    solved = school.solve(problem, time_limit_seconds=20, random_seed=1, config=config)

    # The weights that differ from their defaults, as the request's own field and not as a solver parameter.
    changed = {"teacher_gap_cost": 40.0, "teacher_workday_cost": 0.0}
    described = described_request("school-timetabling", time_limit_seconds=20, random_seed=1, step_limit=200)
    described = described.model_copy(update={"weights": changed})
    (created,) = api.created()
    assert created.body == {"request": described.model_dump(mode="json")}
    weights = dict(school.constraints.default_weights(), **changed)
    assert solved.objective_value == sum(weights[name] * count for name, count in solved.penalties.items())
    # The same call finds the same timetable here, the one of solve_request with these weights.
    optimaru.use_local()
    timings = {"wall_time_seconds"}
    here = school.solve(problem, time_limit_seconds=20, random_seed=1, config=config)
    assert here.model_dump(mode="json", exclude=timings) == solved.model_dump(mode="json", exclude=timings)
    again = school.solve_request(described)
    assert here.model_dump(mode="json", exclude=timings) == again.model_dump(mode="json", exclude=timings)


def test_school_timetablings_starting_solution_and_mode_travel_in_the_request(api):
    school = use_case_module("school_timetabling")
    request = request_of("school-timetabling")
    start = school.solve_request.__wrapped__(request.model_copy(update={"random_seed": 1}))
    # Course and slot only, and keys of another backend's own: what inject_solution reads.
    minimal = {
        "lessons": [
            {"course_id": x.course_id, "slot": {"day": x.slot.day, "period": x.slot.period}} for x in start.lessons
        ],
        "solver": "x",
    }
    resumed = school.with_initial_solution(request.model_copy(update={"time_limit_seconds": 0.0}), minimal)

    solved = school.solve_request(resumed)

    sent = api.created()[0].body["request"]
    assert [(x["course_id"], x["slot"]) for x in sent["initial_solution"]["lessons"]] == [
        (x["course_id"], x["slot"]) for x in minimal["lessons"]
    ]
    assert solved.lessons == school.solve_request.__wrapped__(resumed).lessons

    quick = request.model_copy(update={"mode": "quickstart", "solver_parameters": {"stop": {"step_limit": 200}}})
    school.solve_request(quick)
    sent = api.created()[1].body["request"]
    assert (sent["mode"], sent["solver_parameters"], sent["weights"]) == (
        "quickstart",
        {"stop": {"step_limit": 200}},
        None,
    )


# --- constraints and config as the API reads them back ------------------------------------------


def test_a_constraint_selection_arrives_as_the_same_picks(api):
    knapsack = use_case_module("knapsack")
    from optimaru.knapsack import constraints as specs

    picks = [
        specs.KnapsackCapacityCost(weight=2, level="hard"),
        specs.SelectedValueCost(exponent=2.0),
        specs.SelectedValueCost(weight=0.5, offset=3, clip=True),
    ]
    solved = knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05, constraints=picks)

    (created,) = api.created()
    assert created.body["constraints"] == [
        {"name": "knapsack_capacity_cost", "weight": 2, "level": "hard", "exponent": 1.0, "offset": 0.0, "clip": True},
        {"name": "selected_value_cost", "exponent": 2.0, "offset": 0.0, "clip": True},
        {"name": "selected_value_cost", "weight": 0.5, "exponent": 1.0, "offset": 3, "clip": True},
    ]
    ((slug, keywords),) = api.calls
    assert slug == "knapsack" and keywords["constraints"] == picks
    assert solved.score_hard == 0


def test_a_constraint_with_domain_parameters_keeps_them(api):
    module = use_case_module("employee_scheduling")
    from optimaru.employee_scheduling import constraints as specs

    request = request_of("employee-scheduling")
    picks = [*specs.get_constraints(), specs.MaxConsecutiveDaysCost(value=3, worker_indices=(0, 2))]
    module.solve_request(request, constraints=picks)

    (created,) = api.created()
    # Employee scheduling carries its selection inside the request, on the API too.
    assert set(created.body) == {"request"}
    sent = created.body["request"]["model_input"]["constraints"]
    assert len(sent) == len(picks)
    assert sent[-1]["name"] == "max_consecutive_days_cost" and sent[-1]["value"] == 3
    assert sent[-1]["worker_indices"] == [0, 2]


def test_a_request_use_case_sends_its_selection_beside_the_request(api):
    module = use_case_module("vehicle_routing")
    from optimaru.vehicle_routing.constraints import TravelTimeCost, get_constraints

    picks = [*get_constraints(), TravelTimeCost(level="medium", offset=7200)]
    module.solve_request(request_of("vehicle-routing"), constraints=picks)

    (created,) = api.created()
    assert set(created.body) == {"request", "constraints"}
    assert created.body["constraints"][-1] == {
        "name": "travel_time_cost",
        "level": "medium",
        "exponent": 1.0,
        "offset": 7200,
        "clip": True,
    }
    ((_, keywords),) = api.calls
    assert keywords["constraints"] == picks


def test_a_disruption_pick_carries_its_reference_plan_as_json(api):
    """Minimal-disruption replanning on the API: the reference plan travels inside the pick."""
    module = use_case_module("bin_packing")
    from optimaru.bin_packing.constraints import DisruptionCost, get_constraints

    problem = model_of("bin-packing")
    reference = module.solve.__wrapped__(problem, time_limit_seconds=0.1, random_seed=1)
    picks = [*get_constraints(), DisruptionCost(reference=reference, weight=1000)]
    solved = module.solve(problem, time_limit_seconds=0.2, random_seed=2, constraints=picks)

    (created,) = api.created()
    sent = next(item for item in created.body["constraints"] if item["name"] == "disruption_cost")
    assert sent["reference"] == reference.model_dump(mode="json")
    assert module.disruption(solved, reference).changed == 0


@pytest.mark.parametrize("slug", ["vehicle-routing", "employee-scheduling"])
def test_a_request_use_case_sends_the_reference_plan_of_its_disruption_pick(api, slug):
    module = use_case_module(package_of(slug))
    specs = importlib.import_module(f"optimaru.{package_of(slug)}.constraints")
    request = request_of(slug)
    reference = module.solve_request.__wrapped__(request)
    picks = [*specs.get_constraints(), specs.DisruptionCost(reference=reference, weight=1000)]
    solved = module.solve_request(request, constraints=picks)

    (created,) = api.created()
    sent = created.body.get("constraints") or created.body["request"]["model_input"]["constraints"]
    item = next(item for item in sent if item["name"] == "disruption_cost")
    assert item["reference"] == reference.model_dump(mode="json")
    assert module.disruption(request, solved, reference).changed == 0


def test_a_compiled_reference_plan_cannot_be_sent(api):
    module = use_case_module("bin_packing")
    from optimaru.bin_packing.constraints import DisruptionCost, get_constraints

    problem = model_of("bin-packing")
    picks = [*get_constraints(), DisruptionCost(reference=problem.to_core())]
    with pytest.raises(TypeError, match="cannot be sent"):
        module.solve(problem, time_limit_seconds=0.1, constraints=picks)
    assert not api.requests


def test_a_pick_added_to_the_request_in_place_is_sent_with_its_name(api):
    module = use_case_module("employee_scheduling")
    from optimaru.employee_scheduling import constraints as specs

    request = request_of("employee-scheduling")
    count = len(request.model_input.constraints)
    request.model_input.constraints.append(specs.MaxConsecutiveDaysCost(value=4))  # past pydantic

    module.solve_request(request)

    (created,) = api.created()
    sent = created.body["request"]["model_input"]["constraints"]
    assert len(sent) == count + 1 and all(item.get("name") for item in sent)
    assert (sent[-1]["name"], sent[-1]["value"]) == ("max_consecutive_days_cost", 4)


def test_free_form_solver_parameters_are_made_plain_or_refused(api):
    module = use_case_module("vehicle_routing")
    request = request_of("vehicle-routing")
    acceptor = next(
        getattr(module.AcceptorType, name)
        for name in dir(module.AcceptorType)
        if name.isupper() and getattr(module.AcceptorType, name) != module.SolverConfig().acceptance.rule
    )
    named = request.model_copy(
        update={"solver_parameters": {"stop": {"step_limit": 50}, "acceptance": {"rule": acceptor}}}
    )
    module.solve_request(named)
    (created,) = api.created()
    assert created.body["request"]["solver_parameters"] == {
        "stop": {"step_limit": 50},
        "acceptance": {"rule": acceptor.name},
    }

    # pydantic would write this limit as [0, null], which the API reads as "leave it as it is".
    endless = request.model_copy(update={"solver_parameters": {"stop": {"target_score": (0, float("-inf"))}}})
    with pytest.raises(ValueError, match="solver_parameters.*non-finite"):
        module.solve_request(endless)
    assert len(api.created()) == 1


def test_a_subclass_of_the_model_comes_back_as_one(api):
    knapsack = use_case_module("knapsack")
    problem = model_of("knapsack")

    class Rucksack(type(problem)):
        pass

    mine = Rucksack.model_validate(problem.model_dump())
    solved = knapsack.solve(mine, time_limit_seconds=0.05)
    assert type(solved) is Rucksack
    assert type(knapsack.solve.__wrapped__(mine, time_limit_seconds=0.05)) is Rucksack


@pytest.mark.parametrize("constraints", [[], ["knapsack_capacity_cost"], [object()]])
def test_a_selection_that_is_not_a_list_of_specs_is_refused(api, constraints):
    knapsack = use_case_module("knapsack")
    with pytest.raises((TypeError, ValueError), match="constraints must"):
        knapsack.solve(model_of("knapsack"), constraints=constraints)
    assert not api.requests


def test_a_config_arrives_as_the_fields_that_were_changed(api):
    module = use_case_module("quadratic_assignment")
    config = module.SolverConfig()
    acceptor = next(
        getattr(module.AcceptorType, name)
        for name in dir(module.AcceptorType)
        if name.isupper() and getattr(module.AcceptorType, name) != config.acceptance.rule
    )
    config.acceptance.rule = acceptor
    config.acceptance.simulated_annealing_starting_temperature = (0, 12.5)
    config.acceptance.late_acceptance_size = 77
    config.stop.step_limit = 100
    config.run.random_seed = 5  # the keyword below overrides it, as it does here

    module.solve(model_of("quadratic-assignment"), time_limit_seconds=30, random_seed=9, config=config)

    (created,) = api.created()
    assert created.body["config"] == {
        "stop": {"step_limit": 100},
        "acceptance": {
            "rule": acceptor.name,
            "simulated_annealing_starting_temperature": [0, 12.5],
            "late_acceptance_size": 77,
        },
        "run": {"random_seed": 5},
    }
    assert created.body["random_seed"] == 9
    ((_, keywords),) = api.calls
    rebuilt = keywords["config"]
    assert rebuilt.acceptance.rule == acceptor
    assert rebuilt.acceptance.simulated_annealing_starting_temperature == (0, 12.5)
    assert (rebuilt.acceptance.late_acceptance_size, rebuilt.stop.step_limit) == (77, 100)


@pytest.mark.parametrize("use_case", ["conference_scheduling", "flight_crew_scheduling", "sports_league_scheduling"])
def test_a_pydantic_solve_config_is_read_as_solve_reads_it(api, use_case):
    module = use_case_module(use_case)
    models = importlib.import_module(f"optimaru.{use_case}.models")
    slug = use_case.replace("_", "-")
    config = models.SolveConfig(time_limit_seconds=20, random_seed=4, stop={"step_limit": 60})

    solved = module.solve(model_of(slug), config=config)

    (created,) = api.created()
    sent = created.body["config"]
    assert (sent["stop"]["time_limit_seconds"], sent["run"]["random_seed"], sent["stop"]["step_limit"]) == (20, 4, 60)
    here = module.solve.__wrapped__(model_of(slug), config=config)
    assert solved.model_dump(mode="json") == here.model_dump(mode="json")


def test_a_dict_goes_where_solve_takes_one(api):
    module = use_case_module("flight_crew_scheduling")
    problem = model_of("flight-crew-scheduling")
    solved = module.solve(problem.model_dump(mode="json"), time_limit_seconds=0.05)
    assert type(solved) is type(problem)
    (created,) = api.created()
    assert created.body["problem"] == problem.model_dump(mode="json")


def test_a_dict_is_refused_where_solve_does_not_take_one(api):
    """Elsewhere solve() takes the model or the compiled problem, with the API on as without it."""
    knapsack = use_case_module("knapsack")
    with pytest.raises(TypeError, match="takes a KnapsackProblemModel, not a dict"):
        knapsack.solve(model_of("knapsack").model_dump(mode="json"))
    assert not api.requests


@pytest.mark.parametrize("use_case", ["conference_scheduling", "flight_crew_scheduling", "sports_league_scheduling"])
def test_a_first_feasible_limit_in_a_config_travels_as_the_keyword(api, use_case):
    """`models.SolveConfig(stop_at_first_feasible=True)` is a limit of (0, -inf), which JSON cannot carry."""
    module = use_case_module(use_case)
    models = importlib.import_module(f"optimaru.{use_case}.models")
    slug = use_case.replace("_", "-")

    solved = module.solve(model_of(slug), time_limit_seconds=5, config=models.SolveConfig(stop_at_first_feasible=True))

    (created,) = api.created()
    assert created.body["stop_at_first_feasible"] is True
    assert "best_score_limit" not in created.body.get("config", {})
    ((_, keywords),) = api.calls
    assert keywords["stop_at_first_feasible"] is True
    assert score_of(solved)


# What the real server answers to each body, as the client words it (taken from optimaru/server).
REAL_REFUSALS = (
    ({"time_limit_seconds": 0}, "time_limit_seconds: Input should be greater than 0"),
    ({"time_limit_seconds": 2e9}, "time_limit_seconds: Input should be less than or equal to 1000000000"),
    ({"parallel_solver_count": 17}, "Value error, parallel_solver_count must be between 1 and 16"),
    (
        {"config": {"parallel_solver_count": 0}},
        "Value error, config.run.parallel_solver_count must be between 1 and 16",
    ),
    (
        {"config": {"stop": {"time_limit_seconds": -1}}},
        "Value error, config.stop.time_limit_seconds must be between 0 and 1e9",
    ),
    ({"constraints": []}, "constraints: Value error, constraints must select at least one enabled constraint"),
    (
        {"constraints": [{"name": "knapsack_capacity_cost", "weight": True}]},
        "constraints.0.weight: Input should be a valid number",
    ),
    (
        {"constraints": [{"name": "knapsack_capacity_cost", "clip": None}]},
        "constraints.0.clip: Input should be a valid boolean",
    ),
    (
        {"constraints": [{"name": "knapsack_capacity_cost", "hard": True}]},
        "constraints.0: Value error, `hard` was replaced by `level`",
    ),
)


@pytest.mark.parametrize(("body", "said"), REAL_REFUSALS)
def test_the_stand_in_refuses_what_the_api_refuses(api, body, said):
    """The stand-in refuses what the API's request model refuses before a job exists, in the API's words."""
    use_case_module("knapsack")
    problem = _api._model_json(model_of("knapsack"))
    with pytest.raises(optimaru.ApiError, match="422 VALIDATION_ERROR: " + re.escape(said)):
        _api._solve_job(_api._settings(), "knapsack", {"problem": problem, **body})
    assert not api.jobs


@pytest.mark.parametrize(
    ("update", "said"),
    [
        ({"parallel_solver_count": 17}, "Value error, request.parallel_solver_count must be between 1 and 16"),
        ({"timelimit": 3}, "Value error, request.time_limit_seconds and request.timelimit are the same field"),
    ],
)
def test_the_stand_in_refuses_a_request_as_the_api_does(api, update, said):
    use_case_module("vehicle_routing")
    request = {**_api._model_json(request_of("vehicle-routing")), **update}
    with pytest.raises(optimaru.ApiError, match="422 VALIDATION_ERROR: " + re.escape(said)):
        _api._solve_job(_api._settings(), "vehicle-routing", {"request": request})


def test_a_time_limit_of_zero_travels_as_the_config_field(api):
    knapsack = use_case_module("knapsack")
    solved = knapsack.solve(model_of("knapsack"), time_limit_seconds=0)
    (created,) = api.created()
    assert "time_limit_seconds" not in created.body
    assert created.body["config"] == {"stop": {"time_limit_seconds": 0}}
    here = knapsack.solve.__wrapped__(model_of("knapsack"), time_limit_seconds=0)
    assert solved.model_dump(mode="json") == here.model_dump(mode="json")


def test_the_other_solve_keywords_travel_under_their_names(api):
    knapsack = use_case_module("knapsack")
    knapsack.solve(
        model_of("knapsack"),
        time_limit_seconds=0.05,
        parallel_solver_count=2,
        stop_at_first_feasible=True,
        full_assert=True,
    )
    (created,) = api.created()
    assert {name: created.body[name] for name in created.body if name != "problem"} == {
        "time_limit_seconds": 0.05,
        "parallel_solver_count": 2,
        "stop_at_first_feasible": True,
        "full_assert": True,
    }


def test_what_cannot_be_sent_is_refused_before_anything_is_sent(api):
    knapsack = use_case_module("knapsack")
    problem = model_of("knapsack")
    with pytest.raises(ValueError, match="on_new_best is a callback"):
        knapsack.solve(problem, on_new_best=lambda step, score: None)
    config = knapsack.SolverConfig()
    config.run.on_new_best = lambda step, score: None
    with pytest.raises(ValueError, match="on_new_best is a callback"):
        knapsack.solve(problem, config=config)
    config = knapsack.SolverConfig()
    config.stop.target_score = (-3, float("-inf"))  # not the first feasible solution, which travels as the keyword
    with pytest.raises(ValueError, match="config.stop.target_score.*non-finite.*stop_at_first_feasible=True"):
        knapsack.solve(problem, config=config)
    with pytest.raises(TypeError):
        knapsack.solve(problem, no_such_keyword=1)
    assert not api.requests


def test_a_select_callback_is_refused_before_anything_is_sent(api):
    module = use_case_module("employee_scheduling")
    with pytest.raises(ValueError, match="select cannot be sent"):
        module.solve_request(request_of("employee-scheduling"), select=lambda solutions: solutions[0])
    assert not api.requests


# --- the job, and what the API says when it says no ---------------------------------------------


def test_a_solve_waits_for_a_job_that_takes_several_looks(api):
    api.looks_while_running = 3
    knapsack = use_case_module("knapsack")
    solved = knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert solved.score_hard == 0
    looks = [r for r in api.requests if r.method == "GET" and not r.path.endswith("/result")]
    assert len(looks) == 4


def test_a_look_that_fails_is_tried_again(api):
    api.fail_looks = 2
    knapsack = use_case_module("knapsack")
    assert knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05).score_hard == 0


def test_a_throttled_look_does_not_cost_the_job(api):
    api.fail_with = (429, {"code": "RATE_LIMITED", "message": "slow down", "detail": None}, {"Retry-After": "0"})
    api.fail_looks = 3
    knapsack = use_case_module("knapsack")
    assert knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05).score_hard == 0
    assert not api.cancelled


def test_the_read_of_the_result_is_tried_again(api):
    api.fail_results = 2
    knapsack = use_case_module("knapsack")
    assert knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05).score_hard == 0
    reads = [r for r in api.requests if r.path.endswith("/result")]
    assert len(reads) == 3


def test_a_job_that_cannot_be_looked_at_is_given_up_and_cancelled(api, monkeypatch):
    monkeypatch.setattr(_api, "_POLL_PATIENCE", 0.05)
    monkeypatch.setattr(_api, "_WAIT_MARGIN", 0.05)  # the patience grows with the wait
    api.fail_looks = 10**6
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError) as raised:
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert raised.value.status == 503 and raised.value.code == "QUEUE_UNAVAILABLE"
    assert len(api.cancelled) == 1


def test_a_look_the_api_refuses_is_not_tried_again(api):
    api.fail_with = (404, {"code": "JOB_NOT_FOUND", "message": "no such job", "detail": None}, {})
    api.fail_looks = 10**6
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError) as raised:
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert raised.value.code == "JOB_NOT_FOUND"
    looks = [r for r in api.requests if r.method == "GET"]
    assert len(looks) == 1


def test_a_status_the_package_does_not_know_is_a_job_on_its_way(api):
    api.looks_while_running, api.running_as = 2, "preparing"
    knapsack = use_case_module("knapsack")
    assert knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05).score_hard == 0
    assert not api.cancelled


def test_a_job_that_does_not_finish_in_time_is_given_up_and_cancelled(api, monkeypatch):
    monkeypatch.setattr(_api, "_WAIT_MARGIN", 0.05)
    api.looks_while_running = 10**6
    knapsack = use_case_module("knapsack")
    with pytest.raises(
        optimaru.ApiError, match="did not finish within .*'running'.*cancel was sent.*longer time limit"
    ) as raised:
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert raised.value.code == "JOB_TIMEOUT"
    assert len(api.cancelled) == 1


def test_the_wait_follows_the_time_limit_of_the_call(monkeypatch):
    monkeypatch.setattr(_api, "_WAIT_MARGIN", 100.0)
    assert _api._wait_limit({"problem": {}}) == 2 * 30 + 100
    assert _api._wait_limit({"problem": {}, "time_limit_seconds": 5}) == 2 * 5 + 100
    assert _api._wait_limit({"problem": {}, "config": {"stop": {"time_limit_seconds": 7}}}) == 2 * 7 + 100
    assert _api._wait_limit({"problem": {}, "config": {"stop": {"time_limit_seconds": 0}}}) == 2 * 30 + 100
    assert _api._wait_limit({"request": {"time_limit_seconds": 4}}) == 2 * 4 + 100
    assert _api._wait_limit({"request": {"timelimit": 4, "num_workers": 3}}) == 2 * 12 + 100
    assert _api._wait_limit({"request": {"time_limit_seconds": 2, "settings": {"multi_start": 5}}}) == 2 * 10 + 100


def test_a_job_that_may_have_been_created_is_said_so(api, monkeypatch):
    def unreachable(method, url, key, body=None, *, timeout=None):
        raise optimaru.ApiError(f"could not reach the optimaru API at {url}: timed out")

    monkeypatch.setattr(_api, "_send", unreachable)
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="timed out; if the request reached the API, a solve job was created"):
        knapsack.solve(model_of("knapsack"))


def test_a_subclass_the_result_cannot_fill_is_named(api):
    knapsack = use_case_module("knapsack")
    problem = model_of("knapsack")

    from pydantic import Field

    class Labelled(type(problem)):
        label: str = Field(exclude=True)  # never sent, so the result has none

    with pytest.raises(optimaru.ApiError, match="not a Labelled: the API returns a KnapsackProblemModel"):
        knapsack.solve(Labelled.model_validate({**problem.model_dump(), "label": "mine"}), time_limit_seconds=0.05)
    # A field that is sent is a field the API's model does not take: the job says so.
    with pytest.raises(optimaru.ApiError, match="tag") as raised:
        knapsack.solve(
            type("Tagged", (type(problem),), {"__annotations__": {"tag": str}}).model_validate(
                {**problem.model_dump(), "tag": "mine"}
            )
        )
    assert raised.value.code == "JOB_FAILED"


def test_an_answer_that_is_not_json_is_not_retried(api):
    """A captive portal or a wrong host answering 200 with a page is said at once, not polled for a minute."""
    api.html_looks = 10**6
    with pytest.raises(optimaru.ApiError, match="did not answer with JSON") as raised:
        use_case_module("knapsack").solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert (raised.value.status, raised.value.code) == (None, "BAD_ANSWER")
    looks = [request for request in api.requests if request.method == "GET"]
    assert len(looks) == 1
    assert len(api.cancelled) == 1


def test_an_interrupt_while_a_look_is_retried_still_cancels_the_job(api, monkeypatch):
    api.fail_looks = 10**6
    naps = []

    def nap(seconds):
        naps.append(seconds)
        if len(naps) == 3:
            raise KeyboardInterrupt

    monkeypatch.setattr("time.sleep", nap)
    with pytest.raises(KeyboardInterrupt):
        use_case_module("knapsack").solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert len(api.cancelled) == 1


def test_the_default_time_limit_is_the_requests():
    from optimaru._models import SolveRequest

    assert _api._DEFAULT_TIME_LIMIT == SolveRequest.model_fields["time_limit_seconds"].default


def test_an_interrupted_solve_cancels_its_job(api, monkeypatch):
    api.looks_while_running = 100
    naps = []

    def nap(seconds):
        naps.append(seconds)
        if len(naps) == 3:
            raise KeyboardInterrupt

    monkeypatch.setattr("time.sleep", nap)
    knapsack = use_case_module("knapsack")
    with pytest.raises(KeyboardInterrupt):
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert len(api.cancelled) == 1
    assert next(iter(api.jobs.values()))["status"] == "cancelled"


def test_the_engine_refusing_the_input_fails_the_job_with_its_words(api):
    knapsack = use_case_module("knapsack")
    from optimaru.knapsack import constraints as specs

    with pytest.raises(optimaru.ApiError, match="no medium level") as raised:
        knapsack.solve(model_of("knapsack"), constraints=[specs.KnapsackCapacityCost(level="medium")])
    assert raised.value.code == "JOB_FAILED" and raised.value.status is None


def test_a_job_cancelled_on_the_api_is_an_error(api):
    api.end_as = ("cancelled", None)
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="cancelled") as raised:
        knapsack.solve(model_of("knapsack"))
    assert raised.value.code == "JOB_CANCELLED"


def test_a_wrong_key_is_an_api_error(api):
    optimaru.use_api("om_wrong", url=api.url)
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="401 INVALID_CREDENTIALS: the API key was not accepted") as raised:
        knapsack.solve(model_of("knapsack"))
    assert (raised.value.status, raised.value.code) == (401, "INVALID_CREDENTIALS")


def test_a_plan_limit_says_which_one(api):
    entitlements = {"plan_id": "free", "max_job_seconds": 60, "remaining_seconds": 0}
    api.refuse = (
        402,
        {
            "code": "PLAN_LIMIT_EXCEEDED",
            "message": "over the limit of the plan",
            "detail": {"reason": "quota_exceeded", "entitlements": entitlements},
        },
        {},
    )
    knapsack = use_case_module("knapsack")
    with pytest.raises(
        optimaru.ApiError, match="402 PLAN_LIMIT_EXCEEDED: the plan's included solver time is used up"
    ) as raised:
        knapsack.solve(model_of("knapsack"))
    assert raised.value.detail == {"reason": "quota_exceeded", "entitlements": entitlements}
    assert "(over the limit of the plan)" in str(raised.value)  # the API's own sentence follows


def test_too_many_jobs_at_once_says_when_to_retry(api):
    api.refuse = (
        429,
        {
            "code": "CONCURRENT_JOB_LIMIT",
            "message": "busy",
            "detail": {"reason": "concurrent_jobs", "entitlements": {}},
        },
        {"Retry-After": "7"},
    )
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="jobs running at once is reached.*retry after 7 s") as raised:
        knapsack.solve(model_of("knapsack"))
    assert (raised.value.status, raised.value.retry_after) == (429, 7.0)
    # Creating a job is not tried again: whether it was created is not known.
    assert len(api.requests) == 1


def test_a_body_the_api_does_not_take_says_where(api):
    detail = [{"type": "less_than_equal", "loc": ["body", "parallel_solver_count"], "msg": "must be between 1 and 16"}]
    api.refuse = (422, {"code": "VALIDATION_ERROR", "message": "invalid", "detail": detail}, {})
    knapsack = use_case_module("knapsack")
    with pytest.raises(
        optimaru.ApiError, match="422 VALIDATION_ERROR: parallel_solver_count: must be between 1 and 16"
    ):
        knapsack.solve(model_of("knapsack"), parallel_solver_count=99)


def test_a_use_case_the_api_does_not_serve_is_said_so(api):
    with pytest.raises(optimaru.ApiError, match="does not serve no-such-case, or the API URL is wrong") as raised:
        _api._solve_job(_api._settings(), "no-such-case", {"problem": {}})
    assert (raised.value.status, raised.value.code) == (404, "NOT_FOUND")


def test_a_time_limit_longer_than_a_job_may_run_says_so(api):
    message = "the time limit must be at most 840 s"  # the API's own sentence, which follows the hint
    api.refuse = (422, {"code": "TIME_LIMIT_TOO_LONG", "message": message, "detail": message}, {})
    with pytest.raises(optimaru.ApiError, match="longer than one job may run on this API"):
        use_case_module("knapsack").solve(model_of("knapsack"), time_limit_seconds=900)


@pytest.mark.parametrize("seed", [-1, 2**64])
def test_a_seed_the_engine_refuses_is_refused_before_a_job_exists(api, seed):
    with pytest.raises((TypeError, ValueError)):
        use_case_module("knapsack").solve(model_of("knapsack"), random_seed=seed)
    assert not api.requests


@pytest.mark.parametrize("seed", [-1, 2**64])
def test_a_seed_in_a_request_the_engine_refuses_is_refused_before_a_job_exists(api, seed):
    use_case_module("vehicle_routing")
    request = request_of("vehicle-routing").model_copy(update={"random_seed": seed})
    with pytest.raises((TypeError, ValueError)):
        use_case_module("vehicle_routing").solve_request(request)
    assert not api.requests


def test_the_seed_checked_is_the_one_employee_scheduling_solves_with(api):
    """Its request also takes the seed in its settings, which wins while the request's own was not given."""
    module = use_case_module("employee_scheduling")
    request = request_of("employee-scheduling")
    request.settings.random_seed = -1  # a supported way to set the seed after construction
    with pytest.raises((TypeError, ValueError)):
        module.solve_request(request)
    assert not api.requests
    request.settings.random_seed = 5
    module.solve_request(request)
    (created,) = api.created()
    assert created.body["request"]["random_seed"] == 5


@pytest.mark.parametrize("config", [{"stop": {"time_limit_seconds": 1}}, "fast"])
def test_a_config_of_another_type_is_refused_as_here(api, config):
    knapsack = use_case_module("knapsack")
    with pytest.raises(TypeError, match="config must be a optimaru.knapsack.SolverConfig"):
        knapsack.solve(model_of("knapsack"), config=config)
    with pytest.raises(TypeError):
        knapsack.solve.__wrapped__(model_of("knapsack"), config=config)
    assert not api.requests


@pytest.mark.parametrize(
    ("args", "keywords", "said"),
    [
        ((), {}, r"solve\(\) missing 1 required positional argument: 'problem'"),
        (("p", 5), {}, r"solve\(\) takes 1 positional argument but 2 were given"),
        ((), {"schedule": "p"}, r"solve\(\) got an unexpected keyword argument 'schedule'"),
    ],
)
def test_a_wrong_call_raises_as_the_function_does(api, args, keywords, said):
    knapsack = use_case_module("knapsack")
    with pytest.raises(TypeError, match=said):
        knapsack.solve(*args, **keywords)
    assert not api.requests


def test_a_wrong_call_never_runs_the_function_here(api, monkeypatch):
    """The message comes from a stub with the same parameters: the real function does not run."""
    knapsack = use_case_module("knapsack")
    ran = []
    monkeypatch.setattr(knapsack.solve, "__wrapped__", lambda *args, **keywords: ran.append(1))
    with pytest.raises(TypeError, match=r"solve\(\) got an unexpected keyword argument 'schedule'"):
        knapsack.solve(schedule="p")
    assert not ran and not api.requests


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_stub_has_the_parameters_of_the_entry_points(use_case):
    import inspect

    module = use_case_module(use_case)
    for function in (module.solve, module.solve_request):
        original = inspect.unwrap(function)
        stub = _api._stub(original)
        assert stub.__name__ == original.__name__
        assert [(p.name, p.kind) for p in inspect.signature(stub).parameters.values()] == [
            (p.name, p.kind) for p in inspect.signature(original).parameters.values()
        ]


def test_a_decimal_travels_as_the_number_it_is(api):
    from decimal import Decimal

    use_case_module("knapsack").solve(model_of("knapsack"), time_limit_seconds=Decimal("0.5"))
    (created,) = api.created()
    assert created.body["time_limit_seconds"] == 0.5


def test_an_answer_that_is_not_the_apis_own_is_still_an_api_error(api):
    api.refuse = (404, b"<html>not here</html>", {})
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="404: nothing is served at that address") as raised:
        knapsack.solve(model_of("knapsack"))
    assert raised.value.code is None


def test_a_redirect_is_not_followed_so_the_key_stays_with_the_api(api):
    with ApiStandIn(KEY) as elsewhere:
        # A 302 is what urllib would follow, even on a POST (as a GET, with the headers and the key).
        api.refuse = (302, {"detail": "moved"}, {"Location": f"{elsewhere.url}/api/use-cases/knapsack/solve/jobs"})
        knapsack = use_case_module("knapsack")
        with pytest.raises(
            optimaru.ApiError, match="302: the address redirects to .*the key is not sent along"
        ) as raised:
            knapsack.solve(model_of("knapsack"))
        assert raised.value.status == 302
        assert not elsewhere.requests


def test_a_job_that_points_off_the_api_is_not_followed(api):
    api.refuse = (
        202,
        {"id": "1", "status": "queued", "status_url": "https://elsewhere.example/job", "result_url": "/result"},
        {},
    )
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="did not answer with a solve job"):
        knapsack.solve(model_of("knapsack"))
    assert len(api.requests) == 1


def test_an_api_that_cannot_be_reached_is_an_api_error():
    with socket.socket() as taken:
        taken.bind(("127.0.0.1", 0))
        port = taken.getsockname()[1]
    optimaru.use_api(KEY, url=f"http://127.0.0.1:{port}")
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="could not reach the optimaru API") as raised:
        knapsack.solve(model_of("knapsack"))
    assert raised.value.status is None


def test_a_result_this_version_cannot_read_is_an_api_error(api):
    api.result = {"not": "a knapsack"}
    knapsack = use_case_module("knapsack")
    with pytest.raises(optimaru.ApiError, match="cannot read"):
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)


def test_a_non_finite_number_in_the_problem_is_refused(api):
    module = use_case_module("facility_location")
    problem = model_of("facility-location")
    problem.facilities[0].location.latitude = float("inf")
    with pytest.raises(ValueError, match="non-finite"):
        module.solve(problem)
    assert not api.requests


def test_numpy_values_travel_as_plain_numbers(api):
    numpy = pytest.importorskip("numpy")
    assert _api._plain(numpy.bool_(True), "x") is True
    assert _api._plain(numpy.int64(3), "x") == 3 and type(_api._plain(numpy.int64(3), "x")) is int
    assert _api._plain(numpy.array([1.5, 2.5]), "x") == [1.5, 2.5]
    knapsack = use_case_module("knapsack")
    from optimaru.knapsack import constraints as specs

    picks = [specs.KnapsackCapacityCost(weight=numpy.float64(2.0)), specs.SelectedValueCost(exponent=numpy.float32(2))]
    knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05, random_seed=numpy.int64(4), constraints=picks)
    (created,) = api.created()
    assert created.body["random_seed"] == 4
    assert [(item["name"], item.get("weight"), item["exponent"]) for item in created.body["constraints"]] == [
        ("knapsack_capacity_cost", 2.0, 1.0),
        ("selected_value_cost", None, 2.0),
    ]


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_config_left_at_its_defaults_sends_no_field(use_case):
    """Every field of every SolverConfig compares equal to its default, so only a changed one travels."""
    module = use_case_module(use_case)
    assert _api._config_json(module.SolverConfig()) == {}


def test_the_addresses_of_a_job_are_paths_on_the_api(monkeypatch):
    """The API may sit under a path prefix: every address of a solve is that prefix and a path."""
    sent = []

    def send(method, url, key, body=None, *, timeout=None):
        sent.append((method, url))
        if method == "POST":
            job = "/api/use-cases/knapsack/solve/jobs/1"
            return {"id": "1", "status": "succeeded", "status_url": job, "result_url": f"{job}/result"}
        return _api._model_json(model_of("knapsack"))

    monkeypatch.setattr(_api, "_send", send)
    optimaru.use_api(KEY, url="https://host.example/prefix/")
    use_case_module("knapsack").solve(model_of("knapsack"))
    assert sent == [
        ("POST", "https://host.example/prefix/api/use-cases/knapsack/solve/jobs"),
        ("GET", "https://host.example/prefix/api/use-cases/knapsack/solve/jobs/1/result"),
    ]


def test_the_first_solve_sent_to_an_api_is_logged(api, caplog):
    knapsack = use_case_module("knapsack")
    with caplog.at_level("INFO", logger="optimaru"):
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
        knapsack.solve(model_of("knapsack"), time_limit_seconds=0.05)
    assert [record.getMessage() for record in caplog.records] == [f"solving on the optimaru API at {api.url}"]


def test_container_types_with_a_quantity_come_back_as_instances(api):
    """The result of a model with container types is the one a local solve gives: the type with its
    instances, not the copies the engine solved."""
    cl = use_case_module("container_loading")
    problem = cl.models.ContainerLoadingProblemModel.model_validate(
        {
            "containers": [{"id": "box", "length": 8, "width": 4, "height": 4, "quantity": None}],
            "items": [{"id": f"c{i}", "length": 4, "width": 4, "height": 4, "rotations": "fixed"} for i in range(5)],
        }
    )
    config = cl.SolverConfig()
    config.stop.step_limit = 200
    solved = cl.solve(problem, time_limit_seconds=30, random_seed=3, config=config)
    here = cl.solve.__wrapped__(problem, time_limit_seconds=30, random_seed=3, config=config)
    assert solved.containers[0].instances and solved.containers[0].quantity is None
    assert solved.model_dump(mode="json") == here.model_dump(mode="json")
