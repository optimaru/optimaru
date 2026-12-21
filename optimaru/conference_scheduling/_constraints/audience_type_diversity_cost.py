from ..._constraint import Constraint


class AudienceTypeDiversityCost(Constraint):
    """**Reward**: talks in one timeslot that share an audience type. Valued by shared
    audience types × slot duration (a negative cost, so it raises the score). Despite the
    name it rewards SHARED audience types.
    Default: soft, weight 1; a reward, so never hard."""

    name = "audience_type_diversity_cost"
    label_en = "Audience type diversity (reward)"
    label_ko = "청중 유형 다양성(보상)"
    description_en = (
        "A reward: for every pair of talks in the same timeslot, minus the audience types they share times the slot's "
        "duration in minutes, so the raw cost is <= 0. Despite the name it rewards pairs that share an audience type. "
        "0 means no reward is earned."
    )
    description_ko = (
        "보상 항목입니다. 같은 시간대의 발표 쌍마다 공통 청중 유형 수에 시간대 길이(분)를 곱한 값을 빼므로 원시 비용은 "
        "0 이하입니다. 이름과 달리 청중 유형을 공유하는 쌍에 보상을 줍니다. 0이면 받은 보상이 "
        "없습니다."
    )
