"""scripts/llms_txt.py: the llms.txt and llms-full.txt the docs build writes, from the site's own pages."""

from __future__ import annotations

import importlib.util
import re
import sys
from pathlib import Path

_SCRIPT = Path(__file__).resolve().parent.parent / "scripts" / "llms_txt.py"
_spec = importlib.util.spec_from_file_location("llms_txt", _SCRIPT)
llms = importlib.util.module_from_spec(_spec)
sys.modules[_spec.name] = llms  # dataclasses look their module up
_spec.loader.exec_module(llms)

ROOT = _SCRIPT.parent.parent
SITE = "https://example.org/docs/dev/"
USE_CASES = sorted(path.parent.name for path in (ROOT / "optimaru").glob("*/_core.pyi"))


def _pages():
    return llms.site_pages(ROOT, USE_CASES) + llms.CLOSING_PAGES


def test_every_page_of_the_site_is_listed_and_exists():
    pages = _pages()
    paths = [page.path for page in pages]
    assert len(paths) == len(set(paths))
    assert all((ROOT / "docs" / path).is_file() for path in paths)
    # Every hand-written page under docs/ is in the list (pypi.md is the PyPI page, not the site's).
    written = {p.relative_to(ROOT / "docs").as_posix() for p in (ROOT / "docs").rglob("*.md")}
    assert written - {"pypi.md"} == set(paths)


def test_llms_txt_follows_the_format():
    text = llms.llms_txt(_pages(), SITE, ROOT)
    lines = text.splitlines()
    assert lines[0] == "# optimaru"
    assert lines[2].startswith("> ") and "24" in lines[2]
    sections = [line[3:] for line in lines if line.startswith("## ")]
    assert sections == ["Docs", "Contributing", "Use cases", "Optional"]
    links = re.findall(r"^- \[([^\]]+)\]\(([^)]+)\)(?:: (.+))?$", text, re.M)
    assert len(links) == len(_pages()) + 1  # and the repository
    assert ("Home", SITE, links[0][2]) == links[0] and links[0][2]
    assert ("Knapsack: Guide", f"{SITE}use-cases/knapsack/") in [link[:2] for link in links]
    assert ("Changelog", f"{SITE}changelog/") in [link[:2] for link in links]
    # The first sentence of every guide is found, and is prose rather than markup.
    for title, _, about in links[:-1]:
        if title != "Changelog":
            assert about and not about.startswith(("#", "|", "<", "[", "!")), title


def test_optional_holds_the_extending_examples_and_the_changelog():
    text = llms.llms_txt(_pages(), SITE, ROOT)
    optional = text.split("## Optional", 1)[1]
    assert "use-cases/knapsack/extending/" in optional and "changelog/" in optional
    assert "use-cases/knapsack/extending/" not in text.split("## Optional", 1)[0]


def test_llms_full_txt_carries_every_required_page_with_absolute_links():
    full = llms.llms_full_txt(_pages(), SITE, ROOT)
    for page in _pages():
        marker = f"<!-- {llms.page_url(SITE, page.path)} -->"
        assert (marker in full) is (not page.optional), page.path
    assert "# Knapsack" in full
    relative = [t for t in re.findall(r"\]\(([^)\s]+)\)", full) if not re.match(r"^[a-z]+:|^#", t)]
    assert not relative, relative[:5]


def test_links_point_at_the_site_or_at_github(tmp_path):
    (tmp_path / "docs" / "use-cases" / "knapsack").mkdir(parents=True)
    (tmp_path / "docs" / "use-cases" / "knapsack" / "README.md").write_text("# K\n")
    markdown = (
        "[guide](knapsack) [python](knapsack/python.md#solve) [home](../index.md) "
        "[code](../../optimaru/knapsack/__init__.py) [img](../assets/a.png) [web](https://x.org) [here](#a)"
    )
    out = llms.absolute_links(markdown, "use-cases/README.md", SITE, tmp_path)
    assert out == (
        f"[guide]({SITE}use-cases/knapsack/) [python]({SITE}use-cases/knapsack/python/#solve) "
        f"[home]({SITE}) [code]({llms.GITHUB}/blob/main/optimaru/knapsack/__init__.py) "
        f"[img]({SITE}assets/a.png) [web](https://x.org) [here](#a)"
    )


def test_a_snippet_is_put_in_place():
    changelog = next(page for page in llms.CLOSING_PAGES if page.path == "changelog.md")
    assert llms.page_markdown(changelog, ROOT).startswith("# Changelog")


def test_first_sentence_skips_markup():
    text = "# Title\n\n[![badge](x)](y)\n\n```py\nx = 1\n```\n\nThe [engine](a.md) solves. More here.\n"
    assert llms.first_sentence(text) == "The engine solves."
