"""Edge weights that could leave int64 are refused when the problem is prepared."""

import pytest

from optimaru import max_cut


def test_edge_weights_that_add_up_past_2_53_are_refused():
    edges = [max_cut.Edge(0, 1, 2**62), max_cut.Edge(1, 2, 2**62), max_cut.Edge(0, 2, 2**62)]
    problem = max_cut.MaxCutProblem(["a", "b", "c"], edges, side=[0, 1, 0])
    with pytest.raises(ValueError, match="edge weights add up to more than 2\\^53"):
        max_cut.calculate_score(problem)
    with pytest.raises(ValueError, match="edge weights add up to more than 2\\^53"):
        max_cut.solve(problem, time_limit_seconds=0.1)


def test_edge_weights_of_exactly_2_53_are_accepted():
    edges = [max_cut.Edge(0, 1, 2**52), max_cut.Edge(1, 2, 2**52)]
    problem = max_cut.MaxCutProblem(["a", "b", "c"], edges, side=[0, 1, 0])
    assert max_cut.calculate_score(problem).soft == float(2**53)
