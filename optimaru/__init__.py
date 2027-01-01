"""optimaru: metaheuristic optimization engine with ready-to-use models.

Each use case is a subpackage, loaded on first access::

    from optimaru import vehicle_routing
    import optimaru.school_timetabling as st

`optimaru.modeling` solves a problem you write in Python, and `optimaru.moves` adds your own C++ moves to the
search.

A solve runs on this machine, or on the optimaru API when ``OPTIMARU_API_KEY`` is set or `use_api` was called
(`use_local` turns it off). `ApiError` is raised when the API refuses a solve or fails at it.

Constraints of the optimaru Enterprise edition (``constraints.enterprise_constraints()`` of each use case) can
be named here and solved by the API; a local solve with one raises `EnterpriseOnlyError`.

See https://optimaru.com and https://github.com/optimaru/optimaru.
"""

import importlib
from importlib.metadata import PackageNotFoundError, version

from ._api import ApiError as ApiError
from ._api import use_api as use_api
from ._api import use_local as use_local
from ._enterprise_constraint import EnterpriseOnlyError as EnterpriseOnlyError

try:
    __version__ = version("optimaru")
except PackageNotFoundError:  # running from a source tree
    __version__ = "0.0.0"

__all__ = [
    "assembly_line_balancing",
    "bed_allocation",
    "bin_packing",
    "box_sizing",
    "conference_scheduling",
    "container_loading",
    "employee_scheduling",
    "facility_location",
    "flight_crew_scheduling",
    "food_packaging",
    "knapsack",
    "maintenance_scheduling",
    "max_cut",
    "meeting_scheduling",
    "order_picking",
    "pickup_delivery",
    "project_job_scheduling",
    "quadratic_assignment",
    "school_timetabling",
    "semiconductor_scheduling",
    "sports_league_scheduling",
    "task_assigning",
    "tournament_scheduling",
    "vehicle_routing",
]


# Not use cases, so not in __all__ (which lists them), but loaded on first access too.
_SUBPACKAGES = ("modeling", "moves")


def __getattr__(name):
    if name in __all__ or name in _SUBPACKAGES:
        module = importlib.import_module(f"{__name__}.{name}")
        globals()[name] = module
        return module
    raise AttributeError(f"module {__name__!r} has no attribute {name!r}")


def __dir__():
    return sorted(set(globals()) | set(__all__) | set(_SUBPACKAGES))


def _import_all():
    """Import every use case, the modeling layer and `optimaru.moves` (used by the wheel smoke test)."""
    for name in (*__all__, *_SUBPACKAGES):
        importlib.import_module(f"{__name__}.{name}")
