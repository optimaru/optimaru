from ..._constraint import Constraint


class FlowDistanceCost(Constraint):
    """Flow between facilities times the distance between their locations. Default: soft, weight 1."""

    name = "flow_distance_cost"
    label_en = "Flow-distance cost"
    label_ko = "흐름-거리 비용"
    description_en = (
        "The quadratic objective: for every ordered pair of facilities, the flow between them times the "
        "distance between their locations, summed. One unit of cost is one unit of flow carried over one unit "
        "of distance; 0 means no flow travels any distance."
    )
    description_ko = (
        "이차 목적 함수입니다. 순서가 있는 모든 시설 쌍에 대해 두 시설 사이의 흐름과 두 시설이 놓인 위치 사이의 "
        "거리를 곱해 더합니다. 흐름 1단위가 거리 1단위를 이동할 때마다 비용 1이며, 0이면 어떤 흐름도 거리를 "
        "이동하지 않습니다."
    )
