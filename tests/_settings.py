"""The ``SolverConfig`` the tests solve with, and one setting of it by its ``group.name`` (optimaru._config)."""

from typing import Any

# A request's `solver_parameters` for a short solve that ends after the same number of steps on any machine.
STEP_LIMITED = {"stop": {"step_limit": 10_000}}


def step_limited(package: Any, steps: int) -> Any:
    """Settings of a solve that ends after ``steps`` steps on any machine. The minute only stops one that hangs."""
    config = package.SolverConfig()
    config.stop.step_limit = steps
    config.stop.time_limit_seconds = 60
    return config


def get_setting(config: Any, path: str) -> Any:
    group, name = path.split(".")
    return getattr(getattr(config, group), name)


def set_setting(config: Any, path: str, value: Any) -> None:
    group, name = path.split(".")
    setattr(getattr(config, group), name, value)
