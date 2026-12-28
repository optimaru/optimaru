from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Matches in another round than in a reference plan (minimal-disruption replanning). Default: soft, weight 1;
    in no default set.

    ``DisruptionCost(reference=earlier)`` takes a solved `LeagueScheduleModel` (or its dict) with the same
    rounds in the same order, matched by match id. A unit is a round: the matches that left it, unassigned ones
    included.
    """

    description_en = (
        "Matches played in another round than in the reference plan, or left unassigned, counted at the round "
        "they left. Matches the reference does not schedule never count; 0 means every match keeps its reference "
        "round."
    )
    description_ko = (
        "기준 계획과 다른 라운드에 배정되었거나 미배정으로 남은 경기의 수입니다. 기준 계획의 라운드별로 집계합니다. "
        "기준 계획에서 배정되지 않은 경기는 세지 않으며, 0이면 모든 경기가 기준 계획의 라운드에 그대로 있습니다."
    )
