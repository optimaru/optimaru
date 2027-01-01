"""Pick lists built from the defaults by name, and how the engine refuses a pick, for the tests.

The docs write the plain comprehension (``[X() if spec.name == "x_cost" else spec for spec in
get_constraints()]``); here a misspelt name fails instead of leaving the list unchanged.
"""

from __future__ import annotations

import pytest

# An offset without clip where it would count toward the hard score. {q} is the name in quotes.
HARD_REFUSAL = (
    "constraint {q}: clip=False with a non-zero offset cannot be hard, because hard 0 must mean no "
    "violation; use clip=True (a threshold) or another level"
)
MEDIUM_REFUSAL = (
    "constraint {q}: clip=False with a non-zero offset cannot be medium here, where medium counts toward "
    "the hard score; use clip=True (a threshold) or level='soft'"
)


def _assert_one(specs, name: str) -> None:
    found = sum(spec.name == name for spec in specs)
    assert found == 1, f"{name!r} names {found} of the picks {[spec.name for spec in specs]}, not exactly one"


def replace_default(specs, name: str, new):
    """``specs`` in their order, the one pick named ``name`` replaced by ``new``."""
    _assert_one(specs, name)
    return [new if spec.name == name else spec for spec in specs]


def without(specs, name: str):
    """``specs`` in their order, without the one pick named ``name``."""
    _assert_one(specs, name)
    return [spec for spec in specs if spec.name != name]


def only(specs, *names: str):
    """The picks with these names, one each, in the order of ``specs``."""
    assert len(set(names)) == len(names), f"a name is given twice: {names}"
    for name in names:
        _assert_one(specs, name)
    return [spec for spec in specs if spec.name in names]


def refusal(call) -> str:
    """The text of the ValueError that ``call`` raises."""
    with pytest.raises(ValueError) as refused:
        call()
    return str(refused.value)
