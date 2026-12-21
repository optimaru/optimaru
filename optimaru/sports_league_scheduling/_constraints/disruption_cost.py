from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Matches in another round than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `LeagueScheduleModel` (or its dict),
    matched by match id (its rounds must be the problem's, in the same order); per round, the matches
    the reference played in it that moved to another round, or were left unassigned."""

    description_en = (
        "Matches played in another round than in the reference plan, or left unassigned, counted at the round "
        "they left. Matches the reference does not schedule never count; 0 means every match keeps its reference "
        "round."
    )
    description_ko = (
        "기준 계획과 다른 라운드에 배정되었거나 미배정으로 남은 경기의 수로, 경기가 떠난 라운드에서 "
        "셉니다. 기준 계획에서 배정되지 않은 경기는 세지 않으며, 0이면 모든 경기가 기준 계획의 "
        "라운드에 그대로 있습니다."
    )
