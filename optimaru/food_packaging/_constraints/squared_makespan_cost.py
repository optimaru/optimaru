from ..._constraint import Constraint


class SquaredMakespanCost(Constraint):
    """The **square** of each line's busy time. Default: soft, weight 1.

    Squaring pushes toward spreading jobs evenly across lines rather than just shrinking
    the total. An empty line costs nothing.

    The square lives inside the raw cost rather than in `exponent` on purpose — the
    exponent shapes the raw cost on top of it, so callers can still layer more shaping."""

    name = "squared_makespan_cost"
    label_en = "Squared line makespan"
    label_ko = "라인 가동 시간의 제곱"
    description_en = (
        "For every line with jobs, the square of the minutes from the line start to the end of "
        "its last job, summed over the lines; squaring favours spreading the work evenly. One "
        "unit of cost is one squared minute; 0 means no line has a job."
    )
    description_ko = (
        "작업이 있는 라인마다 라인 시작부터 마지막 작업이 끝날 때까지의 시간(분)을 제곱해 모두 더합니다. "
        "제곱하기 때문에 작업을 라인에 고르게 나눌수록 유리합니다. 분 단위 시간을 제곱한 값 1(1분²)이 "
        "비용 1이며, 0이면 어느 라인에도 작업이 없습니다."
    )
