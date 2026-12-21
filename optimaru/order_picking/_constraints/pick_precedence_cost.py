from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PickPrecedenceCost(EnterpriseConstraint):
    """Enterprise: picks made before a pick that should have come first. Default: soft, weight 1."""

    name = "pick_precedence_cost"
    label_en = "Pick sequence by rank"
    label_ko = "피킹 순서 (순위)"
    description_en = (
        "Pick tasks on a trolley that are followed, later on the same trolley, by a task of a higher rank, so "
        "that heavy or sturdy goods go in first and light or crushable goods on top. ranks gives each pick "
        "task's rank (higher = earlier); a task without a rank is never counted. One unit of cost is one pick "
        "task picked too early; 0 means every trolley picks in descending rank."
    )
    description_ko = (
        "같은 트롤리에서 자기보다 순위가 높은 작업이 뒤에 오는 피킹 작업을 셉니다. 무겁고 단단한 물품을 먼저, "
        "가볍고 눌리기 쉬운 물품을 위에 담게 합니다. ranks에 피킹 작업별 순위(높을수록 먼저)를 적으며, 순위가 "
        "없는 작업은 세지 않습니다. 너무 일찍 담은 피킹 작업 하나가 비용 1이며, 0이면 모든 트롤리가 순위가 "
        "높은 것부터 담습니다."
    )
    kinds = {"ranks": "index_numbers"}
    ranks: tuple[tuple[int, float], ...] = ()  # (pick task, rank)
