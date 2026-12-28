"""The C++ headers that a move library is compiled against, and their id.

A move library (`optimaru.moves`) and the extension that loads it share objects by their
layout alone, so the two must come from the same headers. ``setup.py`` compiles the
`headers_id` of the engine's headers and the use case's model into the extension,
`optimaru.moves` compiles the id of the headers it finds into a library, and the engine
refuses a library whose id is not its own (``core/optimaru/move/custom/move_library.hpp``,
``OPTIMARU_HEADERS_ID``).

``setup.py`` runs this file by its path, before there is a package to import it from, so
it uses the standard library only.
"""

import hashlib
from collections.abc import Iterable
from pathlib import Path

__all__ = ["headers", "headers_id"]

#: The directories whose headers are no library's, so no wheel carries them: the bindings' side of the
#: engine, its test helpers, and what a build adds for itself (docs/build-extensions.md, "A build's own moves").
_NOT_FOR_LIBRARIES = {"python", "testing", "ext"}


def headers(root: Path) -> list[Path]:
    """Every ``*.hpp`` under ``root`` that a library can include, in the same order on every system.

    Without the names that start with a dot, which are an editor's locks and backups.
    """
    found = (path.relative_to(root) for path in root.rglob("*.hpp"))
    kept = (p for p in found if not p.name.startswith(".") and _NOT_FOR_LIBRARIES.isdisjoint(p.parent.parts))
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
