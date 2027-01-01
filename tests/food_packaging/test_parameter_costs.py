"""Food packaging has no parameter that acts only through a cost: the check finds nothing."""

from pathlib import Path

import optimaru.food_packaging as fp
from optimaru.food_packaging.constraints import SquaredMakespanCost
from optimaru.food_packaging.models import PackagingScheduleModel, parameter_uses

from .._settings import step_limited

FIXTURES = Path(__file__).parent / "fixtures"


def test_nothing_in_a_schedule_needs_a_cost_of_its_own():
    model = PackagingScheduleModel.model_validate_json((FIXTURES / "rush_week_problem.json").read_text())
    assert parameter_uses(model) == []
    fp.solve(model, config=step_limited(fp, 500), random_seed=1, constraints=iter([SquaredMakespanCost()]))
