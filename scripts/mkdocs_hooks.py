"""MkDocs hook: make the guides' GitHub-style links work on the site.

The guides are written to be browsed on GitHub, so on the site two kinds of
relative link need rewriting:

- links to repository files outside docs/ (``../../optimaru/knapsack/cpp/...``,
  ``../../benchmarks/...``) point at the same file on GitHub (`main`);
- links to a directory under docs/ (``knapsack``), which GitHub shows through
  its README.md, point at that README.md (the page MkDocs builds for it).

It also gives every page its own <title> and meta description, which search
results show. The navigation names many pages alike ("Guide", "Python",
"Adding a constraint" under each use case), so the <title> is the page's
heading instead, and the description is its first paragraph of prose. A page
that sets ``title`` or ``description`` in front matter keeps its own.
"""

from __future__ import annotations

import ast
import gzip
import html
import posixpath
import re
import shutil
from pathlib import Path

GITHUB = "https://github.com/optimaru/optimaru"
ROOT = Path(__file__).resolve().parent.parent
LINK = re.compile(r"(\]\()([^)\s]+)(\))")
HEADING = re.compile(r"^# (.+)$", re.M)  # searched outside code blocks: the first is the page heading
#: A fenced code block: ``` or ~~~ (three or more), closed by a fence at least as long.
CODE_BLOCK = re.compile(
    r"^[ \t]*(?P<fence>(?P<mark>[`~])(?P=mark){2,})[^`\n]*$.*?^[ \t]*(?P=fence)(?P=mark)*[ \t]*$", re.M | re.S
)
#: The opening of a paragraph that is not prose: a heading, HTML, an image or badge, a table, a quote,
#: a list item, an attribute list, a directive, an admonition or a snippet include.
NOT_PROSE = re.compile(r"^(#|<|!\[|\[!\[|\||>|[-*+] |\d+[.)] |\{|:::|!!!|\?\?\?|-+8<-+)")
#: The <title> of the home page, before the site name the theme appends.
HOME_TITLE = "Metaheuristic optimization engine for Python"
#: Search engines show about this many characters of a description.
DESCRIPTION_LENGTH = 160
#: A setext heading: a line underlined with = or -.
SETEXT = re.compile(r"\n[ \t]*(=+|-+)[ \t]*$")
#: A paragraph that opens a guide but does not describe it: the pointer to its Python and C++ pages.
NOT_A_DESCRIPTION = re.compile(r"^Domain model, constraints and API details")
#: The attribution sentence a derived use case's guide opens with; the rest of its paragraph, if any,
#: is the description.
ATTRIBUTION_SENTENCE = re.compile(
    r"^(Derived from|Extends this repository)(?:[^.!?]|[.!?](?!\s))*?NOTICE\b[^.!?]*[.!?](\s+|$)"
)
#: The attribution inside a derived use case's opening sentence, left out of its description.
ATTRIBUTION = re.compile(r",? derived from the [^(]*\((?:Apache-2\.0)[^)]*\)")
#: The navigation file scripts/gen_docs_pages.py writes; MkDocs builds it as a page too.
NAV_FILE = "SUMMARY.md"


def plain(text: str) -> str:
    """Markdown inline text as plain text: link targets, code marks, emphasis and line breaks removed.

    Code spans and backslash-escaped characters keep their text as it is (``__init__.py``, ``a * b``).
    """
    spans: list[str] = []

    def keep(match: re.Match) -> str:
        spans.append(match.group(2))
        return f"\0{len(spans) - 1}\0"

    text = re.sub(r"(`+)(.+?)\1", keep, text, flags=re.S)
    text = re.sub(r"(\\)([\\`*_{}\[\]()#+\-.!<>])", keep, text)  # Markdown backslash escapes
    text = re.sub(r"!?\[([^\]]*)\](\([^)]*\)|\[[^\]]*\])", r"\1", text)  # inline and reference links
    text = re.sub(r"(?<!\w)</?[A-Za-z][\w-]*(\s[^<>]*)?/?>", "", text)  # inline HTML tags, not a<b
    text = re.sub(r"(?<!\w)(\*{1,2})(\S(?:.*?\S)?)\1(?!\w)", r"\2", text, flags=re.S)  # *emphasis*, not 2*3
    text = re.sub(r"(?<!\w)(_{1,2})(\S(?:.*?\S)?)\1(?!\w)", r"\2", text, flags=re.S)  # _emphasis_, not snake_case
    text = html.unescape(text)  # before the code spans return: their text stays as written
    text = re.sub(r"\0(\d+)\0", lambda match: spans[int(match.group(1))].strip(), text)
    return re.sub(r"\s+", " ", text).strip()


def shorten(text: str, limit: int = DESCRIPTION_LENGTH) -> str:
    """``text`` cut to whole sentences within ``limit`` characters, or, when they would leave it short,
    to whole words with an ellipsis."""
    if len(text) <= limit:
        return text
    sentences = re.split(r"(?<=[.!?])\s+(?=[A-Z0-9`\"'(])", text)  # not after "e.g. late"
    kept = ""
    for sentence in sentences:
        if len(kept) + bool(kept) + len(sentence) > limit:
            break
        kept = f"{kept} {sentence}".strip()
    if len(kept) >= limit // 2:
        return kept
    return text[: limit - 1].rsplit(" ", 1)[0].rstrip(",;:—-– ") + "…"


