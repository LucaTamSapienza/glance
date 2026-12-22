"""RND-HTML: self-contained HTML from glance-render --html and glance --export."""
import base64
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

    # Files that start like the images they are; the bytes must come back unchanged.
    pics = {"my pic&1.png": ("image/png", b"\x89PNG\r\n\x1a\n" + bytes(range(256))),
            "b.jpg": ("image/jpeg", b"\xff\xd8\xff\xe0" + bytes(300)), "c.svg": ("image/svg+xml", b"<svg></svg>")}
    (t.dir / "sub" / "img").mkdir(parents=True)
    for name, (_, data) in pics.items():
        (t.dir / "sub" / "img" / name).write_bytes(data)
    note = t.note("sub/pics.md", "![one](img/my%20pic&1.png)\n\n<p><IMG width='40' src='img/b.jpg' alt=\"x > y\"></p>\n\n"
                  "![three](<img/c.svg>)\n\n`<img src=\"img/c.svg\">`\n")
    page = t.render("--html", note)
    uris = re.findall(r"src=[\"']data:([\w/+]+);base64,([A-Za-z0-9+/=]+)[\"']", page.out)
    t.check("RND-HTML-10", [(m, base64.b64decode(b)) for m, b in uris] == list(pics.values())
            and "<IMG width='40' src='data:" in page.out and "' alt=\"x > y\"></p>" in page.out
            and '&lt;img src="img/c.svg"&gt;' in page.out and page.err == ""
            and t.glance("--export", note).code == 0 and (t.dir / "sub" / "pics.html").read_text() == page.out)

    secret = t.note("secret.png", "PRIVATE KEY")
    stay = t.note("stay.md", "![a](https://example.com/a.png) ![b](gone.png) ![c](secret.png) ![d](data:image/gif;base64,R0lG)\n")
    kept = t.glance("--export", stay)
    out = (t.dir / "stay.html").read_text()
    t.check("RND-HTML-11", kept.code == 0 and secret.read() == "PRIVATE KEY" and all('src="%s"' % u in out for u in (
        "https://example.com/a.png", "gone.png", "secret.png", "data:image/gif;base64,R0lG"))
            and all(s in kept.err for s in ("a.png (remote)", "gone.png (not found)", "secret.png (not an image)"))
            and "R0lG" not in kept.err)

    md = "# T\n\na\n\n---\n\nb\n"
    plain_body = t.render("--html", stdin=md).out.split("<main>\n")[1]
    front = t.render("--html", stdin="---\ntitle: a <b> & c\ntags:\n  - x\n---\n" + md).out.split("<main>\n")[1]
    t.check("RND-HTML-12", front == '<pre class="frontmatter">title: a &lt;b&gt; &amp; c\ntags:\n  - x\n</pre>\n' + plain_body)

    missing = t.glance("--export", t.dir / "nope.md", code=None)
    t.check("RND-HTML-7", missing.code == 1 and not (t.dir / "nope.html").exists()
            and t.render("--html", t.dir / "nope.md", code=None).code == 1)
