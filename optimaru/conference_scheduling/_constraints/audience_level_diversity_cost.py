from ..._constraint import Constraint


class AudienceLevelDiversityCost(Constraint):
    """**Reward**: a timeslot mixing audience levels — beginners and experts both
    have somewhere to go. Default: soft, weight 1; a reward, so never hard."""

    name = "audience_level_diversity_cost"
    label_en = "Audience level diversity (reward)"
    label_ko = "청중 수준 다양성(보상)"
    description_en = (
        "A reward: for every pair of talks in the same timeslot with different audience levels, minus the slot's "
        "duration in minutes, so the raw cost is <= 0. 0 means no timeslot mixes audience levels."
    )
    description_ko = (
        "보상 항목입니다. 같은 시간대에서 청중 수준이 다른 발표 쌍마다 시간대 길이(분)를 빼므로 원시 비용은 0 "
        "이하입니다. 0이면 청중 수준을 섞은 시간대가 없습니다."
    )
