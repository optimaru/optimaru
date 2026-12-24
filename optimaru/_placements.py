"""Recommend and explain placements: the Python side every use case shares.

``<package>.recommend_placements(solution, target, top=5, constraints=None)`` and
``<package>.explain_placements(solution, constraints=None)`` are compiled into every use
case's ``_core`` (``core/optimaru/python/placement_binding.hpp``) and, like
``constraint_costs``, score locally on the default constraints or the picks and change
nothing: they are never sent to the optimaru API. A package whose functions also take its
pydantic model wraps them with `wrap`; the request helpers of vehicle routing and employee
scheduling turn the rows into plain JSON values with `as_json`. The row shapes are in
docs/use-cases/README.md ("Recommend and explain placements").
"""

from collections.abc import Callable
from typing import Any

from pydantic import BaseModel

__all__ = ["EXPLAIN_DOC", "RECOMMEND_DOC", "as_json", "unplaced_reasons", "wrap"]

RECOMMEND_DOC = """The best ``top`` places for one element or entity, best first. Read-only.

``target`` is the id of what to place (the rows' ``"id"``). Each row is a dict: where
(``"list"`` and ``"positions"`` in a sequence-shaped use case, ``"value"`` in an
assignment-shaped one), ``"score"`` (the solution's score with it placed there),
``"score_change"`` (that score minus the current one, level by level, most important
first) and ``"constraints"`` (every constraint whose weighted total changes: ``"name"``,
``"label"``, ``"level"``, ``"before"``, ``"after"`` and ``"change"``, in units of its level,
positive = penalizing). A placed element or entity is taken out first, so its own place is
among the rows, at a change of zero. ``constraints`` picks the cost function as for
``solve``; None scores the default constraints, as ``constraint_costs`` does.
"""

EXPLAIN_DOC = """What each placed element or entity costs, by constraint, and what keeps the others out.

Returns ``{"score", "change", "placed", "unplaced", "skipped"}``. ``"change"`` says what a
placed row measures: ``"unassign"`` (sequence shape: the element taken out, to the
unassigned pool where the use case has one) or ``"reassign"`` (assignment shape: the
entity moved to its best other value, ``"alternative"``). A ``"placed"`` row carries where
it is (``"list"`` and ``"positions"``, or ``"value"``), ``"score"``, ``"score_change"``
and ``"constraints"`` as `recommend_placements` reports them, ranked best change first:
the first rows are the ones the score gains most from taking out or moving. An
``"unplaced"`` row carries its ``"best"`` place, the same score fields, and ``"blocked_by"``:
the constraints whose total gets worse there, hard first. ``"skipped"`` lists the ids not
analysed on their own and why. Read-only; ``constraints`` as for `recommend_placements`.
"""


def wrap(core_of: Callable[[Any], Any], recommend: Callable[..., Any], explain: Callable[..., Any], module: str):
    """``recommend_placements`` and ``explain_placements`` that also take the use case's model.

    ``core_of(problem)`` is the package's engine object for a model or the engine object
    itself; ``recommend`` and ``explain`` are the ``_core`` functions; ``module`` is the
    package the two functions are documented in.
    """

    def recommend_placements(problem, target, top: int = 5, constraints=None) -> list[dict[str, Any]]:
        return recommend(core_of(problem), target, top=top, constraints=constraints)

    def explain_placements(problem, constraints=None) -> dict[str, Any]:
        return explain(core_of(problem), constraints=constraints)

    recommend_placements.__doc__ = RECOMMEND_DOC
    explain_placements.__doc__ = EXPLAIN_DOC
    recommend_placements.__module__ = explain_placements.__module__ = module
    return recommend_placements, explain_placements


def _level(row: dict[str, Any], name: str) -> str:
    """The level of the constraint `name` in an explain row."""
    return next(c["level"] for c in row["constraints"] if c["name"] == name)


def unplaced_reasons(explain: Callable[..., Any], all_placed: Callable[[Any], bool], module: str, what: str):
    """``unassigned_reasons`` of a use case with an unassigned pool: why each one is left out.

    ``explain`` is the package's ``explain_placements``, ``all_placed(plan)`` says whether
    every element is in a list (then there is nothing to explain, and the rows of the placed
    ones are not computed for nothing), ``module`` is the package the function is documented
    in and ``what`` the plural of what its ids name ("visits", "requests").
    """

    def unassigned_reasons(plan, constraints=None) -> dict[str, list[str] | None]:
        if isinstance(plan, BaseModel):
            raise TypeError(
                f"{module}.unassigned_reasons() reads a compiled plan, not a {type(plan).__name__}: "
                "with_initial_solution(request, solution) puts a solution on its request, and "
                f"{module}.models.to_plan(request.model_input) builds the plan"
            )
        if all_placed(plan):
            return {}
        rows = explain(plan, constraints=constraints)["unplaced"]
        return {
            # No score: no place was found at all, which is another answer than "nothing in the way".
            row["id"]: None
            if row["score"] is None
            else [name for name in row["blocked_by"] if _level(row, name) != "soft"]
            for row in rows
        }

    unassigned_reasons.__doc__ = f"""Why each unassigned one of the {what} is left out: the rules in its way.

    ``{{id: [constraint name, ...]}}`` over the unassigned {what} of a solved (or partial) plan:
    the hard and medium constraints that get worse at its best place, the hardest and the
    largest first, as `explain_placements` finds them (the hard and medium part of the
    ``"blocked_by"`` of its ``"unplaced"`` rows, which also carry that place and the amounts).
    A demand above every capacity reads ``["vehicle_capacity_cost"]``, a window no vehicle
    reaches in time ``["max_end_time_cost"]``; a rule picked on the medium level is named
    too, since it is what the unassigned penalty is weighed against. An empty list means only
    soft costs stand against it: it fits, and it costs more to serve than to leave, or the
    search stopped before it was placed. None means there is no place to try at all (a plan
    without vehicles, say). One of a group of several is not listed: its group moves together
    (`explain_placements` names it under ``"skipped"``). Read-only; ``constraints`` as for
    ``solve``. It runs the whole of `explain_placements`, so on a large plan it costs what
    that costs.
    """
    unassigned_reasons.__module__ = module
    return unassigned_reasons


def as_json(value: Any) -> Any:
    """Rows as plain JSON values: a score becomes its string, a tuple a list."""
    if isinstance(value, dict):
        return {key: as_json(item) for key, item in value.items()}
    if isinstance(value, (list, tuple)):
        return [as_json(item) for item in value]
    if value is None or isinstance(value, (bool, int, float, str)):
        return value
    return str(value)
