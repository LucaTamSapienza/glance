"""RND-CODE: fenced code blocks and their syntax colours."""
from e2e import columns, plain, spans, style_of

DOC = """```c
int main(void) { return 0; } // hi
```

```py
def f(): return "s"  # note
```

```zzz
int main = 1; // not highlighted
```

Prose `inline` after.
"""

SPANNING = """```c
/* first
second */
int x;
```
"""


def run(t):
    f = t.note("c.md", DOC)
    out = t.render("-w", 60, f).out
    lines = [l for l in plain(out).split("\n")]
    body = [l.strip() for l in lines if l.strip()]
    t.check("RND-CODE-1", "int main(void) { return 0; } // hi" in body and 'def f(): return "s"  # note' in body
            and not any("```" in l for l in lines))

    kw, name, num, com = (style_of(out, w) for w in ("int", "main", "0", "// hi"))
    t.check("RND-CODE-2", kw and name and num and com and len({kw, name, num, com}) == 4)

    py_kw, py_str, py_com = style_of(out, "def"), style_of(out, '"s"'), style_of(out, "# note")
    t.check("RND-CODE-3", py_kw == kw and py_str not in (None, py_kw) and py_com not in (None, py_kw, py_str))

    unknown = [s for s in spans(out) if "not highlighted" in s[1] or s[1].startswith("int main = 1")]
    t.check("RND-CODE-4", len(unknown) == 1 and "int main = 1; // not highlighted" in unknown[0][1])

    inline, prose = style_of(out, "inline"), style_of(out, "Prose")
    t.check("RND-CODE-5", inline and "48" in inline.split(";") and prose == "0")

    light = t.render("-w", 60, "-l", f).out
    t.check("RND-CODE-6", plain(light) == plain(out) and style_of(light, "int") != kw)

    long = t.render("-w", 60, t.note("long.md", SPANNING)).out
    t.check("RND-CODE-7", style_of(long, "/* first") == style_of(long, "second */") == com
            and style_of(long, "int") == kw)

    tabs = plain(t.render("-w", 40, stdin="```c\nint\ta;\t// 日本語\nlonger\tb;\n```\n").out).split("\n")
    t.check("RND-CODE-9", tabs[0].rstrip() == " int a;  // 日本語" and tabs[1].rstrip() == " longer  b;"
            and [columns(l) for l in tabs[:2]] == [40, 40], tabs)

    code = "** a **\n---\n```\n__ b __"
    held = {"fence": "````\n%s\n````" % code, "tilde": "~~~\n%s\n~~~" % code, "indented": "    " + code.replace("\n", "\n    "),
            "item": "- x\n\n  ````\n  %s\n  ````" % code.replace("\n", "\n  "), "first": "- ````\n  %s\n  ````" % code.replace("\n", "\n  "),
            "quote": "> ````\n> %s\n> ````" % code.replace("\n", "\n> "), "inline": "```not a fence```",
            "title": "Title\n===\n    " + code.replace("\n", "\n    ")}
    after = {k: [l.strip(" │") for l in plain(t.render("-w", 60, stdin=v + "\n\nthen ** bold ** text\n").out).split("\n") if l.strip(" │")]
             for k, v in held.items()}
    t.check("RND-CODE-10", all(l[-1] == "then bold text" and (k == "inline" or l[-5:-1] == code.split("\n")) for k, l in after.items()), after)

    config = t.note("home/.config/glance/config", "theme = nord\n[theme:nord]\nbase = nord\ncode_fg = #010203\nheading1 = #040506\n")
    mine = t.glance(stdin="# Head\n\n```c\nplain;\n```\n").out
    config.path.unlink()
    nord = t.render("--theme", "nord", stdin="# Head\n\n```c\nplain;\n```\n").out
    t.check("RND-CODE-11", "38;2;1;2;3" in (style_of(mine, "plain;") or "") and "38;2;4;5;6" in style_of(mine, "Head")
            and style_of(mine, "plain;").split(";48;")[1] == style_of(nord, "plain;").split(";48;")[1], mine)

    keywords = {"cpp": "class", "go": "func", "js": "const", "tsx": "return", "rs": "fn", "bash": "then", "python": "def", "yaml": "true", "json": "null"}
    looks = {lang: style_of(t.render("-w", 60, stdin="```%s\n- %s x\n```\n" % (lang, w)).out, w) for lang, w in keywords.items()}
    mixed = t.render("-w", 60, stdin="```yaml\nname: x\n```\n```json\n{\"key\": 1}\n```\n```sh\necho $HOME \"a\\\" b\" c\n```\n"
                     "```py\nx = \"\"\"one\ntwo\"\"\"\n```\n```c\n/* open\n```\n```c\nint y;\n```\n").out
    look = {w: style_of(mixed, w) for w in ("name", '"key"', "$HOME", '"a\\" b"', '"""one', 'two"""', "/* open", "int")}
    t.check("RND-CODE-12", set(looks.values()) == {kw} and None not in look.values() and look["name"] == look['"key"']
            and look['"a\\" b"'] == look['"""one'] == look['two"""'] == py_str and look["int"] == kw
            and len({look["name"], look["$HOME"], py_str, kw, com}) == 5, (looks, look))
