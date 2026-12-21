from ..._constraint import Constraint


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
