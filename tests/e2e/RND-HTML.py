"""RND-HTML: self-contained HTML from glance-render --html and glance --export."""
import re

DOC = """# T [[wiki]]

a **bold** and a < b & c, ![alt](p.png)

```py
def f(): pass
```

- [x] done

| a | b |
|---|---|
| 1 | 2 |
"""


def body_background(html):
    return re.search(r"^body\{background:(#[0-9a-f]+)", html, re.M).group(1)


def run(t):
    f = t.note("a.md", DOC)
    r = t.render("--html", f)
    html = r.out
    t.check("RND-HTML-1", r.code == 0 and html.lstrip().startswith("<!DOCTYPE html>") and "<title>a.md</title>" in html
            and '<meta charset="utf-8">' in html and "<style>" in html and "<link" not in html
            and "<script" not in html and "http://" not in html.split("<body>")[0]
            and html.rstrip().endswith("</html>"))

    body = html.split("<body>")[1]
    t.check("RND-HTML-2", "<h1>T " in body and '<a class="wikilink" href="wiki">wiki</a>' in body
            and "<strong>bold</strong>" in body and "<table>" in body and "<th>a</th>" in body
            and "<td>2</td>" in body and '<input type="checkbox" disabled checked>' in body
            and '<span class="hl-k">def</span>' in body and '<img src="p.png" alt="alt">' in body)
    t.check("RND-HTML-3", "a &lt; b &amp; c" in body)

    dark = body_background(html)
    light = body_background(t.render("--html", "-l", f).out)
    named = body_background(t.render("--html", "--theme", "github-light", f).out)
    t.check("RND-HTML-4", dark != light and light == named)

    out = t.glance("--export", f)
    t.check("RND-HTML-5", out.code == 0 and (t.dir / "a.html").exists() and (t.dir / "a.html").read_text() == html)
    t.glance("--export", f, t.dir / "chosen.html")
    t.check("RND-HTML-6", (t.dir / "chosen.html").exists() and (t.dir / "chosen.html").read_text() == html)

    missing = t.glance("--export", t.dir / "nope.md", code=None)
    t.check("RND-HTML-7", missing.code == 1 and not (t.dir / "nope.html").exists()
            and t.render("--html", t.dir / "nope.md", code=None).code == 1)
