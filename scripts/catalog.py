#!/usr/bin/env python3
"""The lists of a use case's constraints and moves, written from its files.

    python3 scripts/catalog.py            # rewrite the Python files that are out of date
    python3 scripts/catalog.py --check    # only say which are (exit code 1)

A constraint is a header ``*_cost.hpp`` below ``cpp/<ns>/score/constraint/``, a move a header ``*_move.hpp`` in
``cpp/<ns>/move/custom/``. The other headers there are helpers. Nobody writes their names into a list, and the texts of a
new one stand in its header only:

- ``optimaru/<use case>/_catalog.py`` has every spec class, its default instance and the list of both. A class with
  parameters or texts of its own is a file in ``_constraints/``, which is imported; any other is written out from
  ``kDescription``, ``kDefaultWeight`` and ``kDefaultLevel`` of the header. The file is committed, because editors and
  type checkers read it.
- The moves' switches in ``_core.pyi``, between the two ``scripts/catalog.py`` comments, come from ``kSetting``,
  ``kDefaultOn`` and ``kDescription`` of each move.
- The guide, ``docs/use-cases/<slug>/README.md``, gets a row for a constraint or move that it does not name yet. A row
  that is there is never changed: reword it as you like.
- ``<ns>/catalog/constraints.hpp`` and ``<ns>/catalog/moves.hpp`` are not committed: a build writes them
  (``--headers <cpp directory> <out directory>``, run by ``setup.py`` and CMake).

Names come in alphabetical order of their files. An in-place build (``uv sync``) rewrites the Python files too.
Standard library only: ``setup.py`` runs this file by its path.
"""

from __future__ import annotations

import argparse
import json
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


def _quoted(text: str) -> str:
    """A Python string as ``ruff format`` writes it."""
    return f"'{text}'" if '"' in text and "'" not in text else json.dumps(text, ensure_ascii=False)


def _spec(path: Path, scoped: bool) -> str:
    """The spec class of a constraint that has none in ``_constraints/``, from its header. ``scoped``: the use case
    has a base ``_Scoped``, which limits a constraint to some units; one over the whole solution does not take it."""
    text, name = path.read_text(encoding="utf-8"), path.stem
    if re.search(r"\bfrom\((?:const )?\w*Params\b", text):
        raise SystemExit(f"{path}: it takes parameters, so write its class in _constraints/{name}.py")
    description = _constant(text, "kDescription", path)
    label = name.removesuffix("_cost").replace("_", " ").capitalize()
    level, weight = _defaults(path, text)
    summary = f"{description} Default: {level}, weight {weight}{' (off)' if weight == '0' else ''}."
    unit = not re.search(rf"^struct {class_name(path)}\b.*GlobalConstraint\b", text, re.MULTILINE)
    lines = [f"class {class_name(path)}({'_Scoped' if scoped and unit else 'Constraint'}):"]
    lines += textwrap.wrap(f'"""{summary}"""', 115, initial_indent="    ", subsequent_indent="    ")
    lines += ["", f'    name = "{name}"', f'    label_en = label_ko = "{label}"']
    texts = f"    description_en = description_ko = {_quoted(description)}"
    if len(texts) > 120:
        *parts, last = textwrap.wrap(description, 105, break_on_hyphens=False)
        parts = [*(f"{part} " for part in parts), last]
        texts = "\n".join(
            ["    description_en = description_ko = (", *(f"        {_quoted(p)}" for p in parts), "    )"]
        )
    lines += [texts]
    if re.search(r"\bkInDefaults = false;", text):
        lines += ["    in_defaults = False"]
    return "\n".join(lines)


def _defaults(path: Path, text: str) -> tuple[str, str]:
    """(level, weight) of a component, as the docs write them: ``("soft", "0")``."""
    level = re.search(r"\bkDefaultLevel = (?:optimaru::)?Level::(\w+);", text)
    weight = re.search(r"\bkDefaultWeight = ([\d.]+);", text)
    if not level or not weight:
        raise SystemExit(
            f"{path}: expected `kDefaultWeight = <number>;` and `kDefaultLevel = optimaru::Level::<level>;`"
        )
    return level.group(1).lower(), f"{float(weight.group(1)):g}"


def _constraint_headers(package: Path) -> list[Path]:
    return _sources(namespace_of(package / "cpp") / "score" / "constraint", "_cost.hpp")


def _move_headers(package: Path) -> list[Path]:
    return _sources(namespace_of(package / "cpp") / "move" / "custom", "_move.hpp")


