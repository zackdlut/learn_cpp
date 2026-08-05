"""MkDocs hook: generate companion pages for .cpp demo sources.

Static .cpp files are served without charset=utf-8 on GitHub Pages, and
navigation.instant cannot load standalone .cpp/.cpp.html assets (404 in SPA).
Companion Markdown pages render the source with UTF-8.

Large demos must NOT go through Pygments + line_spans: that emits ~10k <span>
nodes and Edge often paints an empty code box. Use a plain <pre><code> instead.
"""

from __future__ import annotations

import html
from pathlib import Path


def _is_demo_cpp(path: Path) -> bool:
    parts = path.parts
    return path.suffix == ".cpp" and "gcm.cache" not in parts


def on_pre_build(config, **kwargs) -> None:
    docs_dir = Path(config["docs_dir"])
    repo_url = (config.get("repo_url") or "").rstrip("/")
    repo_branch = "main"
    expected: set[Path] = set()

    for cpp_path in docs_dir.rglob("*.cpp"):
        if not _is_demo_cpp(cpp_path):
            continue

        rel = cpp_path.relative_to(docs_dir).as_posix()
        md_path = cpp_path.with_name(f"{cpp_path.name}.md")
        expected.add(md_path)

        download_url = (
            f"{repo_url}/blob/{repo_branch}/docs/{rel}"
            if repo_url
            else cpp_path.name
        )
        source = html.escape(cpp_path.read_text(encoding="utf-8"))

        # markdown="0" keeps the raw HTML; avoid ``` fences (Pygments/line_spans).
        md_path.write_text(
            f"""---
title: {cpp_path.name}
---

# {cpp_path.name}

[在 GitHub 查看原始 `.cpp`]({download_url}){{: target=_blank rel=noopener }}

<div class="highlight language-cpp cpp-source-view" markdown="0">
<pre><code>{source}</code></pre>
</div>
""",
            encoding="utf-8",
        )

    for md_path in docs_dir.rglob("*.cpp.md"):
        if md_path not in expected:
            md_path.unlink(missing_ok=True)
