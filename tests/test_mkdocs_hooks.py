"""scripts/mkdocs_hooks.py: the title and description each docs page gets, and the navigation page left out."""

from __future__ import annotations

import gzip
import importlib.util
from pathlib import Path
from types import SimpleNamespace

_ROOT = Path(__file__).resolve().parent.parent
_spec = importlib.util.spec_from_file_location("mkdocs_hooks", _ROOT / "scripts" / "mkdocs_hooks.py")
hooks = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(hooks)

#: The guides whose introduction has no description of the model (they open with the attribution and
#: a pointer), so they take the sentence built from their heading.
GENERIC = {
    "bed-allocation",
    "employee-scheduling",
    "meeting-scheduling",
    "order-picking",
    "project-job-scheduling",
    "school-timetabling",
    "task-assigning",
    "tournament-scheduling",
    "vehicle-routing",
}
CONFIG = SimpleNamespace(site_description="The site.", site_url="https://example.org/docs/")


def _page(src: str, nav_title: str, meta: dict | None = None, homepage: bool = False):
    return SimpleNamespace(
        file=SimpleNamespace(src_uri=src, generated_by=None),
        title=nav_title,
        meta=meta or {},
        is_homepage=homepage,
    )


def _meta(src: str, nav_title: str = "Guide", meta: dict | None = None):
    page = _page(src, nav_title, meta)
    hooks.set_search_meta((_ROOT / "docs" / src).read_text(), page, CONFIG)
    return page.meta


def test_plain_keeps_code_and_drops_marks():
    assert (
        hooks.plain("See [`__init__.py`](x) and **bold**, _it_ and `a * b`") == "See __init__.py and bold, it and a * b"
    )
    assert hooks.plain("snake_case_name stays") == "snake_case_name stays"
    assert hooks.plain("the **serialized\nshape**") == "the serialized shape"


def test_shorten_keeps_whole_sentences():
    first = "a" * 159 + "."
    assert hooks.shorten(f"{first} More text.") == first
    assert hooks.shorten("Short. " + "word " * 60).endswith("…")
    assert not hooks.shorten("x" * 100 + " such as e.g. late acceptance " + "y " * 40).endswith("e.g.")


def test_a_fence_comment_is_not_the_heading():
    text = "Intro text.\n\n~~~bash\n# not a heading\n~~~~\n\n# Real heading\n\nFirst words here.\n\n```\nx\n```\n"
    assert hooks.HEADING.search(hooks.CODE_BLOCK.sub("", text)).group(1) == "Real heading"
    assert hooks.first_paragraph(text) == "First words here."
    inline = "```python``` opens a fence.\n\n# Real\n\nIntro words.\n\n```\ncode\n```\n"
    assert hooks.first_paragraph(inline) == "Intro words."


def test_prose_may_open_with_bold_a_link_or_a_number():
    for opening in ("**optimaru** plans routes.", "[optimaru](x) plans routes.", "24 models plan routes."):
        assert hooks.first_paragraph(f"# T\n\n- a list\n\n{opening}\n") == hooks.plain(opening)
    assert hooks.first_paragraph('--8<-- "CHANGELOG.md"\n') == ""
    assert hooks.first_paragraph("# T\n\n!!! note\n    Careful.\n\nReal text.\n") == "Real text."
    assert hooks.plain("A <br> tag and [ref][r] link") == "A tag and ref link"
    assert (
        hooks.plain(r"R&amp;D when a < b and c > d, costs \_per\_ unit") == "R&D when a < b and c > d, costs _per_ unit"
    )


def test_an_attribution_sentence_leaves_the_rest_of_its_paragraph():
    text = "Derived from the x example (Apache-2.0; see the [NOTICE](n)), built on the engine. The classic FLP.\n"
    assert hooks.first_paragraph(f"# T\n\n{text}") == "The classic FLP."
    only = "Derived from the x example (Apache-2.0), translated; see the [NOTICE](n).\n\nNext one.\n"
    assert hooks.first_paragraph(f"# T\n\n{only}") == "Next one."
    late = "Derived from the x example (Apache-2.0). It plans routes for fleets. See the NOTICE file.\n"
    assert hooks.first_paragraph(f"# T\n\n{late}") == late.strip()


def test_every_use_case_guide_gets_its_own_title_and_description():
    guides = sorted((_ROOT / "docs" / "use-cases").glob("*/README.md"))
    titles, descriptions = set(), set()
    for kind in ("README.md", "python.md", "extending.md"):
        for guide in guides:
            src = f"use-cases/{guide.parent.name}/{kind}"
            meta = _meta(src)
            assert meta["title"] and meta["description"], src
            assert "Apache-2.0" not in meta["description"] and "Derived from" not in meta["description"], src
            if kind == "README.md":
                assert "with optimaru, a metaheuristic" not in meta["description"] or guide.parent.name in GENERIC, src
            assert len(meta["description"]) <= hooks.DESCRIPTION_LENGTH + 20, src  # escaping may lengthen it
            titles.add(meta["title"])
            descriptions.add(meta["description"])
    assert len(titles) == len(descriptions) == 3 * len(guides)


def test_api_reference_pages_take_the_module_docstring():
    assert hooks.module_summary("optimaru._api").startswith("Solving on the optimaru API")
    assert hooks.module_summary("optimaru.knapsack").startswith("Knapsack")
    assert hooks.module_summary("optimaru.no_such_module") == ""


def test_empty_front_matter_is_ignored():
    meta = _meta("how-it-solves.md", meta={"title": None, "description": ""})
    assert meta["title"] == "How a solve runs, in the code" and meta["description"]


def test_front_matter_wins_and_is_escaped_once():
    meta = _meta("how-it-solves.md", meta={"title": 'A "quoted" title', "description": "R&amp;D"})
    assert meta["title"] == meta["og_title"] == "A &quot;quoted&quot; title"
    assert meta["description"] == meta["og_description"] == "R&amp;D"


def test_the_navigation_page_leaves_the_site_and_its_sitemap(tmp_path):
    (tmp_path / "SUMMARY").mkdir()
    (tmp_path / "SUMMARY" / "index.html").write_text("<html></html>")
    (tmp_path / "sitemap.xml").write_text(
        "<urlset><url><loc>https://example.org/docs/</loc></url>"
        "<url><loc>https://example.org/docs/SUMMARY/</loc><lastmod>x</lastmod></url></urlset>"
    )
    hooks.on_post_build(SimpleNamespace(site_dir=str(tmp_path), site_url=CONFIG.site_url))
    assert not (tmp_path / "SUMMARY").exists()
    xml = (tmp_path / "sitemap.xml").read_text()
    assert "SUMMARY" not in xml and "https://example.org/docs/</loc>" in xml
    assert gzip.decompress((tmp_path / "sitemap.xml.gz").read_bytes()).decode() == xml
