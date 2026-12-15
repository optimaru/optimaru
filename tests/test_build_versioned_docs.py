"""scripts/build_versioned_docs.py: which tags become versions, and the redirects of the old addresses."""

from __future__ import annotations

import importlib.util
from pathlib import Path

import pytest

_SCRIPT = Path(__file__).resolve().parent.parent / "scripts" / "build_versioned_docs.py"
_spec = importlib.util.spec_from_file_location("build_versioned_docs", _SCRIPT)
docs = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(docs)


def test_newest_patch_per_minor_newest_first():
    tags = ["v0.3.9", "v0.4.0", "v0.4.2", "v0.9.0", "v0.10.0", "v1.0.0rc1", "not-a-tag"]
    assert docs.pick_releases(tags) == [("0.10", "v0.10.0"), ("0.9", "v0.9.0"), ("0.4", "v0.4.2")]


def _page(root: Path, rel: str) -> None:
    (root / rel).mkdir(parents=True, exist_ok=True)
    (root / rel / "index.html").write_text("<html></html>")


def test_redirects_lead_to_latest(tmp_path):
    for rel in ("", "reference/knapsack"):
        _page(tmp_path / "latest", rel)
    count = docs.write_redirects(tmp_path, "https://example.org/docs/", "0.9", {"dev", "0.9"})
    assert count == 2
    page = (tmp_path / "reference" / "knapsack" / "index.html").read_text()
    assert 'url=../../latest/reference/knapsack/"' in page
    assert 'href="https://example.org/docs/0.9/reference/knapsack/"' in page
    assert "url=latest/" in (tmp_path / "index.html").read_text()


@pytest.mark.parametrize("name", ["dev", "0.8", "latest"])
def test_a_page_may_not_shadow_a_version_folder(tmp_path, name):
    _page(tmp_path / "latest", name)
    with pytest.raises(SystemExit):
        docs.write_redirects(tmp_path, "https://example.org/docs/", "0.9", {"dev", "0.9", "0.8"})


def test_a_release_tree_links_its_tag_and_gets_the_banner(tmp_path):
    hooks = tmp_path / "scripts" / "mkdocs_hooks.py"
    hooks.parent.mkdir()
    hooks.write_text('url = f"{GITHUB}/{kind}/main/{repo_path}"\n')
    (tmp_path / "mkdocs.yml").write_text("site_name: optimaru\n")
    docs.prepare_release_tree(tmp_path, "v0.4.3")
    assert "/{kind}/v0.4.3/" in hooks.read_text()
    assert (tmp_path / "overrides" / "main.html").is_file()
    assert (tmp_path / "overrides" / "partials" / "javascripts" / "outdated.html").is_file()
    # A tag without custom_dir gets one; a release has no edit link; dev keeps its own config.
    assert docs.release_overrides(tmp_path, "v0.4.3") == {"edit_uri": "", "theme": {"custom_dir": "overrides"}}
    (tmp_path / "mkdocs.yml").write_text("theme:\n  custom_dir: overrides\n")
    assert docs.release_overrides(tmp_path, "v0.9.0") == {"edit_uri": ""}
    assert docs.release_overrides(tmp_path, "main") == {}


def test_a_tag_keeps_its_own_banner_template(tmp_path):
    (tmp_path / "overrides").mkdir()
    (tmp_path / "overrides" / "main.html").write_text("own")
    script = tmp_path / "overrides" / "partials" / "javascripts" / "outdated.html"
    script.parent.mkdir(parents=True)
    script.write_text("own script")
    docs.prepare_release_tree(tmp_path, "v0.9.0")
    assert (tmp_path / "overrides" / "main.html").read_text() == "own"
    assert script.read_text() == "own script"


def test_the_root_gets_the_newest_llms_txt_that_exists(tmp_path):
    for folder in ("latest", "dev"):
        (tmp_path / folder).mkdir()
    for name in docs.LLMS_FILES:
        (tmp_path / "dev" / name).write_text(f"dev {name}")
    # A release from before the files existed: the root takes dev's.
    assert docs.copy_llms_txt(tmp_path, ["latest", "dev"]) == "dev"
    assert (tmp_path / "llms.txt").read_text() == "dev llms.txt"
    for name in docs.LLMS_FILES:
        (tmp_path / "latest" / name).write_text(f"latest {name}")
    assert docs.copy_llms_txt(tmp_path, ["latest", "dev"]) == "latest"
    assert (tmp_path / "llms-full.txt").read_text() == "latest llms-full.txt"
    assert docs.copy_llms_txt(tmp_path, ["0.4"]) is None


def test_the_banner_script_override_matches_the_theme_but_for_the_base():
    """The override copies the theme's script; re-copy it when the theme pin changes it."""
    material = pytest.importorskip("material")
    theme = Path(material.__file__).parent / "templates" / "partials" / "javascripts" / "outdated.html"
    ours = (docs.ROOT / "overrides" / "partials" / "javascripts" / "outdated.html").read_text()
    script = lambda text: text[text.index("<script>") :].strip()  # noqa: E731
    assert script(ours).replace('"{{ base_url }}",location', '"{{ base_url }}"') == script(theme.read_text())


def test_noindex_goes_once_into_every_page(tmp_path):
    (tmp_path / "a").mkdir()
    (tmp_path / "a" / "index.html").write_text("<html><head><title>a</title></head></html>")
    (tmp_path / "404.html").write_text("<html><head></head></html>")
    (tmp_path / "sitemap.xml").write_text("<urlset></urlset>")
    assert docs.mark_noindex(tmp_path) == 2
    assert not (tmp_path / "sitemap.xml").exists()
    assert docs.mark_noindex(tmp_path) == 0
    assert (tmp_path / "a" / "index.html").read_text().count(docs.NOINDEX) == 1


def test_canonicals_move_where_the_folder_is_deployed(tmp_path):
    for folder in ("0.9", "0.10"):
        page = tmp_path / folder / "knapsack" / "index.html"
        page.parent.mkdir(parents=True)
        page.write_text(
            f'<link rel="canonical" href="https://example.org/docs/{folder}/knapsack/">'
            f'<meta property="og:url" content="https://example.org/docs/{folder}/knapsack/">'
            '<link rel="canonical" href="https://elsewhere.org/x/">'
        )
    sitemap = tmp_path / "0.9" / "sitemap.xml"
    sitemap.write_text("<url><loc>https://example.org/docs/0.9/knapsack/</loc></url>")
    # 0.10 is not deployed at the other address yet.
    count = docs.move_canonicals(tmp_path, "https://example.org/docs/", "https://example.com/engine-docs/", {"0.9"})
    assert count == 1
    text = (tmp_path / "0.9" / "knapsack" / "index.html").read_text()
    assert text.count("https://example.com/engine-docs/0.9/knapsack/") == 2
    assert "https://elsewhere.org/x/" in text
    assert "https://example.org/docs/0.10/knapsack/" in (tmp_path / "0.10" / "knapsack" / "index.html").read_text()
    assert not sitemap.exists()


def test_deployed_versions_reads_the_menu(tmp_path):
    (tmp_path / "versions.json").write_text(
        '[{"version": "dev", "aliases": []}, {"version": "0.9", "aliases": ["latest"]}]'
    )
    assert docs.deployed_versions(tmp_path.as_uri() + "/") == {"dev", "0.9", "latest"}
    assert docs.deployed_versions((tmp_path / "missing").as_uri() + "/") == set()
