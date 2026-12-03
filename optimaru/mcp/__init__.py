"""An MCP server that lets an AI assistant use optimaru: ``pip install "optimaru[mcp]"``.

Run it as ``python -m optimaru.mcp`` or ``optimaru-mcp``; it speaks MCP over stdio, so an MCP
client starts it as a subprocess. It is built on the official MCP Python SDK (the ``mcp``
package, which only this module imports) and offers six tools:

- ``list_use_cases``: the 24 use cases, with what each one decides and the shape of its input;
- ``describe_use_case``: a use case's constraints (name, default level and weight, label,
  description), its Enterprise constraints (solved on the optimaru API only) and the JSON schema of the problem or request that ``solve`` takes;
- ``solve``: solve that JSON, on this machine or, when ``OPTIMARU_API_KEY`` is set, on the
  optimaru API (the package's own `optimaru.use_api` path), and return the solution's JSON;
- ``score_solution``: the score of a solution and the raw cost of each constraint, without solving;
- ``recommend``: the best places for one element of a solution (a visit, a shift, an item), each
  with its score and the change of every constraint;
- ``explain``: what each placed element costs, by constraint, and what keeps the unplaced ones out.

The tools read and compute; none writes a file or keeps state between calls. A solve is bounded:
its time limit is at most ``OPTIMARU_MCP_MAX_SECONDS`` (60 by default), it runs one search
start, solves run one at a time (a second waits for the first), and the request use cases' ``full_assert`` (a slow debugging check) is turned off.

The tool functions are plain Python functions here as well, for use and for tests without an
MCP client.
"""

from __future__ import annotations

import ast
import dataclasses
import functools
import importlib
import inspect
import os
import re
import threading
import typing
from pathlib import Path
from typing import Any

from .._solve import compile_references

__all__ = [
    "MAX_ROWS",
    "MAX_SECONDS_VARIABLE",
    "create_server",
    "describe_use_case",
    "explain",
    "list_use_cases",
    "main",
    "max_seconds",
    "recommend",
    "score_solution",
    "solve",
]

#: The environment variable that caps the time limit of one solve, in seconds.
MAX_SECONDS_VARIABLE = "OPTIMARU_MCP_MAX_SECONDS"
_DEFAULT_MAX_SECONDS = 60.0
_DEFAULT_SECONDS = 10.0
#: The most rows recommend returns, and explain per list (placed, unplaced, skipped).
MAX_ROWS = 50
_PACKAGE = Path(__file__).resolve().parent.parent
# One solve (or recommend / explain) at a time: the SDK runs tools in worker threads, and the cap
# is meant for the machine.
_SOLVING = threading.Lock()
_FAMILIES = {
    "Routing and logistics": ("vehicle_routing", "pickup_delivery", "order_picking", "facility_location"),
    "Scheduling": (
        "employee_scheduling",
        "flight_crew_scheduling",
        "maintenance_scheduling",
        "project_job_scheduling",
        "semiconductor_scheduling",
        "food_packaging",
        "task_assigning",
        "meeting_scheduling",
    ),
    "Timetabling": (
        "school_timetabling",
        "conference_scheduling",
        "sports_league_scheduling",
        "tournament_scheduling",
    ),
    "Allocation and packing": (
        "bed_allocation",
        "bin_packing",
        "box_sizing",
        "container_loading",
        "knapsack",
        "assembly_line_balancing",
        "quadratic_assignment",
        "max_cut",
    ),
}
_INSTRUCTIONS = (
    "optimaru solves routing, scheduling, timetabling and packing problems. Call list_use_cases to find "
    "the use case that fits, describe_use_case for its input schema and constraints, then solve with a "
    "problem that follows the schema. A solution's score is hard/[medium/]soft: hard 0 means every hard "
    "constraint holds; higher is better on every level. score_solution re-scores a solution, for "
    "instance one a person edited, and lists the raw cost of every constraint. recommend ranks the "
    "places of one element of a solution (where could this visit or shift go?) and explain says what "
    "each placed element costs and what keeps each unplaced one out, constraint by constraint."
)


def max_seconds() -> float:
    """The longest time limit a solve may have: ``OPTIMARU_MCP_MAX_SECONDS``, or 60."""
    raw = os.environ.get(MAX_SECONDS_VARIABLE, "").strip()
    if not raw:
        return _DEFAULT_MAX_SECONDS
    try:
        value = float(raw)
    except ValueError:
        raise ValueError(f"{MAX_SECONDS_VARIABLE} must be a number of seconds, not {raw!r}") from None
    if not value > 0 or value != value or value == float("inf"):
        raise ValueError(f"{MAX_SECONDS_VARIABLE} must be a positive, finite number of seconds, not {raw!r}")
    return value


