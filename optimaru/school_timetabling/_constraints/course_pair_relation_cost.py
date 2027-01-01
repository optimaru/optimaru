from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CoursePairRelationCost(EnterpriseConstraint):
    """Enterprise: listed pairs of courses that break a relation between their lessons. Default: hard, weight 1."""

    name = "course_pair_relation_cost"
    label_en = "Relation between two courses"
    label_ko = "두 수업 사이 관계"
    description_en = (
        "For every listed pair of courses (course ids), the days that break relation: not_overlapping counts the periods "
        "both meet in; same_day the days only one of them meets; different_day the days both meet; adjacent the days both "
        "meet without a lesson of one right next to a lesson of the other; consecutive the days both meet without a "
        "lesson of the second right after one of the first; ordered the days a lesson of the first comes after the first "
        "lesson of the second. A course id the timetable does not hold names nothing. 0 means every pair keeps the "
        "relation."
    )
    description_ko = (
        "pairs에 지정한 수업 쌍(수업 id)마다 relation을 어긴 교시나 날의 수를 더합니다. not_overlapping은 둘이 함께 "
        "놓인 교시 수, same_day는 둘 중 하나만 있는 날, different_day는 둘 다 있는 날, adjacent는 둘 다 있는데 서로 "
        "붙어 있지 않은 날, consecutive는 둘 다 있는데 첫째 바로 다음 교시에 둘째가 오지 않는 날, ordered는 첫째 "
        "수업이 둘째의 첫 수업보다 뒤에 오는 날입니다. 시간표에 없는 수업 id는 무시합니다. 0이면 모든 쌍이 관계를 "
        "지킵니다."
    )
    kinds = {
        "pairs": "label_pairs",
        "relation": ("not_overlapping", "same_day", "different_day", "adjacent", "consecutive", "ordered"),
    }
    default_level = "hard"
    pairs: tuple[tuple[str, str], ...] = ()
    relation: str = "not_overlapping"
