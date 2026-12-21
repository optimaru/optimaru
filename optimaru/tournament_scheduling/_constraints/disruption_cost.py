from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Match slots given to another team than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `TournamentScheduleModel` (or its
    dict), matched by team assignment id (its teams must be the problem's, in the same order); per
    team, the slots the reference gave it that now hold another team or none. Pinned assignments keep
    their team, so they never count."""

    description_en = (
        "Match slots holding another team than in the reference plan, or left unassigned, counted at the team "
        "that lost the slot. Slots the reference leaves unassigned never count; 0 means every slot keeps its "
        "reference team."
    )
    description_ko = (
        "기준 계획과 다른 팀이 배정되었거나 미배정으로 남은 경기 자리의 수로, 자리를 잃은 팀에서 "
        "셉니다. 기준 계획에서 배정되지 않은 자리는 세지 않으며, 0이면 모든 자리가 기준 계획의 팀을 "
        "그대로 유지합니다."
    )
