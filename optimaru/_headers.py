"""The C++ headers that a move library is compiled against, and their id.

A move library and the extension that loads it share objects by their layout, so both must come from the same
headers. ``setup.py`` compiles the `headers_id` into the extension, `optimaru.moves` into the library, and the
engine refuses a library with another id (``core/optimaru/move/custom/move_library.hpp``).

``setup.py`` runs this file by its path, so it uses the standard library only.
"""

import hashlib
from collections.abc import Iterable
from pathlib import Path

__all__ = ["headers", "headers_id"]

#: Directories whose headers no library includes and no wheel carries: the bindings, the test helpers, and what
#: a build adds for itself (docs/build-extensions.md, "A build's own moves").
_NOT_FOR_LIBRARIES = {"python", "testing", "ext"}


def headers(root: Path) -> list[Path]:
    """Every ``*.hpp`` under ``root`` that a library can include, in the same order on every system. Names that
    start with a dot (an editor's locks and backups) are left out.
    """
    found = (path.relative_to(root) for path in root.rglob("*.hpp"))
    kept = (p for p in found if not p.name.startswith(".") and _NOT_FOR_LIBRARIES.isdisjoint(p.parent.parts))
    return [root / path for path in sorted(kept, key=Path.as_posix)]


def headers_id(name: str, roots: Iterable[Path]) -> str:
    """``<name>_<16 hex digits>``: ``name`` and a hash of the relative path and bytes of each of the `headers` of
    ``roots``. A checkout and a wheel with the same headers get the same id.
    """
    digest = hashlib.sha256()
    for root in roots:
        for path in headers(root):
            digest.update(path.relative_to(root).as_posix().encode() + b"\0")
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    return f"{name}_{digest.hexdigest()[:16]}"