def _use_cases() -> list[str]:
    return sorted(path.parent.name for path in _PACKAGE.glob("*/_core.pyi"))


def _package_name(use_case: str) -> str:
    """The subpackage name of a use case given as ``vehicle_routing`` or ``vehicle-routing``."""
    name = str(use_case).strip().replace("-", "_")
    if name not in _use_cases():
        raise ValueError(f"unknown use case {use_case!r}; list_use_cases names them")
    return name


def _summary(use_case: str) -> str:
    """The first sentence of the second paragraph of the use case's docstring (the first is its title)."""
    tree = ast.parse((_PACKAGE / use_case / "__init__.py").read_text(encoding="utf-8"))
    paragraphs = [" ".join(p.split()) for p in (ast.get_docstring(tree) or "").split("\n\n") if p.strip()]
    text = paragraphs[1] if len(paragraphs) > 1 else (paragraphs[0] if paragraphs else "")
    return re.split(r"(?<=[.:])\s", text, maxsplit=1)[0].rstrip(".:") + "."


def _modules(use_case: str) -> tuple[Any, Any]:
    package = importlib.import_module(f"optimaru.{use_case}")
    return package, importlib.import_module(f"optimaru.{use_case}.models")


def _input(use_case: str) -> tuple[str, type]:
    """("problem", the pydantic problem model) or ("request", the pydantic request model)."""
    package, models = _modules(use_case)
    model = getattr(package.solve, "problem_model", None)
    if model is not None:
        return "problem", model
    hints = typing.get_type_hints(models.solve_request)
    first = next(iter(inspect.signature(models.solve_request).parameters))
    return "request", hints[first]


def list_use_cases() -> list[dict[str, Any]]:
    """Every use case optimaru solves: its name, family and what it decides.

    Pass a name to describe_use_case for its constraints and the JSON schema of its input.
    """
    family = {name: group for group, names in _FAMILIES.items() for name in names}
    return [
        {
            "use_case": name,
            "family": family.get(name, "Other"),
            "summary": _summary(name),
        }
        for name in _use_cases()
    ]


def describe_use_case(use_case: str) -> dict[str, Any]:
    """A use case's constraints and the JSON schema of the input that solve takes.

    ``input_kind`` is "problem" (a problem model, returned solved with its score fields) or
    "request" (a request with its own settings, answered with a response model).
    ``constraints`` lists each constraint the use case has: its name, default level and weight,
    whether it is on by default, whether its level can change, whether it is a reward, and its
    label and description. A ``constraints`` list on solve or score_solution picks them by name.
    ``enterprise_constraints`` lists the use case's Enterprise constraints (name, default level
    and weight, parameters with their defaults, label, description): picked the same way, they
    are solved only on the optimaru API by an account with the Enterprise edition.
    """
    name = _package_name(use_case)
    package, _ = _modules(name)
    kind, model = _input(name)
    specs = importlib.import_module(f"optimaru.{name}.constraints")
    labels = {
        spec.name: (getattr(spec, "label_en", ""), getattr(spec, "description_en", ""))
        for spec in vars(specs).values()
        if isinstance(spec, type) and issubclass(spec, specs.Constraint) and getattr(spec, "name", "")
    }
    labels.update(
        {
            spec.name: (spec.label_en, spec.description_en)
            for spec in vars(specs).values()
            if isinstance(spec, specs.Constraint) and spec.name
        }
    )
    constraints = []
    for row in package.constraint_info():
        label, description = labels.get(row.name, ("", ""))
        constraints.append({**row._asdict(), "label": label, "description": description})
    enterprise = [
        {
            "name": spec.name,
            "default_level": spec.default_level,
            "default_weight": spec.default_weight,
            "parameters": spec.params(),
            "label": spec.label_en,
            "description": spec.description_en,
        }
        for spec in getattr(specs, "enterprise_constraints", list)()
    ]
    return {
        "use_case": name,
        "summary": _summary(name),
        "input_kind": kind,
        "input_model": model.__name__,
        "input_schema": model.model_json_schema(),
        "constraints": constraints,
        "enterprise_constraints": enterprise,
        "constraint_settings": (
            'Each pick is {"name": <constraint>, "weight": <number>, "level": "hard"|"medium"|"soft", '
            '"exponent": <number>, "offset": <number>, "clip": <bool>}; every field but the name is optional '
            "and defaults to the constraint's own. A pick list replaces the default set, so list every "
            "constraint that should count. disruption_cost (in no default set) also takes "
            '"reference": <an earlier solution of this input, as JSON>, and keeps the new plan close to it. '
            "An Enterprise constraint (enterprise_constraints, picked the same way, its parameters as further "
            "fields) is solved only on the optimaru API by an account with the Enterprise edition; on this "
            "machine a pick of one is refused."
        ),
    }


