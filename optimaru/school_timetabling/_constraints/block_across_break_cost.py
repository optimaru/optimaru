from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class BlockAcrossBreakCost(EnterpriseConstraint):
    """Enterprise: block lessons on both sides of a listed break. Default: hard, weight 1."""

    name = "block_across_break_cost"
    label_en = "Blocks not across a break"
    label_ko = "쉬는 시간에 걸친 블록"
    description_en = (
        "For every course and day, the breaks listed in after_periods (a break falls right after each of those periods, "
        "such as lunch after period 4) with a block lesson of the course in the period before and in the period after. "
        "One unit of cost is one block split by a break; 0 means no block runs across a listed break."
    )
    description_ko = (
        "수업과 날짜마다, after_periods에 지정한 쉬는 시간(지정한 교시 바로 뒤, 예: 4교시 뒤 점심)의 앞 교시와 뒤 "
        "교시에 모두 그 수업의 블록 수업이 놓인 경우의 수입니다. 쉬는 시간에 걸친 블록 하나가 비용 1이며, 0이면 어떤 "
        "블록도 지정한 쉬는 시간을 넘어가지 않습니다."
    )
    kinds = {"after_periods": "indices"}
    default_level = "hard"
    after_periods: tuple[int, ...] = ()