def first_paragraph(markdown: str) -> str:
    """The first paragraph of prose between the page heading and the first section, as plain text ("" if none)."""
    prose = CODE_BLOCK.sub("", markdown)
    heading = HEADING.search(prose)
    body = prose[heading.end() :] if heading else prose
    body = re.split(r"^#{2,} ", body, maxsplit=1, flags=re.M)[0]  # the introduction only
    for raw in re.split(r"\n\s*\n", body):
        block = raw.strip()
        if not block or raw.startswith(("    ", "\t")):  # an indented code block
            continue
        if NOT_PROSE.match(block) or NOT_A_DESCRIPTION.match(block) or SETEXT.search(block):
            continue
        text = ATTRIBUTION.sub("", ATTRIBUTION_SENTENCE.sub("", plain(block)))
        if text:
            return text
    return ""


def set_search_meta(markdown: str, page, config) -> None:
    """Give ``page`` a <title> and a meta description of its own (see the module docstring).

    The theme writes ``title`` and ``description`` into <title> and an attribute as they are, so they
    are HTML-escaped here, front matter values too; ``og_title`` and ``og_description``, for
    overrides/main.html, are the same values.
    """
    if page.file.src_uri == NAV_FILE:
        page.meta.setdefault("search", {"exclude": True})
        return
    for key in ("title", "description"):
        if page.meta.get(key):
            page.meta[key] = html.escape(html.unescape(str(page.meta[key])))
        else:
            page.meta.pop(key, None)  # an empty value: the computed one applies
    heading = HEADING.search(CODE_BLOCK.sub("", markdown))
    if "title" not in page.meta:
        if page.is_homepage:
            page.meta["title"] = html.escape(HOME_TITLE)
        elif heading and plain(heading.group(1)) != page.title:
            page.meta["title"] = html.escape(plain(heading.group(1)))
    if "description" not in page.meta:
        if page.file.generated_by:  # an API reference page: ::: optimaru.<module>
            module = re.search(r"^::: ([\w.]+)", markdown, re.M)
            if module:
                summary = module_summary(module.group(1)) or config.site_description
                page.meta["description"] = html.escape(shorten(f"API reference: {summary}"))
            set_preview_meta(page)
            return
        text = first_paragraph(markdown)
        name = plain(heading.group(1)) if heading else page.title
        use_case = re.fullmatch(r"use-cases/[^/]+/(README|extending)\.md", page.file.src_uri)
        if use_case and use_case.group(1) == "extending":
            # The step-by-step pages open alike; the heading names the use case first.
            use_case_name = name.split(":")[0]
            text = f"{use_case_name}: {text}" if text else f"{name}."
        elif use_case and not text:
            text = f"{name} with optimaru, a metaheuristic optimization engine for Python: the model, its constraints and how to solve it."
        if text:
            page.meta["description"] = html.escape(shorten(text))
    set_preview_meta(page)


def module_summary(module: str) -> str:
    """The first paragraph of ``module``'s docstring (a package's __init__.py), read from the source."""
    path = ROOT.joinpath(*module.split("."))
    source = path / "__init__.py" if path.is_dir() else path.with_suffix(".py")
    if not source.is_file():
        return ""
    docstring = ast.get_docstring(ast.parse(source.read_text(encoding="utf-8"))) or ""
    return plain(docstring.split("\n\n")[0])


def set_preview_meta(page) -> None:
    """The link-preview tags' title and description: the page's own, escaped above."""
    for key in ("title", "description"):
        if page.meta.get(key):
            page.meta[f"og_{key}"] = page.meta[key]


def on_post_build(config):
    """Leave the navigation file's page out of the site and its sitemap: it is not a page to read."""
    site = Path(config.site_dir)
    page = site / NAV_FILE.removesuffix(".md")
    if page.is_dir():
        shutil.rmtree(page)
    sitemap = site / "sitemap.xml"
    if sitemap.is_file():
        # The address is site_url + SUMMARY/, or /SUMMARY/ when the site has no site_url.
        url = re.escape(f"{page.name}/")
        xml = re.sub(
            rf"\s*<url>\s*<loc>[^<]*?/?{url}</loc>.*?</url>", "", sitemap.read_text(encoding="utf-8"), flags=re.S
        )
        sitemap.write_text(xml, encoding="utf-8")
        with gzip.GzipFile(site / "sitemap.xml.gz", "wb", mtime=0) as packed:
            packed.write(xml.encode())


def on_page_markdown(markdown, page, config, files):
    set_search_meta(markdown, page, config)
    src = page.file.src_uri  # path inside docs/
    if page.file.generated_by:  # generated pages carry no repository links
        return markdown
    doc_dir = posixpath.dirname(f"docs/{src}")

    def rewrite(match):
        target = match.group(2)
        if re.match(r"^[a-z]+:|^#|^/", target):
            return match.group(0)
        path, sep, fragment = target.partition("#")
        repo_path = posixpath.normpath(posixpath.join(doc_dir, path))
        if repo_path.startswith("docs/") and repo_path != "docs/pypi.md":
            if (ROOT / repo_path).is_dir() and (ROOT / repo_path / "README.md").is_file():
                readme = posixpath.join(path.rstrip("/"), "README.md")
                return f"{match.group(1)}{readme}{sep}{fragment}{match.group(3)}"
            return match.group(0)  # a page of the site
        kind = "tree" if (ROOT / repo_path).is_dir() else "blob"
        url = f"{GITHUB}/{kind}/main/{repo_path}" + (f"#{fragment}" if sep else "")
        return f"{match.group(1)}{url}{match.group(3)}"

    return LINK.sub(rewrite, markdown)
