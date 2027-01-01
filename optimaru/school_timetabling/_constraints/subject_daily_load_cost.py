from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class SubjectDailyLoadCost(EnterpriseConstraint):
    """Enterprise: a class's periods of the listed subjects on a day, beyond a cap or in too long a run. Default: soft, weight 1."""

    name = "subject_daily_load_cost"
    label_en = "Demanding subjects per day"
    label_ko = "집중 과목 일일 부담"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day, the periods of the listed "
        "subjects (subject ids; empty = every subject) above max_per_day (None = no cap), plus the periods beyond "
        "max_consecutive in each unbroken run of them (None = no cap). One unit of cost is one period; 0 means no class "
        "has more of those subjects on a day, or in a row, than allowed."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)과 날짜마다, subjects에 지정한 과목(과목 id, 비우면 모든 "
        "과목)의 교시 수가 max_per_day(None이면 상한 없음)를 넘는 만큼과, 그 과목이 연달아 이어진 구간마다 "
        "max_consecutive(None이면 상한 없음)를 넘는 만큼을 더합니다. 한 교시가 비용 1이며, 0이면 어느 학급도 그 "
        "과목을 하루에, 또는 연달아 허용보다 많이 듣지 않습니다."
    )
    kinds = {"subjects": "labels", "classes": "labels", "max_per_day": "whole", "max_consecutive": "count"}
    subjects: tuple[str, ...] = ()
    classes: tuple[str, ...] = ()
    max_per_day: int | None = 3
    max_consecutive: int | None = None
