"""The compiled decoder on problem models."""

from optimaru.semiconductor_scheduling import _assignment_models, _core


def operation_rows(problem):
    """The operation rows: (lot, route position, operation), lot order then route order."""
    return [(lot, index, operation) for lot in problem.lots for index, operation in enumerate(lot.operations)]


def construct(problem, choices: list[int], ranks: list[int]):
    """Decode (choices, ranks) into a list of `models.AssignmentModel`."""
    core = problem.to_core()
    return _assignment_models(core, _core.decode(core, choices, ranks))


def seed_state(problem, choices: list[int]) -> tuple[list[int], list[int]]:
    """``problem.assignments`` as a (choices, ranks) search state."""
    selected, ranks = _core.seed_state(problem.to_core(), choices)
    return list(selected), list(ranks)