def _picks(use_case: str, items: list[dict[str, Any]] | None) -> list[Any] | None:
    """Constraint specs from JSON picks: the default spec of each name, with the pick's fields."""
    if items is None:
        return None
    module = importlib.import_module(f"optimaru.{use_case}.constraints")
    defaults = {
        spec.name: spec
        for spec in vars(module).values()
        if not isinstance(spec, type) and isinstance(spec, module.Constraint) and spec.name
    }
    if not items:
        raise ValueError("constraints must not be empty: leave it out for the default set")
    picks = []
    for item in items:
        if not isinstance(item, dict) or not isinstance(item.get("name"), str):
            raise ValueError(f'a constraint pick is an object with a "name", not {item!r}')
        if item["name"] not in defaults:
            raise ValueError(f"unknown constraint {item['name']!r} for {use_case}; describe_use_case lists them")
        fields = {key: value for key, value in item.items() if key != "name" and value is not None}
        known = {field.name for field in dataclasses.fields(defaults[item["name"]])}
        if unknown := sorted(fields.keys() - known):
            raise ValueError(f"constraint {item['name']!r} has no setting {unknown}")
        picks.append(dataclasses.replace(defaults[item["name"]], **fields))
    return picks


def _seconds(time_limit_seconds: float | None) -> float:
    cap = max_seconds()
    seconds = _DEFAULT_SECONDS if time_limit_seconds is None else float(time_limit_seconds)
    if not seconds > 0 or seconds == float("inf"):
        raise ValueError(f"time_limit_seconds must be a positive number, not {time_limit_seconds!r}")
    return min(seconds, cap)


def _where() -> str:
    from .. import _api

    return "optimaru API" if _api._api_on() else "this machine"


