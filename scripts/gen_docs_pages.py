"""Generate the API reference pages and the navigation of the documentation site.

Run by mkdocs-gen-files on every `mkdocs build` / `mkdocs serve` (see mkdocs.yml):

- reference/<use case>.md: optimaru.<use case> (the package, `models`, `constraints`, `_core`);
- reference/modeling.md: the generic modeling layer, `optimaru.modeling`;
- reference/moves.md: building and loading move libraries, `optimaru.moves`;
- reference/constraint-base.md: the shared constraint-spec base, the Enterprise base and scoring in Python;
- reference/api.md: the setting that moves a solve to the optimaru API;
- SUMMARY.md: the navigation (read by mkdocs-literate-nav), from `site_pages` in scripts/llms_txt.py;
- llms.txt and llms-full.txt, from the same list.
"""

from __future__ import annotations

import sys
from pathlib import Path

import mkdocs_gen_files

sys.path.insert(0, str(Path(__file__).resolve().parent))
import llms_txt  # noqa: E402  (scripts/ is not a package)

ROOT = Path(__file__).resolve().parent.parent
PACKAGE = ROOT / "optimaru"
DOCS = ROOT / "docs"


def use_cases() -> list[str]:
    return sorted(p.parent.name for p in PACKAGE.glob("*/__init__.py") if (p.parent / "_core.pyi").exists())


def reference_page(use_case: str) -> str:
    package = PACKAGE / use_case
    lines = [
        f"# `optimaru.{use_case}`",
        "",
        f"Generated from the sources of `optimaru/{use_case}/` and the stubs of its compiled",
        "extension. The guide explains the model and the constraints in prose.",
        "",
        f"::: optimaru.{use_case}",
        "    options:",
        "      members: false",
        "",
    ]
    for module in ("models", "constraints"):
        if (package / f"{module}.py").exists():
            lines += [f"::: optimaru.{use_case}.{module}", ""]
    # The settings every use case has are in optimaru/_settings.pyi, which the stubs extend.
    lines += [f"::: optimaru.{use_case}._core", "    options:", "      inherited_members: true", ""]
    return "\n".join(lines)


nav = mkdocs_gen_files.Nav()
pages = llms_txt.site_pages(ROOT, use_cases())
for page in pages:
    if (DOCS / page.path).exists():
        nav[page.nav] = page.path
for use_case in use_cases():
    slug = use_case.replace("_", "-")
    path = f"reference/{slug}.md"
    with mkdocs_gen_files.open(path, "w") as out:
        out.write(reference_page(use_case))
    mkdocs_gen_files.set_edit_path(path, f"../optimaru/{use_case}/__init__.py")
    nav["API reference", f"optimaru.{use_case}"] = path

with mkdocs_gen_files.open("reference/modeling.md", "w") as out:
    out.write(
        "# `optimaru.modeling`\n\nGenerated from `optimaru/modeling/` and the stubs of its compiled extension. "
        "[Modeling your own problem in Python](../modeling.md) is the guide.\n\n::: optimaru.modeling\n\n"
        "::: optimaru.modeling._engine\n    options:\n      inherited_members: true\n      members:\n        - SolverConfig\n"
    )
mkdocs_gen_files.set_edit_path("reference/modeling.md", "../optimaru/modeling/__init__.py")
nav["API reference", "optimaru.modeling"] = "reference/modeling.md"
with mkdocs_gen_files.open("reference/moves.md", "w") as out:
    out.write(
        "# `optimaru.moves`\n\nGenerated from `optimaru/moves.py`. "
        "[Moves of your own in C++](../move-libraries.md) is the guide.\n\n::: optimaru.moves\n"
    )
mkdocs_gen_files.set_edit_path("reference/moves.md", "../optimaru/moves.py")
nav["API reference", "optimaru.moves"] = "reference/moves.md"
with mkdocs_gen_files.open("reference/constraint-base.md", "w") as out:
    out.write(
        "# Constraint-spec base\n\n::: optimaru._constraint\n\n::: optimaru._enterprise_constraint\n\n"
        "::: optimaru._scoring\n\n::: optimaru._settings.ConstraintInfo\n"
    )
nav["API reference", "optimaru._constraint"] = "reference/constraint-base.md"
with mkdocs_gen_files.open("reference/api.md", "w") as out:
    # The setting and its error, as optimaru exports them; the decorators are for use cases, not users.
    out.write(
        "# Solving on the optimaru API\n\n::: optimaru._api\n    options:\n      members:\n"
        + "".join(
            f"        - {name}\n"
            for name in ("use_api", "use_local", "ApiError", "API_KEY_VARIABLE", "API_URL_VARIABLE", "DEFAULT_API_URL")
        )
    )
nav["API reference", "optimaru.use_api"] = "reference/api.md"
for page in llms_txt.CLOSING_PAGES:
    nav[page.nav] = page.path

site_url = mkdocs_gen_files.config["site_url"] or "/"
llms_pages = [page for page in pages + llms_txt.CLOSING_PAGES if (DOCS / page.path).exists()]
with mkdocs_gen_files.open("llms.txt", "w") as out:
    out.write(llms_txt.llms_txt(llms_pages, site_url, ROOT))
with mkdocs_gen_files.open("llms-full.txt", "w") as out:
    out.write(llms_txt.llms_full_txt(llms_pages, site_url, ROOT))

with mkdocs_gen_files.open("SUMMARY.md", "w") as summary:
    summary.writelines(nav.build_literate_nav())
