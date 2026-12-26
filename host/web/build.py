#!/usr/bin/env python3
"""T360 D8: the host's web page as one document in the application.

    host/web/build.py            write host/app/lib/webui_pkg.inc from the files of host/web/
    host/web/build.py --check    read the .inc and compare it with the sources (what lint runs); exit 1 on a difference

The sources stay apart (index.html, style.css, client.js, pages.js, app.js, brand.ttf). The page is ONE document: the style, the font (as a data URI) and the script (the three
modules as one) are written into index.html, so a browser needs one request. The generator computes the SHA-256 of the script and of the style and writes the Content-Security-Policy
that names exactly those two (WEBUI_PKG_CSP); gzip level 9 with no time stamp, one array, a version of the first 8 hex digits of the SHA-256 over the sources. The document is
served at "/" and is at most 60 KB packed (D8, D29). --check compares the unpacked document and the policy, not the packed bytes, so a different zlib on another machine does not make lint red.
"""
import base64
import gzip
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "app", "lib", "webui_pkg.inc")
SRC = ["index.html", "style.css", "client.js", "pages.js", "app.js", "brand.ttf"]
MAX_FILES = 16
MAX_PACKED = 60 * 1024
INDEX_TYPE = "text/html; charset=utf-8"


def sources():
    out = []
    for name in SRC:
        p = os.path.join(HERE, name)
        if os.path.exists(p):
            with open(p, "rb") as f:
                out.append((name, f.read()))
    return out


def version(files):
    h = hashlib.sha256()
    for name, data in files:
        h.update(name.encode() + b"\0" + data + b"\0")
    return h.hexdigest()[:8]


def module_text(files):
    """The page's script as one module: client.js, pages.js (its exports as the object P) and app.js, with their import and export words taken out."""
    src = {n: d.decode() for n, d in files if n != "brand.ttf"}
    client = re.sub(r"^export ", "", src["client.js"], flags=re.M)
    pages = src["pages.js"]
    names = re.findall(r"^export (?:async )?(?:const|function) (\w+)", pages, re.M)
    pages = re.sub(r"^export ", "", pages, flags=re.M)
    app = re.sub(r"^import .*$\n?", "", src["app.js"], flags=re.M)
    return client + "\nconst P = (() => {\n" + pages + "\nreturn { " + ", ".join(names) + " }\n})()\n" + app


def balance(js):
    """The shape of the script, with no JavaScript engine in the lint image: strings, templates, regular expressions and comments are skipped and every ( [ { must meet its partner in order.
    Returns None, or the line and the text of the first fault. A closing brace that a line comment swallowed (`code // text }`) leaves an opener open and is caught here."""
    pair = {")": "(", "]": "[", "}": "{"}
    stack = []                                   # (char, line); a template's `${` is pushed as "$"
    i, n, line, prev = 0, len(js), 1, ""         # prev = the last significant character, to tell a regular expression from a division
    words = ("return", "typeof", "case", "in", "of", "delete", "void", "throw", "new", "else", "do", "yield", "await")
    while i < n:
        c = js[i]
        if c == "\n":
            line += 1
            i += 1
        elif c in " \t\r":
            i += 1
        elif js.startswith("//", i):
            j = js.find("\n", i)
            i = n if j < 0 else j
        elif js.startswith("/*", i):
            j = js.find("*/", i + 2)
            if j < 0:
                return line, "a comment that does not end"
            line += js.count("\n", i, j)
            i = j + 2
        elif c in "'\"":
            j = i + 1
            while j < n and js[j] != c:
                if js[j] == "\n":
                    return line, "a string that does not end"
                j += 2 if js[j] == "\\" else 1
            i, prev = j + 1, c
        elif c == "`" or (c == "}" and stack and stack[-1][0] == "$"):
            if c == "}":
                stack.pop()
            j = i + 1
            while j < n and js[j] != "`":
                if js[j] == "\\":
                    j += 1
                elif js.startswith("${", j):
                    stack.append(("$", line))
                    break
                elif js[j] == "\n":
                    line += 1
                j += 1
            if j >= n:
                return line, "a template that does not end"
            i, prev = (j + 2 if js[j] != "`" else j + 1), "`"
        elif c == "/":
            tail = js[max(0, i - 12):i].rstrip()
            if prev == "" or prev in "(,=:[!&|?{};+-*%<>~^" or any(tail.endswith(w) for w in words):
                j, cls = i + 1, False
                while j < n and (js[j] != "/" or cls):
                    if js[j] == "\n":
                        return line, "a regular expression that does not end"
                    cls = (js[j] == "[") or (cls and js[j] != "]")
                    j += 2 if js[j] == "\\" else 1
                i, prev = j + 1, "/"
            else:
                i, prev = i + 1, c
        else:
            if c in "([{":
                stack.append((c, line))
            elif c in ")]}":
                if not stack or stack[-1][0] != pair[c]:
                    return line, "%r closes nothing that is open%s" % (c, "" if not stack else " (open: %r of line %d)" % stack[-1])
                stack.pop()
            if not c.isspace():
                prev = c
            i += 1
    if stack:
        return stack[-1][1], "%r is never closed" % stack[-1][0]
    return None


