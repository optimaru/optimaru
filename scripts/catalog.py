#!/usr/bin/env python3
"""The lists of a use case's constraints and moves, written from its files.

    python3 scripts/catalog.py            # rewrite the Python files that are out of date
    python3 scripts/catalog.py --check    # only say which are (exit code 1)

A constraint is a header ``*_cost.hpp`` below ``cpp/<ns>/score/constraint/`` and a class in ``_constraints/``, a move a
header ``*_move.hpp`` in ``cpp/<ns>/move/custom/``. The other headers there are helpers. Nobody writes their names into a
list:

- ``optimaru/<use case>/_catalog.py`` imports every spec class, makes its default instance and lists both. It is
  committed, because editors and type checkers read it.
- The moves' switches in ``_core.pyi``, between the two ``scripts/catalog.py`` comments, come from ``kSetting``,
  ``kDefaultOn`` and ``kDescription`` of each move.
- ``<ns>/catalog/constraints.hpp`` and ``<ns>/catalog/moves.hpp`` are not committed: a build writes them
  (``--headers <cpp directory> <out directory>``, run by ``setup.py`` and CMake).

Names come in alphabetical order of their files. An in-place build (``uv sync``) rewrites the Python files too.
Standard library only: ``setup.py`` runs this file by its path.
"""

from __future__ import annotations

import argparse
import re
import sys
import textwrap
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STUB_START = "# Written by scripts/catalog.py from cpp/*/move/custom/:\n"
STUB_END = "# End of scripts/catalog.py\n"


def class_name(path: Path) -> str:
    """``load_balance_cost.hpp`` -> ``LoadBalanceCost``."""
    return "".join(word.capitalize() for word in path.stem.split("_"))


def _require_class(path: Path, text: str) -> None:
    if not re.search(rf"^(class|struct) {class_name(path)}\b", text, re.MULTILINE):
        raise SystemExit(f"{path}: expected `class {class_name(path)}`, named after the file")


def _sources(folder: Path, suffix: str) -> list[Path]:
    """The files that hold one class each, by name: not the helpers, nor an editor's hidden ones."""
    files = sorted(folder.rglob(f"[a-z]*{suffix}"), key=lambda path: path.name)
    for one, next_one in zip(files, files[1:]):
        if one.name == next_one.name:
            raise SystemExit(f"{one} and {next_one}: one class in two files")
    return files


def _namespace(path: Path, text: str) -> str:
    found = re.search(r"^namespace ([\w:]+) \{", text, re.MULTILINE)
    if not found:
        raise SystemExit(f"{path}: no line `namespace <name> {{`")
    return found.group(1)


def namespace_of(cpp: Path) -> Path:
    """``cpp/<ns>/``: the directory that holds solver.hpp."""
    (solver,) = cpp.glob("*/solver.hpp")
    return solver.parent


def _header(tree: Path, folder: str, suffix: str, alias: str) -> str:
    files = _sources(tree / folder, suffix)
    namespaces = {}
    for path in files:
        text = path.read_text(encoding="utf-8")
        _require_class(path, text)
        namespaces[_namespace(path, text)] = path
    if len(namespaces) > 1:
        raise SystemExit(f"{tree / folder}: one namespace for all, not {' and '.join(map(str, namespaces.values()))}")
    namespace = next(iter(namespaces), tree.name)
    guard = f"{tree.name}_CATALOG_{alias}_HPP".upper()
    includes = "".join(f'#include "{tree.name}/{p.relative_to(tree).as_posix()}"\n' for p in files)
    return (
        f"// Written by scripts/catalog.py at every build, from {tree.name}/{folder}/.\n"
        f"#ifndef {guard}\n#define {guard}\n\n{includes}"
        f'#include "optimaru/utils/type_list.hpp"\n\nnamespace {namespace} {{\n\n'
        f"using {alias} = optimaru::TypeList<{', '.join(map(class_name, files))}>;\n\n"
        f"}}  // namespace {namespace}\n\n#endif\n"
    )


def write_headers(cpp: Path, out: Path) -> list[Path]:
    """Write the two lists of the use case in ``cpp`` under ``out``. An unchanged one keeps its date."""
    tree = namespace_of(cpp)
    written = []
    for name, folder, suffix, alias in (
        ("constraints", "score/constraint", "_cost.hpp", "CatalogConstraints"),
        ("moves", "move/custom", "_move.hpp", "CatalogMoves"),
    ):
        path = out / tree.name / "catalog" / f"{name}.hpp"
        path.parent.mkdir(parents=True, exist_ok=True)
        text = _header(tree, folder, suffix, alias)
        if not path.is_file() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8")
        written.append(path)
    return written


