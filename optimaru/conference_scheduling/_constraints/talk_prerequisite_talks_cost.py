from ..._constraint import Constraint


class TalkPrerequisiteTalksCost(Constraint):
    """A talk scheduled before (or overlapping) a talk marked as its prerequisite. Valued
    by the sum of both talks' durations. Default: hard, weight 10."""

    name = "talk_prerequisite_talks_cost"
    label_en = "Prerequisite talks"
    label_ko = "선행 발표 순서"
    description_en = (
        "For each prerequisite that ends after the dependent talk starts, the combined duration of both talks in "
        "minutes. 0 means every prerequisite ends by the time the talk that requires it starts."
    )
    description_ko = (
        "선행 발표가 뒤따를 발표의 시작 시각보다 늦게 끝날 때마다 두 발표의 길이(분)를 합쳐 더합니다. 0이면 모든 "
        "선행 발표가 뒤따를 발표의 시작 시각까지 끝납니다."
    )
