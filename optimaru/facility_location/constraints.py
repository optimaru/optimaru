"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`fl.solve(problem)`) enables all three constraints at their default
weights. This module is the alternative path next to it: pick constraints, change
weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.facility_location as fl
    from optimaru.facility_location.constraints import (
        DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost, get_constraints,
    )

    fl.solve(problem, constraints=get_constraints())               # the defaults as-is
    fl.solve(problem, constraints=[                                 # picked
        FacilityCapacityCost(), DistanceFromFacilityCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``facility_capacity_cost``
is ``FacilityCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (FacilityCapacityCost 1, FacilitySetupCost 2,
               DistanceFromFacilityCost 6). The problem
               carries no weights; ``fl.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level.
- ``exponent`` sign-preserving power shaping per facility: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow
               much costlier.
- ``offset``   (keyword) shifts that shaping per facility; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a facility below the offset — an unused
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard (``FacilityCapacityCost`` by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. Distance plus its square beyond 500 m per
facility::

    fl.solve(problem, constraints=[
        FacilityCapacityCost(),
        FacilitySetupCost(),
        DistanceFromFacilityCost(),
        DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500),
    ])

``fl.constraint_costs(problem, picks)`` keys the second pick
``"distance_from_facility_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``FacilityCapacityCost`` -> ``facility_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`fl.list_constraints()`.
"""

from dataclasses import dataclass

from .._constraint import Constraint, Disruption, EnterpriseConstraint, Level, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints

__all__ = [
    "Constraint",
    "DisruptionCost",
    "DistanceFromFacilityCost",
    "FacilityCapacityCost",
    "FacilitySetupCost",
    "FacilityUtilizationBalanceCost",
    "Level",
    "MaxOpenFacilitiesCost",
    "MaxServiceDistanceCost",
    "MinOpenFacilitiesCost",
    "RequiredFacilityCost",
    "Score",
    "disruption_cost",
    "distance_from_facility_cost",
    "enterprise_constraints",
    "facility_capacity_cost",
    "facility_setup_cost",
    "facility_utilization_balance_cost",
    "get_constraints",
    "max_open_facilities_cost",
    "max_service_distance_cost",
    "min_open_facilities_cost",
    "required_facility_cost",
    "score",
]


class FacilityCapacityCost(Constraint):
    """Demand above capacity at a facility in use. Default: hard, weight 1."""

    name = "facility_capacity_cost"
    label_en = "Facility capacity"
    label_ko = "시설 용량"
    description_en = (
        "Demand assigned to a facility beyond its capacity, summed over the facilities in use. "
        "One unit of cost is one unit of demand over capacity; 0 means every facility is within its capacity."
    )
    description_ko = (
        "사용 중인 시설마다 배정된 수요 가운데 용량을 넘는 양을 모두 더합니다. "
        "초과 수요 1단위가 비용 1이며, 0이면 모든 시설이 용량 안에 있습니다."
    )


class FacilitySetupCost(Constraint):
    """Setup cost of every facility serving at least one consumer. Default: soft, weight 2.

    A step function of "is this facility used", so moving one consumer cannot
    cross it — that is why the domain carries a separate CloseFacilityMove."""

    name = "facility_setup_cost"
    label_en = "Facility setup cost"
    label_ko = "시설 개설 비용"
    description_en = (
        "The setup cost of every facility that serves at least one consumer, paid once per facility. "
        "0 means no facility is open."
    )
    description_ko = "고객을 한 명 이상 맡은 시설마다 개설 비용을 한 번씩 더합니다. 0이면 문을 연 시설이 없습니다."


class DistanceFromFacilityCost(Constraint):
    """Distance (m) from each assigned consumer to its facility. Default: soft, weight 6."""

    name = "distance_from_facility_cost"
    label_en = "Distance from facility"
    label_ko = "시설까지의 거리"
    description_en = (
        "The distance in meters from each assigned consumer to its facility, summed. "
        "0 means every assigned consumer stands at its facility."
    )
    description_ko = (
        "배정된 고객마다 담당 시설까지의 거리(미터)를 모두 더합니다. "
        "0이면 배정된 모든 고객이 담당 시설과 같은 곳에 있습니다."
    )


class DisruptionCost(Disruption):
    """Consumers served by another facility than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `FacilityLocationProblemModel` (or its
    dict), matched by consumer id, on the same facilities in the same order: per facility, the consumers
    it served in the reference that left it. Each consumer costs 1 on the soft level, where the other
    soft costs are meters and setup costs: give it a weight in those units (what keeping one consumer is
    worth), or the hard level."""

    description_en = (
        "Consumers assigned to another facility than in the reference plan, or now unassigned, counted at the "
        "facility they left. Consumers the reference does not assign never count; 0 means every consumer keeps "
        "its reference facility."
    )
    description_ko = (
        "기준 계획과 다른 시설에 배정되었거나 이제 배정되지 않은 고객의 수로, 고객이 떠난 시설에서 "
        "셉니다. 기준 계획에서 배정되지 않은 고객은 세지 않으며, 0이면 모든 고객이 기준 계획의 시설을 "
        "그대로 유지합니다."
    )


#: Ready-made default instances (``facility_capacity_cost`` is ``FacilityCapacityCost()``).
facility_capacity_cost = FacilityCapacityCost()
facility_setup_cost = FacilitySetupCost()
distance_from_facility_cost = DistanceFromFacilityCost()
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (facility_capacity_cost, facility_setup_cost, distance_from_facility_cost)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


@dataclass(frozen=True)
class MaxOpenFacilitiesCost(EnterpriseConstraint):
    """Enterprise: facilities opened beyond `value`. Default: hard, weight 1."""

    name = "max_open_facilities_cost"
    label_en = "Facilities to open"
    label_ko = "개설 시설 수"
    description_en = (
        "Facilities in use beyond value, a budget on how many sites may open. One unit of cost is one facility "
        "too many; 0 means at most value facilities serve consumers."
    )
    description_ko = (
        "value를 넘겨 사용하는 시설 수입니다. 열 수 있는 거점 수의 예산에 씁니다. 초과한 시설 하나가 비용 1이며, "
        "0이면 많아야 value개의 시설이 쓰입니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 5


@dataclass(frozen=True)
class MaxServiceDistanceCost(EnterpriseConstraint):
    """Enterprise: consumers served from too far away. Default: hard, weight 1."""

    name = "max_service_distance_cost"
    label_en = "Service distance"
    label_ko = "서비스 거리"
    description_en = (
        "Distance between a consumer and its facility beyond max_distance, a promise such as next-day delivery "
        "range. One unit of cost is one unit of distance over; 0 means every consumer is within reach."
    )
    description_ko = (
        "소비자와 그 시설 사이 거리가 max_distance를 넘는 만큼입니다. 익일 배송 범위 같은 약속에 씁니다. 초과 거리 1이 "
        "비용 1이며, 0이면 모든 소비자가 거리 안에 있습니다."
    )
    kinds = {"max_distance": "amount"}
    default_level = "hard"
    max_distance: float | None = None  # None = no limit


@dataclass(frozen=True)
class FacilityUtilizationBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of utilization across the open facilities. Default: soft, weight 1."""

    name = "facility_utilization_balance_cost"
    label_en = "Utilization balance"
    label_ko = "가동률 균형"
    description_en = (
        "The gap, in percentage points, between the most and the least utilized open facility (demand served "
        "over capacity). One unit of cost is one percentage point; 0 means every open facility is as full."
    )
    description_ko = (
        "사용 중인 시설 가운데 가동률(맡은 수요 ÷ 용량)이 가장 높은 것과 낮은 것의 차이(퍼센트포인트)입니다. 1퍼센트포인트가 "
        "비용 1이며, 0이면 사용 중인 시설의 가동률이 모두 같습니다."
    )


@dataclass(frozen=True)
class RequiredFacilityCost(EnterpriseConstraint):
    """Enterprise: listed facilities that serve no consumer. Default: hard, weight 1."""

    name = "required_facility_cost"
    label_en = "Required facilities"
    label_ko = "필수 시설"
    description_en = (
        "Facilities listed in facilities that serve no consumer: sites that are already running, or are "
        "committed, and must stay part of the network. One unit of cost is one listed facility left unused; "
        "0 means every listed facility serves at least one consumer."
    )
    description_ko = (
        "facilities에 적은 시설 가운데 어느 수요처도 맡지 않은 시설을 셉니다. 이미 운영 중이거나 약정이 있어 "
        "네트워크에 남아야 하는 거점에 씁니다. 쓰이지 않은 시설 하나가 비용 1이며, 0이면 적은 시설이 모두 "
        "수요처를 하나 이상 맡습니다."
    )
    kinds = {"facilities": "indices"}
    default_level = "hard"
    facilities: tuple[int, ...] = ()  # positions in problem.facilities


@dataclass(frozen=True)
class MinOpenFacilitiesCost(EnterpriseConstraint):
    """Enterprise: facilities in use short of `value`. Default: hard, weight 1."""

    name = "min_open_facilities_cost"
    label_en = "Minimum facilities to open"
    label_ko = "최소 개설 시설 수"
    description_en = (
        "Facilities in use short of value, a floor on how many sites open (for resilience, or coverage a "
        "contract asks for). One unit of cost is one facility too few; 0 means at least value facilities "
        "serve consumers."
    )
    description_ko = (
        "사용하는 시설 수가 value에 모자란 만큼입니다. 열어야 하는 거점 수의 하한(복원력, 계약상 거점 수)에 씁니다. "
        "모자란 시설 하나가 비용 1이며, 0이면 적어도 value개의 시설이 쓰입니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 2


max_open_facilities_cost = MaxOpenFacilitiesCost()
max_service_distance_cost = MaxServiceDistanceCost()
facility_utilization_balance_cost = FacilityUtilizationBalanceCost()
required_facility_cost = RequiredFacilityCost()
min_open_facilities_cost = MinOpenFacilitiesCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all three default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, list the others as they are::

        get_constraints([FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `fl.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each facility (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = fl.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [FacilityCapacityCost(), DistanceFromFacilityCost(weight=10)])
        score(raw, [DistanceFromFacilityCost(), DistanceFromFacilityCost(exponent=2, offset=500)])

    No solver and no search are involved. The arithmetic matches the engine —
    each facility contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per facility** before summing (the same order
    as the engine; rounding the total afterwards gives different values). A second
    pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
