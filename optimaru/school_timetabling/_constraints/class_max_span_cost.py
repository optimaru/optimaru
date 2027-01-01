from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassMaxSpanCost(EnterpriseConstraint):
    """Enterprise: periods from a class's first to last lesson of a day, beyond `max_span`. Default: soft, weight 1."""

    name = "class_max_span_cost"
    label_en = "Class day span"
    label_ko = "학급 하루 체류 시간"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day, the periods from the first "
        "lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one "
        "period; 0 means no listed class's day stretches over more than max_span periods."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)마다, 하루의 첫 수업부터 마지막 수업까지의 교시 수(양 끝과 "
        "사이 공강 포함)가 max_span을 넘는 만큼입니다. 한 교시가 비용 1이며, 0이면 지정한 학급의 하루가 max_span "
        "교시를 넘지 않습니다."
    )
    kinds = {"classes": "labels", "max_span": "count"}
    classes: tuple[str, ...] = ()
    max_span: int = 6
