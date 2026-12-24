"""The guides that show code show the code that CI compiles and runs.

docs/extending-step-by-step.md copies from examples/extending/tutorial.cpp (the
``extending_tutorial`` ctest) and docs/move-libraries.md from the move libraries of
examples/moves/ (tests/test_moves.py). Each block a guide marks with
``<!-- tutorial:<name> -->`` must equal the region of the sources between
``// [tutorial:<name>]`` and ``// [/tutorial:<name>]`` (dedented).
"""

from __future__ import annotations

import re
import textwrap
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GUIDES = {
    "extending-step-by-step.md": ["extending/tutorial.cpp"],
    "move-libraries.md": ["moves/knapsack_moves.cpp", "moves/vehicle_routing_moves.cpp"],
}

_REGION = re.compile(r"[ \t]*// \[tutorial:([\w-]+)\]\n(.*?)\n[ \t]*// \[/tutorial:\1\]", re.S)
_BLOCK = re.compile(r"<!-- tutorial:([\w-]+) -->\n```cpp\n(.*?)\n```", re.S)


def _regions(guide: str) -> dict[str, str]:
    regions: dict[str, str] = {}
    for source in GUIDES[guide]:
        found = _REGION.findall((ROOT / "examples" / source).read_text())
        assert found, f"examples/{source} marks no region"
        regions.update((name, textwrap.dedent(body)) for name, body in found)
    return regions


def _blocks(guide: str) -> list[tuple[str, str]]:
    return _BLOCK.findall((ROOT / "docs" / guide).read_text())


@pytest.mark.parametrize("guide", GUIDES)
def test_every_block_of_a_guide_is_its_source_s_region(guide):
    regions = _regions(guide)
    blocks = _blocks(guide)
    assert blocks, "the guide marks no block"
    for name, body in blocks:
        assert name in regions, f"the guide shows {name!r}, which its sources do not mark"
        assert body == regions[name], f"the guide's {name!r} block differs from its source; copy it again"


@pytest.mark.parametrize("guide", GUIDES)
def test_every_region_of_a_guide_s_sources_is_shown(guide):
    assert set(_regions(guide)) == {name for name, _ in _blocks(guide)}
