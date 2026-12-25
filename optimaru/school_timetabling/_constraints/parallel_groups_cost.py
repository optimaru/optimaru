from ..._constraint import Constraint


class ParallelGroupsCost(Constraint):
    """Sections of one parallel group at different times. Default: hard, weight 1; structural, not flippable.

    Always 0 in the engine: a parallel group is merged into one lesson per
    weekly period. ``level="soft"`` is refused."""

    name = "parallel_groups_cost"
    label_en = "Parallel groups"
    label_ko = "분반 동시 배치"
    description_en = (
        "Sections of one parallel_group (a class split into groups taught at the same time) placed at "
        "different times. The engine merges each group into one lesson, so the cost is 0 by construction; "
        "it cannot be made soft."
    )
    description_ko = (
        "같은 parallel_group(한 학급을 나눠 동시에 수업하는 분반)의 수업이 서로 다른 시간에 놓인 수입니다. 엔진이 "
        "분반을 한 수업으로 묶어 배치하므로 비용은 늘 0이며, 소프트 제약으로 바꿀 수 없습니다."
    )
