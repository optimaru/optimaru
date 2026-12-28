from ..._constraint import Constraint


class SquaredMakespanCost(Constraint):
    """The square of each employee's end time, in minutes. Default: soft, weight 10^7.

    The square takes work off the busiest employee. An employee without tasks costs nothing. The weight keeps
    this cost above the priority end times, which are on the same level. An ``exponent`` shapes the squared
    value.
    """

    name = "squared_makespan_cost"
    label_en = "Squared makespan"
    label_ko = "종료 시각 제곱합"
    description_en = (
        "The square of each employee's end time (the end of the last task on the list, in minutes), "
        "summed over the employees, which spreads work away from the busiest employee. One unit of "
        "cost is one squared minute; 0 means no employee has any task."
    )
    description_ko = (
        "직원마다 마지막 작업이 끝나는 시각(분)을 제곱해 모두 더하므로, 가장 바쁜 직원의 일을 다른 직원에게 나누게 "
        "합니다. 분 단위 종료 시각을 제곱한 값 1이 비용 1이며, 0이면 어느 직원에게도 작업이 없습니다."
    )
