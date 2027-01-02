"""What the parity tests of every use case ask of its independent Python scorer, `reference_<use case>.py`."""

from collections.abc import Collection
from typing import Any

import pytest


def check_reference(row: Any, referenced: Collection[str]) -> None:
    """Whether the constraint of ``row`` (`constraint_info()`) has a reference among the names ``referenced``.

    A maintainer writes the reference of a contributed constraint, at the latest before it is on by default.
    """
    if row.name == "disruption_cost" or row.name in referenced:
        return
    on = row.default_enabled and row.default_weight != 0
    assert not on, f"{row.name} is on by default and has no reference in the independent scorer"
    pytest.skip(f"{row.name} has no reference in the independent scorer yet")
