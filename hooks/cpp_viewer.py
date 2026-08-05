"""MkDocs hook: wrap deployed .cpp assets in UTF-8 HTML pages.

GitHub Pages serves .cpp as text/x-c without charset=utf-8, so browsers on
Chinese Windows often guess GBK and mojibake UTF-8 comments. HTML responses
include charset=utf-8 in Content-Type.
"""

from __future__ import annotations

import html
from pathlib import Path


def on_post_build(config, **kwargs) -> None:
    site_dir = Path(config["site_dir"])
    for cpp_path in site_dir.rglob("*.cpp"):
        if cpp_path.name.endswith(".cpp.html"):
            continue

        source = cpp_path.read_text(encoding="utf-8")
        depth = len(cpp_path.relative_to(site_dir).parts) - 1
        home_href = "../" * depth if depth else "./"

        viewer_path = cpp_path.with_name(f"{cpp_path.name}.html")
        title = html.escape(cpp_path.name)
        body = html.escape(source)

        viewer_path.write_text(
            f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>{title}</title>
  <style>
    :root {{ color-scheme: light dark; }}
    body {{
      margin: 0;
      font-family: "JetBrains Mono", ui-monospace, "Cascadia Code", monospace;
      font-size: 0.875rem;
      line-height: 1.55;
    }}
    header {{
      padding: 0.75rem 1rem;
      border-bottom: 1px solid #d0d7de;
      font-family: system-ui, sans-serif;
      font-size: 0.9rem;
    }}
    header a {{ color: #0969da; text-decoration: none; }}
    header a:hover {{ text-decoration: underline; }}
    pre {{
      margin: 0;
      padding: 1rem;
      overflow: auto;
      tab-size: 4;
    }}
    @media (prefers-color-scheme: dark) {{
      body {{ background: #0d1117; color: #e6edf3; }}
      header {{ border-color: #30363d; }}
      header a {{ color: #58a6ff; }}
    }}
  </style>
</head>
<body>
  <header>
    <a href="{home_href}">返回站点首页</a>
    · <a href="{title}">下载原始 .cpp</a>
  </header>
  <pre><code>{body}</code></pre>
</body>
</html>
""",
            encoding="utf-8",
        )