def python_catalog(package: Path) -> str:
    """The text of ``_catalog.py``."""
    scored = {path.stem for path in _sources(namespace_of(package / "cpp") / "score" / "constraint", "_cost.hpp")}
    names = []
    for path in _sources(package / "_constraints", "_cost.py"):
        text = path.read_text(encoding="utf-8")
        _require_class(path, text)
        names.append((path.stem, class_name(path)))
        # The engine has the disruption constraint, and the Enterprise edition the component of its own.
        elsewhere = path.stem == "disruption_cost" or re.search(r"^class .*\bEnterpriseConstraint\)", text, re.M)
        if path.stem not in scored and not elsewhere:
            raise SystemExit(
                f"{path}: no {path.stem}.hpp for it below cpp/*/score/constraint/ (file names end in _cost)"
            )
    for stem in sorted(scored - dict(names).keys()):
        raise SystemExit(f"{stem}.hpp: no class for it in {package / '_constraints' / stem}.py")
    exported = sorted([cls for _, cls in names]) + sorted(name for name, _ in names)
    return "\n".join(
        [
            f'"""Every constraint of `optimaru.{package.name}`, one per file of `_constraints/`.',
            "",
            "Written by scripts/catalog.py: do not edit.",
            '"""',
            "",
            "from .._constraint import default_set",
            *(f"from ._constraints.{name} import {cls}" for name, cls in names),
            "",
            "__all__ = [",
            *(f'    "{name}",' for name in exported),
            "]",
            "",
            *(f"{name} = {cls}()" for name, cls in names),
            "",
            "#: What a solve scores unless told otherwise, in the order of the file names.",
            "DEFAULTS = default_set(globals())",
            "",
        ]
    )


def _constant(text: str, name: str, path: Path) -> str:
    """The value of ``static constexpr ... name = <value>;`` with the parts of a split string joined."""
    found = re.search(rf"\b{name}\s*=\s*((?:\"(?:[^\"\\]|\\.)*\"\s*)+|true|false)\s*;", text)
    if not found:
        raise SystemExit(f"{path}: no `static constexpr ... {name} = ...;`")
    strings = re.findall(r'"((?:[^"\\]|\\.)*)"', found.group(1))
    return "".join(strings).replace('\\"', '"') if strings else found.group(1).strip()


def _stub_lines(package: Path, indent: str) -> str:
    lines = []
    width = 119 - len(indent)
    for path in _sources(namespace_of(package / "cpp") / "move" / "custom", "_move.hpp"):
        text = path.read_text(encoding="utf-8")
        off = "" if _constant(text, "kDefaultOn", path) == "true" else " Off by default."
        doc = f'"""{class_name(path)}: {_constant(text, "kDescription", path)}{off}"""'
        lines.append(f"{_constant(text, 'kSetting', path)}: bool")
        if len(doc) > width:
            doc = "\n".join([*textwrap.wrap(doc[:-3], width, break_on_hyphens=False), '"""'])
        lines.append(doc)
    return textwrap.indent("\n".join(lines) + "\n", indent) if lines else ""


def python_stub(package: Path) -> str:
    """``_core.pyi`` with the switches of the moves brought up to date."""
    text = (package / "_core.pyi").read_text(encoding="utf-8")
    if text.count(STUB_START) != 1 or text.count(STUB_END) != 1:
        raise SystemExit(f"{package / '_core.pyi'}: expected one pair of scripts/catalog.py comments")
    before, rest = text.split(STUB_START)
    indent = before[before.rindex("\n") + 1 :]
    return before + STUB_START + _stub_lines(package, indent) + indent + STUB_END + rest.split(STUB_END)[1]


def update_python(packages: Path, *, write: bool = True) -> list[Path]:
    """The Python files that were out of date, rewritten if ``write``."""
    stale = []
    for stub in sorted(packages.glob("*/_core.pyi")):
        package = stub.parent
        for path, text in ((package / "_catalog.py", python_catalog(package)), (stub, python_stub(package))):
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                stale.append(path)
                if write:
                    path.write_text(text, encoding="utf-8")
    return stale


def main() -> int:
    parser = argparse.ArgumentParser(description="Write the lists of constraints and moves from their files.")
    parser.add_argument("--check", action="store_true", help="write nothing; exit code 1 when a file is out of date")
    parser.add_argument("--headers", nargs=2, type=Path, metavar=("CPP", "OUT"), help="write the C++ lists of a build")
    args = parser.parse_args()
    if args.headers:
        write_headers(*args.headers)
        return 0
    stale = update_python(ROOT / "optimaru", write=not args.check)
    for path in stale:
        print(f"{path.relative_to(ROOT)}: {'out of date, run python3 scripts/catalog.py' if args.check else 'updated'}")
    return 1 if args.check and stale else 0


if __name__ == "__main__":
    sys.exit(main())
