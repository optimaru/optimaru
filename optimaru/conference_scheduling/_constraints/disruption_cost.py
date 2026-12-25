from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Talks in another timeslot or room than in a reference plan (minimal-disruption replanning). Default:
    soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `ConferenceScheduleModel` (or its dict),
    matched by talk code, on the same timeslots and rooms in the same order: per (timeslot, room) value, the
    talks it held in the reference that left it. A talk that keeps its timeslot but changes room counts 1,
    as does one that keeps its room but changes timeslot. The other costs are minutes: give it a weight in
    minutes (what keeping one talk in place is worth), or the hard level."""

    description_en = (
        "Talks scheduled in another timeslot or room than in the reference plan, or now unscheduled, counted at "
        "the timeslot and room they left. Talks the reference does not schedule never count; 0 means every talk "
        "keeps its reference timeslot and room."
    )
    description_ko = (
        "기준 계획과 다른 시간대나 방에 배정되었거나 미배정으로 남은 발표의 수입니다. 기준 계획의 (시간대, 방)별로 "
        "집계합니다. 기준 계획에서 배정되지 않은 발표는 세지 않으며, 0이면 모든 발표가 기준 계획의 시간대와 방을 "
        "그대로 유지합니다."
    )
