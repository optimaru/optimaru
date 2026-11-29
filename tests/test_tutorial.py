"""docs/extending-step-by-step.md shows code copied from examples/extending/tutorial.cpp.

Each block the guide marks with ``<!-- tutorial:<name> -->`` must equal the region of the
program between ``// [tutorial:<name>]`` and ``// [/tutorial:<name>]`` (dedented), so the guide
shows the code that CI compiles and runs (the ``extending_tutorial`` ctest).
"""

from __future__ import annotations

import re
import textwrap
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROGRAM = ROOT / "examples" / "extending" / "tutorial.cpp"
GUIDE = ROOT / "docs" / "extending-step-by-step.md"

_REGION = re.compile(r"[ \t]*// \[tutorial:([\w-]+)\]\n(.*?)\n[ \t]*// \[/tutorial:\1\]", re.S)
_BLOCK = re.compile(r"<!-- tutorial:([\w-]+) -->\n```cpp\n(.*?)\n```", re.S)


def _regions() -> dict[str, str]:
    return {name: textwrap.dedent(body) for name, body in _REGION.findall(PROGRAM.read_text())}


def test_every_block_of_the_guide_is_the_program_region():
    regions = _regions()
    blocks = _BLOCK.findall(GUIDE.read_text())
    assert blocks, "the guide marks no block"
    for name, body in blocks:
        assert name in regions, f"the guide shows {name!r}, which the program does not mark"
        assert body == regions[name], f"the guide's {name!r} block differs from the program; copy it again"


def test_every_region_of_the_program_is_shown():
    shown = {name for name, _ in _BLOCK.findall(GUIDE.read_text())}
    assert set(_regions()) == shown
