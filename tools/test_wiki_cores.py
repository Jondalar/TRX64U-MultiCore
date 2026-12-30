#!/usr/bin/env python3
"""T394 S1, S2, S3: tools/wiki_cores.py on a made-up registry folder and page.

  python3 -I tools/test_wiki_cores.py
"""
import contextlib
import io
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wiki_cores as W  # noqa: E402

OUTSIDE = ["# Cores\r\n\r\nText before, a | pipe and an umlaut ä.\r\n", "\r\n## Project\n\n", "\n\n## Community\n\n",
           "\n| Atari 2600 | by hand |\n\n## Unmanaged\n\n", "\n\n## Works\n\n| Host | by hand |\n\n", "\n\nText after, no newline at the end"]


def page():
    out = OUTSIDE[0]
    for k, after in zip(W.BLOCKS, OUTSIDE[1:]):
        out += W.BEGIN % k + "\nold table\n" + W.END % k + after
    return out


def outside(p):
    out = []
    for k in W.BLOCKS:
        head, p = p.split(W.BEGIN % k, 1)
        out.append(head)
        p = p.split(W.END % k, 1)[1]
    return out + [p]


class WikiCores(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.reg, self.wiki = os.path.join(tmp.name, "registry"), os.path.join(tmp.name, "wiki")
        for d in (os.path.join(self.reg, "cores"), os.path.join(self.reg, "notes"), self.wiki):
            os.makedirs(d)
        self.put(self.wiki, "Cores.md", page())

    def put(self, root, rel, data):
        with open(os.path.join(root, rel), "w", encoding="utf-8", newline="") as f:
            f.write(data)

    def get(self):
        with open(os.path.join(self.wiki, "Cores.md"), encoding="utf-8", newline="") as f:
            return f.read()

    def entry(self, cid, name, maintainer="Jondalar", repo=None, state="maintained", kind="core", version="1.0.0", parts=("t50",), listed=None):
        repo = repo or "made-up/" + cid
        t = 'id = "%s"\nname = "%s"\nkind = "%s"\nstate = "%s"\nmaintainer = "%s"\nrepository = "%s"\n' % (cid, name, kind, state, maintainer, repo)
        t += 'listed = "%s"\n' % listed if listed else ""
        for p in parts:
            t += '\n[%s]\nversion = "%s"\nurl = "https://github.com/%s/releases/download/v1/%s_%s.cor"\n' % (p, version, repo, cid, p)
        self.put(self.reg, "cores/%s.toml" % cid, t)

    def run_tool(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            W.main([self.reg, self.wiki])
        return out.getvalue().strip()

    def block(self, k):
        return self.get().split(W.BEGIN % k, 1)[1].split(W.END % k, 1)[0].strip().split("\n")[2:]

    def test_s1_a_new_version_changes_the_tables_and_nothing_else(self):
        self.entry("demo", "Demo", version="1.0.0", parts=("t50", "t100"))
        self.assertEqual(self.run_tool(), "Cores.md: changed")
        self.assertIn("[1.0.0](https://github.com/made-up/demo/releases/download/v1/demo_t50.cor)", self.block("project")[0])
        self.assertEqual(self.run_tool(), "Cores.md: up to date")
        self.entry("demo", "Demo", version="1.1.0")
        self.assertEqual(self.run_tool(), "Cores.md: changed")
        row = self.block("project")[0]
        self.assertEqual(row, "| Demo | `demo` | [Jondalar](https://github.com/Jondalar) | [1.1.0](https://github.com/made-up/demo/releases/download/v1/demo_t50.cor) "
                              "| – | maintained | [README](https://github.com/made-up/demo#readme) | [made-up/demo](https://github.com/made-up/demo) |")
        self.assertEqual(outside(self.get()), outside(page()))

    def test_s1_a_missing_marker_is_an_error_and_changes_nothing(self):
        self.entry("demo", "Demo")
        broken = page().replace(W.END % "works", "")
        self.put(self.wiki, "Cores.md", broken)
        with self.assertRaises(SystemExit):
            self.run_tool()
        self.assertEqual(self.get(), broken)

    def test_s2_the_four_groups_hidden_and_test_entries(self):
        self.entry("host-x", "Host X", kind="host", repo="Jondalar/x")
        self.entry("ours", "Ours", repo="Jondalar/ours")
        self.entry("org", "Org core")
        self.entry("play", "Play | <b>[x]</b>", state="experimental", repo="Jondalar/play")
        self.entry("zed", "Zed", maintainer="newperson", repo="newperson/zed", state="experimental")
        self.entry("test", "Tried", state="experimental", listed="test")
        self.entry("gone", "Gone", listed="hidden")
        self.entry("fix", "Fix", kind="patch")
        self.run_tool()
        ids = {k: [r.split("`")[1] for r in self.block(k)] for k in W.GROUPS}
        self.assertEqual(ids, {"trx64": ["host-x", "ours"], "project": ["org"], "community": ["zed"], "unmanaged": ["play", "test"]})
        self.assertIn("| Tried (test entry) |", self.block("unmanaged")[1])
        self.assertIn("| Play &#124; &lt;b&gt;\\[x\\]&lt;/b&gt; |", self.block("unmanaged")[0])
        self.assertNotIn("Gone", self.get())
        self.assertNotIn("Fix", self.get())

    def test_s3_the_notes_stand_in_the_tables_and_a_release_leaves_them(self):
        self.entry("demo", "Demo")
        self.entry("mute", "Mute")
        self.entry("host-x", "Host X", kind="host")
        notes = 'works = "Boots, [manual](https://example.org/m)"\nmissing = "No tape"\ndocs = "https://example.org/docs"\n'
        self.put(self.reg, "notes/demo.toml", notes)
        self.put(self.reg, "notes/host-x.toml", 'works = "by hand on the page"\n')
        self.run_tool()
        want = ["| Demo | Boots, [manual](https://example.org/m) | No tape |"]
        self.assertEqual(self.block("works"), want)
        self.assertIn("| [docs](https://example.org/docs) |", self.block("project")[0])
        self.entry("demo", "Demo", version="2.0.0")                 # what a release does: it writes the entry anew, the notes are another file
        self.run_tool()
        self.assertEqual(self.block("works"), want)
        self.assertIn("[2.0.0]", self.block("project")[0])
        self.put(self.reg, "notes/mute.toml", 'missing = "Sound"\n')
        self.run_tool()
        self.assertEqual(self.block("works")[1], "| Mute | – | Sound |")


if __name__ == "__main__":
    unittest.main()