def syntax_ok(js):
    """balance() always; the engine's own parser too (`node --check`) where one is installed (a Mac, not the lint image). Prints the fault and returns False."""
    bad = balance(js)
    if bad:
        print("web package: the script does not parse: line %d of the joined script: %s" % bad)
        return False
    node = shutil.which("node")
    if node:
        with tempfile.NamedTemporaryFile("w", suffix=".mjs", delete=False) as f:
            f.write(js)
        r = subprocess.run([node, "--check", f.name], capture_output=True, text=True)
        os.unlink(f.name)
        if r.returncode:
            print("web package: the script does not parse (node --check): " + r.stderr.strip().splitlines()[-1:][0] if r.stderr.strip() else "web package: node --check failed")
            return False
    return True


def sri(data):
    return "'sha256-" + base64.b64encode(hashlib.sha256(data).digest()).decode() + "'"


def document(files):
    """(html bytes, csp) : the one page. Script, style and the font are in it; the policy names the hashes of the script and the style and nothing else may run or load."""
    src = {n: d for n, d in files}
    css = src["style.css"].decode().replace("url(brand.ttf)", "url(data:font/ttf;base64," + base64.b64encode(src["brand.ttf"]).decode() + ")")
    js = module_text(files)
    if not syntax_ok(js):
        raise SystemExit("build.py: the script of the page does not parse")
    if "</script" in js.lower() or "<!--" in js:
        raise SystemExit("build.py: the script holds a sequence that ends an inline script")
    if "</style" in css.lower():
        raise SystemExit("build.py: the style holds a sequence that ends an inline style")
    html = src["index.html"].decode()
    for token in ("<!--STYLE-->", "<!--SCRIPT-->"):
        if html.count(token) != 1:
            raise SystemExit("build.py: index.html needs %s once" % token)
    html = html.replace("<!--STYLE-->", "<style>" + css + "</style>").replace("<!--SCRIPT-->", '<script type="module">' + js + "</script>")
    csp = ("default-src 'none'; script-src %s; style-src %s; font-src data:; img-src data:; connect-src 'self' ws:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
           % (sri(js.encode()), sri(css.encode())))
    return html.encode(), csp


def served(files):
    """[(name, type, bytes)] as the host sends them (one document) and its policy; the version is the first 8 hex digits of the SHA-256 over the sources."""
    v = version(files)
    html, csp = document(files)
    return v, [("index.html", INDEX_TYPE, html)], csp


def render(files):
    v, out, csp = served(files)
    lines = ["// Generated by host/web/build.py from the files of host/web/ (T360 D8). Do not edit; tools/check_web_pkg.py is red when it differs.",
             '#define WEBUI_PKG_VERSION "%s"' % v, '#define WEBUI_PKG_CSP "%s"' % csp]
    total = 0
    entries = []
    for i, (name, typ, data) in enumerate(out):
        z = gzip.compress(data, 9, mtime=0)
        total += len(z)
        body = ",".join("0x%02x" % b for b in z)
        body = re.sub(r"((?:0x..,){24})", r"\1\n", body)
        lines.append("static const unsigned char webpkg_%d[%d] = {\n%s\n};" % (i, len(z), body))
        entries.append('{"%s", "%s", webpkg_%d, %d, %d}' % (name, typ, i, len(z), len(data)))
    if total > MAX_PACKED:
        raise SystemExit("build.py: %d bytes packed, at most %d (T360 D8)" % (total, MAX_PACKED))
    lines.append("static const WebPkgFile webpkg_files[] = {\n    %s\n};" % ",\n    ".join(entries))
    lines.append("#define WEBUI_PKG_COUNT %d" % len(out))
    return "\n".join(lines) + "\n", total


def parse(text):
    """The .inc back: (version, csp, {name: unpacked bytes})."""
    v = re.search(r'#define WEBUI_PKG_VERSION "([0-9a-f]{8})"', text)
    c = re.search(r'#define WEBUI_PKG_CSP "([^"]*)"', text)
    arrays = {int(m.group(1)): bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", m.group(3)))
              for m in re.finditer(r"static const unsigned char webpkg_(\d+)\[(\d+)\] = \{(.*?)\};", text, re.S)}
    names = re.findall(r'\{"([^"]+)", "[^"]+", webpkg_(\d+), \d+, \d+\}', text)
    return (v.group(1) if v else None), (c.group(1) if c else None), {n: gzip.decompress(arrays[int(i)]) for n, i in names}


def check():
    v, want, csp = served(sources())
    try:
        with open(OUT) as f:
            got_v, got_csp, got = parse(f.read())
    except FileNotFoundError:
        print("web package: %s is missing; run host/web/build.py" % OUT)
        return 1
    want = {n: d for n, _t, d in want}
    with open(OUT) as f:
        packed = sum(int(m) for m in re.findall(r"static const unsigned char webpkg_\d+\[(\d+)\]", f.read()))
    if packed > MAX_PACKED:
        print("web package: %d bytes packed, at most %d (T360 D8)" % (packed, MAX_PACKED))
        return 1
    if got_v != v or got != want or got_csp != csp:
        print("web package: webui_pkg.inc differs from host/web/ (version %s, sources %s); run host/web/build.py" % (got_v, v))
        return 1
    print("web package: %s, one document of %d bytes, policy %d bytes" % (v, len(want["index.html"]), len(csp)))
    return 0


def main(argv):
    if "--check" in argv:
        return check()
    text, total = render(sources())
    with open(OUT, "w") as f:
        f.write(text)
    print("web package: version %s, one document, %d bytes packed" % (re.search(r'"(.{8})"', text).group(1), total))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
