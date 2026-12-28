"""Write llms.txt and llms-full.txt (https://llmstxt.org/) for the documentation site.

scripts/gen_docs_pages.py builds the navigation from `site_pages` and calls `llms_txt` and
`llms_full_txt` on every MkDocs build, so both files follow the same sources as the site and are published with every
version of it (scripts/build_versioned_docs.py also copies the newest release's pair to the site
root). Everything here is plain text work on the guides under docs/, without MkDocs, so
tests/test_llms_txt.py runs it directly.

- llms.txt: the title, a one-paragraph summary, then one link per page by section, each with
  the first sentence of the page; the per-use-case extending guides and the changelog are under
  "Optional".
- llms-full.txt: the Markdown of every page llms.txt lists outside "Optional", one after the
  other, each under a line naming its address. Relative links become absolute: a page of the site
  its address on the site, any other repository file its GitHub address.
"""

from __future__ import annotations

import posixpath
import re
from dataclasses import dataclass
from pathlib import Path

GITHUB = "https://github.com/optimaru/optimaru"
SUMMARY = (
    "optimaru is a metaheuristic optimization engine with 24 ready-made Python models for routing, "
    "scheduling, timetabling and packing. You describe a problem in Python or JSON, pick and weigh its "
    "constraints (each with a weight and a hard, medium or soft level), and a C++ local search returns "
    "a good plan within a time limit. `pip install optimaru`; Apache-2.0."
)
DETAILS = """\
Every use case is a subpackage, `optimaru.<use case>` (such as `optimaru.vehicle_routing`), with the same
two entry points: `solve(problem, ...)` for a problem built in Python (its compiled classes or its pydantic
model from `optimaru.<use case>.models`) and `solve_request(request)` for a pydantic request (JSON in, JSON
out). `constraint_info()` lists a use case's constraints with their default level and weight,
`constraint_costs(solution, constraints)` reports their raw costs, and `constraints=[...]` on a solve picks
and reweights them. With `OPTIMARU_API_KEY` set, `solve` and `solve_request` run on the hosted optimaru API
instead of this machine. `pip install "optimaru[mcp]"` adds an MCP server, `python -m optimaru.mcp`, with
tools to list the use cases, read their constraints and request schemas, solve and score.
"""
LINK = re.compile(r"(!?\[[^\]]*\]\()([^)\s]+)(\))")
SNIPPET = re.compile(r'^--8<-- "([^"]+)"\s*$', re.M)


@dataclass(frozen=True)
class Page:
    """One page of the site: where the navigation shows it, its path under docs/ and its section in llms.txt."""

    nav: tuple[str, ...]
    path: str
    section: str
    optional: bool = False

    @property
    def title(self) -> str:
        """Its title in llms.txt: the navigation labels below the top section."""
        labels = self.nav[1:] if len(self.nav) > 1 and self.nav[0] == "Use cases" else self.nav
        return ": ".join(labels)


def page_url(site_url: str, path: str) -> str:
    """The address of docs/<path> on the site (directory URLs: a/README.md -> a/, a/b.md -> a/b/)."""
    if path.endswith("README.md"):
        path = path[: -len("README.md")]
    elif path == "index.md":
        path = ""
    elif path.endswith(".md"):
        path = path[: -len(".md")] + "/"
    return site_url + path


def absolute_links(markdown: str, path: str, site_url: str, root: Path) -> str:
    """`markdown` of docs/<path> with its relative links made absolute, as the site and GitHub serve them."""
    here = posixpath.dirname(f"docs/{path}")

    def rewrite(match: re.Match) -> str:
        target = match.group(2)
        if re.match(r"^[a-z][a-z0-9+.-]*:|^#|^/", target):
            return match.group(0)
        file, sep, fragment = target.partition("#")
        repo_path = posixpath.normpath(posixpath.join(here, file))
        anchor = f"#{fragment}" if sep else ""
        if repo_path.startswith("docs/") and repo_path != "docs/pypi.md":
            inside = repo_path[len("docs/") :]
            if (root / repo_path).is_dir():
                inside = posixpath.join(inside, "README.md")
            if inside.endswith(".md"):
                return f"{match.group(1)}{page_url(site_url, inside)}{anchor}{match.group(3)}"
            return f"{match.group(1)}{site_url}{inside}{anchor}{match.group(3)}"
        kind = "tree" if (root / repo_path).is_dir() else "blob"
        return f"{match.group(1)}{GITHUB}/{kind}/main/{repo_path}{anchor}{match.group(3)}"

    return LINK.sub(rewrite, markdown)


def page_markdown(page: Page, root: Path) -> str:
    """The Markdown of a page, with the snippets it includes (`--8<-- "<file>"`) put in place."""
    text = (root / "docs" / page.path).read_text(encoding="utf-8")
    return SNIPPET.sub(lambda m: (root / m.group(1)).read_text(encoding="utf-8"), text)


