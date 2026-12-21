from ..._constraint import Constraint


class SpeakerConflictCost(Constraint):
    """Two overlapping talks sharing a speaker. Valued by overlapping minutes per
    shared speaker — one person cannot be in two places at once. Default: hard, weight 10."""

    name = "speaker_conflict_cost"
    label_en = "Speaker conflict"
    label_ko = "발표자 일정 충돌"
    description_en = (
        "For every pair of overlapping talks, the speakers they share times the overlapping minutes. 0 means no "
        "speaker has to be in two rooms at once."
    )
    description_ko = (
        "시간이 겹치는 발표 쌍마다 공통 발표자 수에 겹치는 시간(분)을 곱해 더합니다. 0이면 동시에 두 방에 있어야 하는 "
        "발표자가 없습니다."
    )
