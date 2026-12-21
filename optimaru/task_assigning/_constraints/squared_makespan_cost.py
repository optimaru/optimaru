from ..._constraint import Constraint


class SquaredMakespanCost(Constraint):
    """The **square** of each employee's end time. Default: soft, weight 10^7.

    Squaring pushes toward taking work off the busiest employee rather than just
    shrinking the total. An employee without tasks ends at 0 and costs nothing. Level
    soft[1]: the default weight 10^7 keeps it above the priority end-time terms on the
    shared soft level.

    The square lives inside cost() rather than in `exponent` on purpose: the exponent
    shapes each unit's raw cost before the weight; here the square is the constraint's
    own definition, so a caller can still shape it further."""

    name = "squared_makespan_cost"
    label_en = "Squared makespan"
    label_ko = "종료 시각 제곱합"
    description_en = (
        "The square of each employee's end time (the end of the last task on the list, in minutes), "
        "summed over the employees, which spreads work away from the busiest employee. One unit of "
        "cost is one squared minute; 0 means no employee has any task."
    )
    description_ko = (
        "직원마다 마지막 작업이 끝나는 시각(분)을 제곱해 모두 더하므로, 가장 바쁜 직원의 일을 다른 직원에게 "
        "나누도록 이끕니다. 분 단위 종료 시각을 제곱한 값 1이 비용 1이며, 0이면 어느 직원에게도 작업이 "
        "없습니다."
    )
