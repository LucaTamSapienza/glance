"""RND-HTML: self-contained HTML from glance-render --html and glance --export."""
import base64
import re
import subprocess

import e2e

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

    # A disk that takes only the first blocks of the page. The shell sets the limit:
    # Python code between fork and exec can hang while other scenarios run.
    with open(t.dir / "cut.html", "wb") as cut:
        r = subprocess.run(["/bin/sh", "-c", "trap '' XFSZ; ulimit -f 1; exec \"$0\" --html \"$1\"",
                            str(e2e.bin_dir() / "glance-render"), str(f)],
                           stdout=cut, stderr=subprocess.PIPE, env=t.env(), timeout=20)
    t.check("RND-HTML-20", r.returncode == 1 and b"write failed" in r.stderr)

    missing = t.glance("--export", t.dir / "nope.md", code=None)
    t.check("RND-HTML-7", missing.code == 1 and not (t.dir / "nope.html").exists()
            and t.render("--html", t.dir / "nope.md", code=None).code == 1)

    def main_of(md):
        return t.render("--html", stdin=md).out.split("<main>\n")[1].split("</main>")[0]

    t.check("RND-HTML-9", main_of("text\n---\nnext\n") == "<p>text</p>\n<hr>\n<p>next</p>\n"
            and main_of("a **bold ** b, __ x __\n") == "<p>a <strong>bold</strong> b, <strong>x</strong></p>\n"
            and main_of("```\na\n---\n** x **\n```\n") == "<pre><code>a\n---\n** x **</code></pre>\n")
    t.check("RND-HTML-13", main_of("[a](http://h/?x=1&amp;y=2) ![b &amp; &copy;](data:,&amp;)\n")
            == '<p><a href="http://h/?x=1&amp;y=2">a</a> <img src="data:,&amp;" alt="b &amp; &copy;"></p>\n')
    nul = t.render("--html", stdin="---\nk: a\0b\n---\n`c\0d`\n\n```\ne\0f\n```\n\n<i>g\0h</i>\n\nlast\n").out
    t.check("RND-HTML-14", all(a + "\ufffd" + b in nul for a, b in ("ab", "cd", "ef", "gh"))
            and "\0" not in nul and "<p>last</p>\n</main>\n</body>\n</html>\n" in nul)

    # The person's config decides the theme, its own palettes included, unless --theme names another.
    config = t.home / ".config" / "glance" / "config"
    config.parent.mkdir(parents=True)
    config.write_text("theme = mine\n[theme:mine]\nbase = github-light\nheading1 = #ff00aa\n")
    t.glance("--export", f)
    mine = (t.dir / "a.html").read_text()
    named = t.render("--html", "--theme", "mine", f).out
    config.write_text("[theme:mine]\nbase = github-light\nheading1 = #ff00aa\n")
    t.check("RND-HTML-15", "h1{color:#ff00aa" in mine and mine == named and body_background(mine) == light
            and t.render("--html", f).out == html)
    config.unlink()

    # The note itself is never the output, by any of its names.
    page = t.note("page.html", "# source\n")
    (t.dir / "alias.html").symlink_to("page.html")
    own = [t.glance("--export", *a, code=None) for a in ((page,), (page, page), (page, t.dir / "alias.html"))]
    t.check("RND-HTML-16", all(r.code == 1 and "wrote" not in r.err for r in own) and page.read() == "# source\n")
    folder = [t.glance("--export", t.dir / "sub", code=None), t.render("--html", t.dir / "sub", code=None),
              t.glance("--export", f, t.dir / "sub", code=None)]
    t.check("RND-HTML-17", all(r.code == 1 and "wrote" not in r.err for r in folder) and not (t.dir / "sub.html").exists())

    # A stand-in converter, so PDF export is tested without a real one: first on PATH, before any Chrome.
    tool = t.dir / "bin" / "weasyprint"
    tool.parent.mkdir()
    env, t.env = t.env, lambda: dict(env(), PATH="%s:/usr/bin:/bin" % tool.parent)

    def converter(script):
        tool.write_text("#!/bin/sh\n" + script)
        tool.chmod(0o755)

    out = t.note("-out.pdf", "%PDF old %%EOF")
    converter('grep -q "<strong>bold</strong>" "$1" || exit 1\nprintf "%PDF-1.4 half" > "$2"\nsleep 1\nprintf " whole %%%%EOF" >> "$2"\n'
              .replace("%PDF", "%%PDF"))
    r = t.glance("--export", f, "-out.pdf")
    t.check("RND-HTML-18", r.code == 0 and "wrote -out.pdf" in r.err and out.read() == "%PDF-1.4 half whole %%EOF"
            and not [p for p in t.dir.iterdir() if "glance-" in p.name])
    t.env = env

    page = t.render("--html", stdin=b"\xef\xbb\xbf# Top\n\na\x1bb caf\xe9\n").out
    t.check("RND-HTML-21", "<h1>Top</h1>" in page and "<p>a\u241bb caf\ufffd</p>" in page)
