from ..._constraint import Constraint


class ContentAudienceLevelFlowViolationCost(Constraint):
    """An introductory talk scheduled after (or overlapping) an advanced talk of the same
    content — the audience cannot follow from easy to hard. Default: soft, weight 10."""

    name = "content_audience_level_flow_violation_cost"
    label_en = "Audience level flow violation"
    label_ko = "청중 수준 흐름 위반"
    description_en = (
        "For every pair of talks sharing content where the lower-level talk ends after the higher-level talk starts, "
        "the shared content tags times their combined duration in minutes. 0 means every content goes from the lower "
        "audience level to the higher one."
    )
    description_ko = (
        "같은 내용을 다루는 발표 쌍에서 낮은 수준의 발표가 높은 수준의 발표 시작 시각보다 늦게 끝날 때마다 공통 내용 "
        "태그 수에 두 발표 길이(분)의 합을 곱해 더합니다. 0이면 모든 내용이 낮은 수준에서 높은 수준 순으로 진행됩니다."
    )