def python_catalog(package: Path) -> str:
    """The text of ``_catalog.py``."""
    headers = {path.stem: path for path in _constraint_headers(package)}
    written = {}
    for path in _sources(package / "_constraints", "_cost.py"):
        text = path.read_text(encoding="utf-8")
        _require_class(path, text)
        written[path.stem] = class_name(path)
        # The engine has the disruption constraint, and the Enterprise edition the component of its own.
        elsewhere = path.stem == "disruption_cost" or re.search(r"^class .*\bEnterpriseConstraint\)", text, re.M)
        if path.stem not in headers and not elsewhere:
            raise SystemExit(
                f"{path}: no {path.stem}.hpp for it below cpp/*/score/constraint/ (file names end in _cost)"
            )
    common = package / "_constraints" / "_common.py"
    scoped = common.is_file() and "class _Scoped(" in common.read_text(encoding="utf-8")
    specs = [_spec(path, scoped) for name, path in headers.items() if name not in written]
    bases = {base for base in ("Constraint", "_Scoped") if any(f"({base}):" in spec for spec in specs)}
    names = sorted({*written, *headers})
    classes = {name: class_name(Path(name)) for name in names}
    return "\n".join(
        [
            f'"""Every constraint of `optimaru.{package.name}`.',
            "",
            "Written by scripts/catalog.py: do not edit.",
            '"""',
            "",
            f"from .._constraint import {'Constraint, ' if 'Constraint' in bases else ''}default_set",
            *(["from ._constraints._common import _Scoped"] if "_Scoped" in bases else []),
            *(f"from ._constraints.{name} import {cls}" for name, cls in written.items()),
            "",
            "__all__ = [",
            *(f'    "{name}",' for name in [*sorted(classes.values()), *names]),
            "]",
            "",
            *(f"\n{spec}\n" for spec in specs),
            *([""] if specs else []),
            *(f"{name} = {cls}()" for name, cls in classes.items()),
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
    value = "".join(strings).replace('\\"', '"') if strings else found.group(1).strip()
    if "\\" in value:
        raise SystemExit(f'{path}: no escape but \\" in {name}')
    return value


def _stub_lines(package: Path, indent: str) -> str:
    lines = []
    width = 119 - len(indent)
    for path in _move_headers(package):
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


def _with_row(guide: str, header: str, cells: dict[str, str], *, last: bool = False) -> str:
    """``guide`` with one more row below its first (or last) table whose head starts with ``header``."""
    heads = [found.start() for found in re.finditer(rf"^{re.escape(header)}", guide, re.MULTILINE)]
    if not heads:
        raise SystemExit(f"a guide has no table `{header}` for {next(iter(cells.values()))}")
    start = heads[-1 if last else 0]
    end = re.compile(r"^(?!\|)", re.MULTILINE).search(guide, start).start()
    titles = [title.strip() for title in guide[start : guide.index("\n", start)].strip("|").split("|")]
    row = [next((text for title, text in cells.items() if name.startswith(title)), "") for name in titles]
    row = [text.replace("|", r"\|") for text in row]
    return f"{guide[:end]}| {' | '.join(row)} |\n{guide[end:]}"


def guide(package: Path, text: str) -> str:
    """``text``, the use case's guide, with a row for each constraint and move it does not name."""
    for path in _constraint_headers(package):
        if f"`{path.stem}`" in text:
            continue
        source = path.read_text(encoding="utf-8")
        level, weight = _defaults(path, source)
        cells = {
            "Constraint": f"`{path.stem}`",
            "C++ component": f"`{class_name(path)}`",
            "Default level": level,
            "Default weight": weight + (" (off by default)" if weight == "0" else ""),
            "Raw cost": _constant(source, "kDescription", path),
        }
        opt_in = "kInDefaults = false;" in source
        text = _with_row(text, "| Constraint (Python name) |", cells, last=opt_in)
    for path in _move_headers(package):
        source = path.read_text(encoding="utf-8")
        setting = f"`custom_moves.{_constant(source, 'kSetting', path)}`"
        if setting not in text and "\n| Setting | Default |" in text:  # some guides have no such table
            on = "on" if _constant(source, "kDefaultOn", path) == "true" else "off"
            cells = {"Setting": setting, "Default": on, "What": _constant(source, "kDescription", path)}
            text = _with_row(text, "| Setting | Default |", cells)
    return text


def update_python(packages: Path, *, write: bool = True) -> list[Path]:
    """The Python files and guides that were out of date, rewritten if ``write``."""
    stale = []
    for stub in sorted(packages.glob("*/_core.pyi")):
        package = stub.parent
        files = [(package / "_catalog.py", python_catalog(package)), (stub, python_stub(package))]
        readme = packages.parent / "docs" / "use-cases" / package.name.replace("_", "-") / "README.md"
        if readme.is_file():  # not in an sdist
            files.append((readme, guide(package, readme.read_text(encoding="utf-8"))))
        for path, text in files:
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
