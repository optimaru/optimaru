from ..._constraint import Constraint


class SpeakerUnavailabilityCost(Constraint):
    """Talks in a timeslot where a speaker is unavailable. Valued by the duration per unavailable speaker. Default:
    hard, weight 100.
    """

    name = "speaker_unavailability_cost"
    label_en = "Speaker unavailability"
    label_ko = "발표자 참석 불가"
    description_en = (
        "The timeslot's duration in minutes for each speaker of a talk who is unavailable in that timeslot "
        "(speaker-minutes). 0 means every speaker is available for their talks."
    )
    description_ko = (
        "발표 시간대에 참석할 수 없는 발표자마다 그 시간대의 길이(분)를 더합니다(발표자 × 분). 0이면 모든 발표자가 "
        "자기 발표 시간에 참석할 수 있습니다."
    )
