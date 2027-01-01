"""Minimal-disruption replanning with `DisruptionCost` and `disruption()`."""

import pytest

import optimaru.sports_league_scheduling as sls
from optimaru.sports_league_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.sports_league_scheduling.models import LeagueScheduleModel

from .._settings import step_limited


def _problem() -> LeagueScheduleModel:
    return LeagueScheduleModel.from_core(sls.generate_demo_data())


def _moved(plan, earlier):
    rounds = {match.id: match.round for match in earlier.matches if match.round >= 0}
    return sorted(match.id for match in plan.matches if match.id in rounds and match.round != rounds[match.id])


@pytest.fixture(scope="module")
def reference():
    return sls.solve(_problem(), config=step_limited(sls, 10_000), random_seed=1)


def test_the_report_counts_the_matches_that_left_their_round(reference):
    assert sls.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    first, second = changed.matches[0], changed.matches[1]
    first.round = (first.round + 1) % len(changed.rounds)
    second.round = -1
    report = sls.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    index = {position: round_.index for position, round_ in enumerate(reference.rounds)}
    left = [index[reference.matches[0].round], index[reference.matches[1].round]]
    assert report.by_unit == {position: left.count(position) for position in left}


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_rounds_with_one_match_new(reference, as_dict):
    given = reference.model_dump(mode="json") if as_dict else reference.model_copy(deep=True)
    # The reference leaves one match out: it is new and never counts.
    new = reference.matches[0].id
    if as_dict:
        given["matches"] = [match for match in given["matches"] if match["id"] != new]
    else:
        given.matches[0].round = -1
    # Hard, because a soft weight of 1000 does not outweigh this use case's other costs on a solve from scratch.
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000, level="hard")]
    kept = sls.solve(_problem(), config=step_limited(sls, 10_000), random_seed=2, constraints=picks)
    assert set(_moved(kept, reference)) <= {new}
    assert sls.disruption(kept, given).changed == 0
