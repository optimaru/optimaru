from ..._constraint import Constraint


class SpeakerMakespanCost(Constraint):
    """Speakers whose talks spread over more than two days. Valued by extra days × a working
    day (480 minutes) — keeps speakers from being held for the whole conference.
    Default: soft, weight 20."""

    name = "speaker_makespan_cost"
    label_en = "Speaker makespan"
    label_ko = "발표자 참석 기간"
    description_en = (
        "For each speaker whose talks span more than two consecutive days, (last day - first day - 1) times 480 "
        "minutes. 0 means every speaker's talks fit within two consecutive days."
    )
    description_ko = (
        "발표 일정이 연속된 이틀을 넘기는 발표자마다 (마지막 날 - 첫날 - 1) × 480분을 더합니다. 0이면 모든 발표자의 "
        "발표가 연속된 이틀 안에 모여 있습니다."
    )