def solve(
    use_case: str,
    problem: dict[str, Any],
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    constraints: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """Solve a problem of one use case and return the solution as JSON.

    ``problem`` follows the ``input_schema`` describe_use_case gives. ``time_limit_seconds``
    (10 by default) is capped by the server's limit; a request's own time limit, worker count and
    debugging check are replaced by this solve's. ``constraints`` picks and reweights the
    constraints (see describe_use_case); left out, the use case's defaults apply. The solve runs on
    the optimaru API when the server has ``OPTIMARU_API_KEY`` set, on the server's machine otherwise.
    """
    name = _package_name(use_case)
    package, models = _modules(name)
    kind, model = _input(name)
    seconds = _seconds(time_limit_seconds)
    picks = _picks(name, constraints)
    with _SOLVING:
        solved = _solve(package, models, kind, model, problem, seconds, random_seed, picks)
    return {
        "use_case": name,
        "solved_on": _where(),
        "time_limit_seconds": seconds,
        "solution": solved.model_dump(mode="json"),
    }


def _solve(
    package: Any, models: Any, kind: str, model: type, problem: Any, seconds: float, seed: Any, picks: Any
) -> Any:
    if kind == "problem":
        return package.solve(
            model.model_validate(problem),
            time_limit_seconds=seconds,
            random_seed=seed,
            constraints=picks,
        )
    data = model.model_validate(problem).model_dump()
    data.update(time_limit_seconds=seconds, parallel_solver_count=1, full_assert=False)
    if seed is not None:
        data["random_seed"] = seed
    if isinstance(data.get("settings"), dict) and "multi_start" in data["settings"]:
        data["settings"]["multi_start"] = 1  # employee scheduling's further starts
    return models.solve_request(model.model_validate(data), constraints=picks)


def _compiled(use_case: str, solution: dict[str, Any], request: dict[str, Any] | None, picks: Any) -> tuple[Any, Any]:
    """The compiled problem of a solution, with the solution's assignment on it, and the picks to score with.

    A request that carries its own constraints (employee scheduling's ``model_input.constraints``)
    is scored with them unless `picks` are given; one whose scoring the compiled problem cannot
    carry (school timetabling's ``weights`` or quickstart mode) is refused without picks.
    """
    package, models = _modules(use_case)
    kind, model = _input(use_case)
    if kind == "problem":
        if request is not None:
            raise ValueError(f"{use_case} takes the solved problem alone as the solution; leave request out")
        problem = model.model_validate(solution)
        # A disruption_cost pick's reference (an earlier solution, as JSON) read onto this problem.
        picks = compile_references(picks, lambda plan: models.disruption_reference(problem, plan))
        return problem.to_core(), picks
    if request is None:
        raise ValueError(f"{use_case} scores a solution against its request: pass the request too")
    asked = model.model_validate(request)
    picks = compile_references(picks, lambda plan: models.disruption_reference(asked, plan))
    seeded = models.with_initial_solution(asked, solution)
    if use_case in ("vehicle_routing", "pickup_delivery"):
        return models.to_plan(seeded.model_input), picks
    if use_case == "order_picking":
        return models.to_solution(seeded), picks
    if use_case == "employee_scheduling":
        if picks is None:
            picks = compile_references(
                models._constraint_specs(seeded.model_input.constraints),
                lambda plan: models.disruption_reference(asked, plan),
            )
        return models.to_schedule(seeded.model_input), picks
    if use_case == "school_timetabling":
        from ..school_timetabling import convert

        if seeded.mode != "canonical":
            raise ValueError(f"only the canonical school timetabling model is scored, not mode={seeded.mode!r}")
        if seeded.weights is not None and picks is None:
            raise ValueError("this request sets weights: pass the same costs as constraints")

        converted = convert.convert_problem(seeded.model_input.model_dump(mode="json", exclude_none=True))
        convert.inject_solution(converted, seeded.initial_solution.model_dump(mode="json")["lessons"])
        return converted.table, picks
    raise ValueError(f"cannot read a solution of {use_case}")


def score_solution(
    use_case: str,
    solution: dict[str, Any],
    request: dict[str, Any] | None = None,
    constraints: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """Score a solution without solving: its total score and the raw cost of every constraint.

    For a use case whose input is a problem, ``solution`` is the solved problem (the
    ``solution`` that solve returned, or an edited copy) and ``request`` is left out. For a
    request use case, ``solution`` is the response and ``request`` the request it answers.
    ``constraints`` picks the constraints to score, as on solve. ``score`` is the engine's two
    levels (hard, soft; a medium level is folded in the use case's way); ``constraints`` gives
    each pick's level, weight, total raw cost and how many units (vehicles, shifts, ...) have one.
    """
    name = _package_name(use_case)
    package, _ = _modules(name)
    specs = importlib.import_module(f"optimaru.{name}.constraints")
    core, picks = _compiled(name, solution, request, _picks(name, constraints))
    costs = package.constraint_costs(core, picks)
    total = specs.score(costs, picks)
    rows = []
    for key, entry in costs.items():
        raw = entry.get("costs", [])
        values = list(raw.values()) if isinstance(raw, dict) else list(raw)
        rows.append(
            {
                "key": key,
                "name": entry.get("name", key),
                "level": entry.get("level"),
                "weight": entry.get("weight"),
                "reward": entry.get("reward"),
                "raw_total": sum(values),
                "units": len(values),
                "units_with_cost": sum(1 for value in values if value),
            }
        )
    return {"use_case": name, "score": {"hard": total.hard, "soft": total.soft}, "constraints": rows}


def _rows(top: int | None, default: int) -> int:
    rows = default if top is None else top
    if isinstance(rows, bool) or not isinstance(rows, int) or rows < 1:
        raise ValueError(f"top must be a positive whole number, not {top!r}")
    return min(rows, MAX_ROWS)


def _placement_input(
    use_case: str, solution: dict[str, Any], request: dict[str, Any] | None, constraints: Any
) -> tuple[str, Any, Any, Any]:
    """The use case, its package, the compiled solution and the picks recommend and explain score."""
    name = _package_name(use_case)
    package, models = _modules(name)
    core, picks = _compiled(name, solution, request, _picks(name, constraints))
    if name == "vehicle_routing":
        # As recommend_request does: refuse picks that leave out a limit the request sets.
        _, model = _input(name)
        picks = models._scoring_constraints(model.model_validate(request), core, picks)
    return name, package, core, picks


def recommend(
    use_case: str,
    solution: dict[str, Any],
    target: Any,
    request: dict[str, Any] | None = None,
    top: int | None = None,
    constraints: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """The best places for one element of a solution, best first, without solving.

    ``solution`` and ``request`` are read as score_solution reads them. ``target`` is the id of
    what is placed: a visit, a shift, an item (``recommend`` refuses an id that is not one); a
    school timetabling lesson is ``<course id or parallel group>#<k>``, as explain lists it.
    Semiconductor scheduling is refused (its values are decode priorities, not places). ``top`` rows (5 by default, at most 50) come back, each with where (``list`` and
    ``positions`` for a route or sequence, ``value`` for an assignment), the ``score`` there, the
    ``score_change`` from the current score (level by level, most important first; positive is
    better) and ``constraints``: every constraint whose total changes, with ``before``, ``after``
    and ``change`` (positive = more penalty). The element's current place is among the rows at a
    change of zero. Nothing is changed.
    """
    name, package, core, picks = _placement_input(use_case, solution, request, constraints)
    from .._placements import as_json

    top = _rows(top, 5)
    with _SOLVING:
        rows = package.recommend_placements(core, target, top=top, constraints=picks)
    return {"use_case": name, "target": target, "rows": as_json(rows)}


def explain(
    use_case: str,
    solution: dict[str, Any],
    request: dict[str, Any] | None = None,
    top: int | None = None,
    constraints: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """What each placed element of a solution costs, and what keeps each unplaced one out.

    ``solution`` and ``request`` are read as score_solution reads them. ``placed`` rows are the
    solution with that element taken out (``change`` "unassign", for routes and sequences) or moved
    to its best other value (``change`` "reassign", with the value as ``alternative``), the best
    change first: the elements the score gains most from moving lead. ``unplaced`` rows carry the
    element's ``best`` place and ``blocked_by``, the constraints that get worse there, hard first.
    ``skipped`` lists the ids not analysed alone, with the reason. Each list is cut to ``top`` rows
    (20 by default, at most 50); ``counts`` gives the full lengths. Semiconductor scheduling is
    refused. Nothing is changed; calls run one at a time, as solves do.
    """
    name, package, core, picks = _placement_input(use_case, solution, request, constraints)
    from .._placements import as_json

    rows = _rows(top, 20)
    with _SOLVING:
        report = as_json(package.explain_placements(core, constraints=picks))
    counts = {key: len(report[key]) for key in ("placed", "unplaced", "skipped")}
    for key in counts:
        report[key] = report[key][:rows]
    return {"use_case": name, **report, "counts": counts}


def create_server() -> Any:
    """The MCP server with the six tools, on the official MCP Python SDK (``pip install "optimaru[mcp]"``)."""
    try:
        from mcp.server.mcpserver import MCPServer
        from mcp.server.mcpserver.exceptions import ToolError
        from mcp.types import ToolAnnotations
    except ImportError as error:
        raise ImportError(
            'the optimaru MCP server needs the MCP Python SDK 2.x: pip install "optimaru[mcp]"'
        ) from error
    from .. import __version__
    from .._api import ApiError

    def reported(tool: Any) -> Any:
        """`tool`, with what a bad input or the API raises passed to the client as its message."""

        @functools.wraps(tool)
        def call(*args: Any, **keywords: Any) -> Any:
            try:
                return tool(*args, **keywords)
            except (
                ValueError,
                TypeError,
                NotImplementedError,
                ApiError,
            ) as error:  # pydantic's ValidationError is a ValueError
                raise ToolError(f"{type(error).__name__}: {error}") from error

        return call

    server = MCPServer("optimaru", instructions=_INSTRUCTIONS, version=__version__)
    local = ToolAnnotations(read_only_hint=True, destructive_hint=False, idempotent_hint=True, open_world_hint=False)
    for tool in (list_use_cases, describe_use_case, score_solution, recommend, explain):
        server.tool(annotations=local)(reported(tool))
    # A solve may go to the optimaru API, and its result depends on the time it gets.
    remote = ToolAnnotations(read_only_hint=True, destructive_hint=False, idempotent_hint=False, open_world_hint=True)
    server.tool(annotations=remote)(reported(solve))
    return server


def main() -> None:
    """Run the server on stdio (``python -m optimaru.mcp``, ``optimaru-mcp``)."""
    import sys

    try:
        max_seconds()  # a bad cap fails at start, not at the first solve
        server = create_server()
    except (ImportError, ValueError) as error:
        sys.exit(f"optimaru-mcp: {error}")
    server.run("stdio")
