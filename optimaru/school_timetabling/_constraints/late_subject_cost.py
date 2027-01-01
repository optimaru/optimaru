from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class LateSubjectCost(EnterpriseConstraint):
    """Enterprise: lessons of demanding subjects after a given period. Default: soft, weight 1."""

    name = "late_subject_cost"
    label_en = "Demanding subjects early"
    label_ko = "집중 과목 오전 배치"
    description_en = (
        "Lessons of the listed subjects (subject ids) placed after latest_period of the day, so that demanding "
        "subjects such as mathematics come while students are fresh. One unit of cost is one such lesson; 0 "
        "means every listed subject is taught by latest_period."
    )
    description_ko = (
        "subjects에 지정한 과목(과목 id)의 수업 가운데 latest_period 교시보다 뒤에 놓인 수업의 수입니다. 수학처럼 "
        "집중이 필요한 과목을 학생이 덜 지쳤을 때 배치합니다. 그런 수업 하나가 비용 1이며, 0이면 지정한 과목이 모두 "
        "latest_period 안에 있습니다."
    )
    kinds = {"subjects": "labels", "latest_period": "count"}
    subjects: tuple[str, ...] = ()
    latest_period: int = 4
