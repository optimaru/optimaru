from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class SubjectSuccessionCost(EnterpriseConstraint):
    """Enterprise: a subject that follows another one too closely in a class's day. Default: soft, weight 1."""

    name = "subject_succession_cost"
    label_en = "Subject order within a day"
    label_ko = "과목 순서 간격"
    description_en = (
        "For every class and day, the pairs of a lesson of first_subjects and a later lesson of then_subjects (subject "
        "ids) with fewer than min_gap periods from the one to the other (1 = not in the very next period), such as "
        "mathematics right after physical education. One unit of cost is one such pair; 0 means no listed subject follows "
        "the other that closely. With either list empty the cost is 0."
    )
    description_ko = (
        "학급과 날짜마다, first_subjects의 수업 뒤에 then_subjects의 수업(과목 id)이 min_gap 교시 안에 오는 쌍의 "
        "수입니다(1이면 바로 다음 교시 금지). 체육 바로 뒤의 수학 같은 경우입니다. 그런 쌍 하나가 비용 1이며, 0이면 "
        "지정한 과목이 min_gap 교시 안에 이어지지 않습니다. 두 목록 중 하나가 비면 비용은 0입니다."
    )
    kinds = {"first_subjects": "labels", "then_subjects": "labels", "min_gap": "count"}
    first_subjects: tuple[str, ...] = ()
    then_subjects: tuple[str, ...] = ()
    min_gap: int = 1
