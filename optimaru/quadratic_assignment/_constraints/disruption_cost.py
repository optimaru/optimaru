from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Facilities at another location than in a reference plan (minimal-disruption replanning). Default:
    soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `QuadraticAssignmentProblemModel` (or
    its dict), matched by location and facility id; the reference's ``assignment`` may leave locations
    out (new ones). Per location, 1 when the facility the reference put there now stands elsewhere."""

    description_en = (
        "Facilities placed at another location than in the reference plan, counted at the location they left. "
        "Facilities the reference does not place never count; 0 means every facility keeps its reference "
        "location."
    )
    description_ko = (
        "기준 계획과 다른 위치에 놓인 시설의 수입니다. 기준 계획의 위치별로 집계합니다. 기준 계획에서 배치되지 않은 "
        "시설은 세지 않으며, 0이면 모든 시설이 기준 계획의 위치에 그대로 있습니다."
    )
