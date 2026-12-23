"""The id of the C++ headers an extension module was built from.

A move library (`optimaru.moves`) and the extension that loads it share objects by their
layout alone, so the two must come from the same headers. ``setup.py`` compiles the
`headers_id` of an extension's headers into it, `optimaru.moves` compiles the id of the
headers it finds into a library, and the engine refuses a library whose id is not its own
(``core/optimaru/move/custom/move_library.hpp``, ``OPTIMARU_HEADERS_ID``).

``setup.py`` runs this file by its path, before there is a package to import it from, so
it uses the standard library only.
"""

import hashlib
from collections.abc import Iterable
from pathlib import Path

__all__ = ["headers", "headers_id"]


def headers(root: Path) -> list[Path]:
    """Every ``*.hpp`` under ``root``, in the same order on every system.

    Without the names that start with a dot, which are an editor's locks and backups, and without the
    ``ext`` directories, which hold what a build adds for itself (docs/extending.md, "A build's own
    moves"): no wheel carries those, so no library can be compiled against them.
    """
    found = (path.relative_to(root) for path in root.rglob("*.hpp"))
    kept = (path for path in found if not path.name.startswith(".") and "ext" not in path.parent.parts)
    return [root / path for path in sorted(kept, key=Path.as_posix)]


def headers_id(name: str, roots: Iterable[Path]) -> str:
    """``<name>_<16 hex digits>``: ``name`` and a hash of the `headers` of each of ``roots``.

    The hash takes in the relative path and the bytes of each header, so it is the same for the
    headers of a checkout and for their copies in a wheel, and another one after any change.
    """
    digest = hashlib.sha256()
    for root in roots:
        for path in headers(root):
            digest.update(path.relative_to(root).as_posix().encode() + b"\0")
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    return f"{name}_{digest.hexdigest()[:16]}"