def first_sentence(markdown: str) -> str:
    """The first sentence of the first paragraph of prose (no heading, list, table, image, code or attribution)."""
    paragraph: list[str] = []
    fenced = False
    for line in markdown.splitlines():
        stripped = line.strip()
        if stripped.startswith("```"):
            fenced = not fenced
            continue
        if fenced:
            continue
        if not stripped:
            if paragraph and not paragraph[0].startswith("Derived from"):  # skip the attribution note
                break
            paragraph = []
            continue
        if not paragraph and (stripped[0] in "#|<![*>-" or stripped.startswith("--8<--")):
            continue
        paragraph.append(stripped)
    text = " ".join(paragraph)
    text = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", text)  # a link keeps its text only
    sentence = re.split(r"(?<=[.:?])\s+(?=[A-Z`(])", text, maxsplit=1)[0]
    return sentence.rstrip(":").strip()


def llms_txt(pages: list[Page], site_url: str, root: Path) -> str:
    """The llms.txt of the site at `site_url`."""
    lines = ["# optimaru", "", f"> {SUMMARY}", "", DETAILS.rstrip(), ""]
    sections: dict[str, list[Page]] = {}
    for page in pages:
        sections.setdefault("Optional" if page.optional else page.section, []).append(page)
    order = [name for name in sections if name != "Optional"] + (["Optional"] if "Optional" in sections else [])
    for name in order:
        lines += [f"## {name}", ""]
        for page in sections[name]:
            about = first_sentence(page_markdown(page, root))
            lines.append(f"- [{page.title}]({page_url(site_url, page.path)})" + (f": {about}" if about else ""))
        lines.append("")
    if "Optional" not in sections:
        lines += ["## Optional", ""]
    lines.append(f"- [Source, benchmarks and notebooks]({GITHUB}): the repository on GitHub")
    return "\n".join(lines) + "\n"


def llms_full_txt(pages: list[Page], site_url: str, root: Path) -> str:
    """llms-full.txt: the Markdown of every page outside "Optional", links made absolute."""
    parts = [f"# optimaru\n\n> {SUMMARY}\n\n{DETAILS}"]
    for page in pages:
        if page.optional:
            continue
        body = absolute_links(page_markdown(page, root), page.path, site_url, root).strip()
        parts.append(f"<!-- {page_url(site_url, page.path)} -->\n\n{body}\n")
    return "\n\n".join(parts)


def site_pages(root: Path, use_cases: list[str]) -> list[Page]:
    """The hand-written pages of the site in navigation order: the one list scripts/gen_docs_pages.py
    builds the navigation from and this module writes llms.txt from. A new page under docs/ needs a line here."""
    pages = [
        Page(("Home",), "index.md", "Docs"),
        Page(("Features",), "features.md", "Docs"),
        Page(("One way to solve",), "solving.md", "Docs"),
        Page(("Constraints",), "constraints.md", "Docs"),
        Page(("Parameters and their costs",), "input-fields.md", "Docs"),
        Page(("Recommend and explain placements",), "explaining.md", "Docs"),
        Page(("Solving on the optimaru API",), "api.md", "Docs"),
        Page(("How a solve runs, in the code",), "how-it-solves.md", "Docs"),
        Page(("Using optimaru from an AI assistant",), "ai-assistants.md", "Docs"),
        Page(("Moves of your own in C++",), "move-libraries.md", "Docs"),
        Page(("Extending a use case",), "extending.md", "Contributing"),
        Page(("Adding a cost",), "adding-a-cost.md", "Contributing"),
        Page(("Adding a move",), "adding-a-move.md", "Contributing"),
        Page(("Extending a build",), "build-extensions.md", "Contributing"),
        Page(("Moved headers",), "moved-headers.md", "Contributing"),
        Page(("Extending, step by step",), "extending-step-by-step.md", "Contributing"),
        Page(("Where things are",), "architecture.md", "Contributing"),
        Page(("Testing",), "testing.md", "Contributing"),
        Page(("Modeling your own problem in Python",), "modeling.md", "Docs"),
        Page(("Coming from another solver",), "coming-from-another-solver.md", "Docs"),
        Page(("Use cases", "Overview"), "use-cases/README.md", "Docs"),
    ]
    for use_case in use_cases:
        slug = use_case.replace("_", "-")
        name = slug.replace("-", " ").capitalize()
        for file, label, optional in (
            ("README.md", "Guide", False),
            ("python.md", "Python", False),
            ("cpp.md", "C++", False),
            ("API_SPEC.md", "API spec", False),
            ("extending.md", "Adding a constraint", True),
        ):
            if (root / "docs" / "use-cases" / slug / file).is_file():
                pages.append(Page(("Use cases", name, label), f"use-cases/{slug}/{file}", "Use cases", optional))
    return pages


#: Pages the navigation shows after the API reference.
CLOSING_PAGES = [Page(("Changelog",), "changelog.md", "Docs", optional=True)]
