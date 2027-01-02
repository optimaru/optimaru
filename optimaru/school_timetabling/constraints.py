"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `st.solve(table)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.school_timetabling as st
    from optimaru.school_timetabling.constraints import ClassConflictCost, TeacherGapCost, get_constraints

    picks = [TeacherGapCost(weight=40) if c.name == "teacher_gap_cost" else c for c in get_constraints()]
    st.solve(table, constraints=picks)                                             # one default changed
    st.solve(table, constraints=[ClassConflictCost(), TeacherGapCost(weight=40)])  # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`st.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a time slot for
ClassConflictCost, TeacherConflictCost, DisallowedSlotCost, RoomCapacityCost, AvoidedPeriodCost and
NonPreferredPeriodCost; the others have one total. FixedSlotsCost and ParallelGroupsCost are always 0 and stay
hard.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Teacher gaps
plus their square beyond three a week::

    st.solve(table, constraints=[
        *get_constraints(),
        TeacherGapCost(weight=1, exponent=2, offset=3),
    ])

``st.constraint_costs(table, picks)`` keys the second pick ``"teacher_gap_cost#2"``. The names are also the keys
of ``Timetable.penalties`` and of a request's ``weights``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs
from ._core import canon, constraint_info

# Every spec class and its ready-made instance (``unassigned_lessons_cost`` is ``UnassignedLessonsCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

# isort: on

adopt_spec_classes(globals())

__all__ = ["UNASSIGNED_LESSONS_SOFT_WEIGHT", "Constraint", "Level", "Score", "default_weights", "enterprise_constraints", "get_constraints", "list_constraints", "score", "soft_specs", "spec_named"]
__all__ += _catalog.__all__

#: The recommended weight of a soft ``unassigned_lessons_cost`` (partial timetabling): the price of one unplaced
#: period, well above every other soft cost, so that every period that fits is placed. ``weight=None`` is still
#: 1 on either level::
#:
#:     UnassignedLessonsCost(level="soft", weight=UNASSIGNED_LESSONS_SOFT_WEIGHT)
UNASSIGNED_LESSONS_SOFT_WEIGHT: float = float(canon.UNASSIGNED_LESSONS_SOFT_WEIGHT)


def list_constraints() -> list[str]:
    """Every constraint name a selection accepts, in catalog order."""
    return list(canon.CONSTRAINT_NAMES)


_SPEC_BY_NAME: dict[str, type[Constraint]] = {type(spec).name: type(spec) for spec in _catalog.DEFAULTS}


def soft_specs() -> tuple[type[Constraint], ...]:
    """The spec classes that are soft by default, in catalog order, read from ``constraint_info()``. Without
    `DisruptionCost`, which is in no default set.
    """
    return tuple(_SPEC_BY_NAME[row.name] for row in _objective_rows())


def default_weights() -> dict[str, float]:
    """Soft constraint name -> its default weight, from ``constraint_info()``."""
    return {row.name: row.default_weight for row in _objective_rows()}


def _objective_rows() -> list:
    """The soft rows of ``constraint_info()`` in the default set (without `disruption_cost`)."""
    return [row for row in constraint_info() if row.default_level == "soft" and row.name in _SPEC_BY_NAME]


def spec_named(name: str, *, weight=None, level=None, exponent=1.0, offset=0.0, clip=True) -> Constraint:
    """The spec of the constraint ``name`` with these knobs; unknown names raise ValueError."""
    spec_class = _SPEC_BY_NAME.get(name) or {type(spec).name: type(spec) for spec in enterprise_constraints()}.get(name)
    if spec_class is None:
        raise ValueError(f"unknown constraint name: {name!r} (see list_constraints())")
    return spec_class(weight=weight, level=level, exponent=exponent, offset=offset, clip=clip)


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function as a list of specs: None = the default set, in list_constraints() order; a list replaces
    it::

        st.DecomposedCalculator(get_constraints())             # the defaults
        st.DecomposedCalculator(get_constraints([              # pick and choose
            ClassConflictCost(), TeacherGapCost(weight=40),
        ]))

    An empty list raises ValueError. A constraint listed several times is scored once per pick.
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `st.constraint_costs(table)` returns. Fetch it once and rescore it with other weights::

        raw = st.constraint_costs(table)
        score(raw)                                              # default set
        score(raw, [*get_constraints(), TeacherGapCost(exponent=2, offset=3)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
