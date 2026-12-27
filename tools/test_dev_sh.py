#!/usr/bin/env python3
"""T278 D13: what tools/dev.sh pushes to the public repository. A throw-away repository with a bare origin, a stand-in for gh (it knows no run, so the script ends after its push) and for
sleep: tracked changes go, an untracked file stops the run unless --add or --untracked names it, an ignored one never goes, and without the public-tree check or the hook nothing goes."""
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CHECK = """import subprocess, sys
bad = b"SECRET" in subprocess.run(["git", "grep", "-h", "SECRET", sys.argv[2], "--", ":!tools"], capture_output=True).stdout
print("PUBLIC-TREE: a hit" if bad else "clean")
sys.exit(1 if bad else 0)
"""
# the pushed tree, as the hook of a push sees it
HOOK = """#!/usr/bin/env bash
# tools/check_public_tree.py
while read -r _ sha _ _; do [ "$sha" = 0000000000000000000000000000000000000000 ] || { git ls-tree -r --name-only "$sha"; git show "$sha:a.txt"; } > "$PUSHED"; done
"""


class DevSh(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.d, self.bin = os.path.join(self.tmp, "w"), os.path.join(self.tmp, "bin")
        self.pushed = os.path.join(self.tmp, "pushed")
        self.env = {"PATH": self.bin + ":" + os.environ["PATH"], "HOME": self.tmp, "TMPDIR": self.tmp, "PUSHED": self.pushed, "GIT_CONFIG_NOSYSTEM": "1"}
        for n, t in (("gh", "#!/bin/sh\n[ \"$1\" = repo ] && echo o/r\nexit 0\n"), ("sleep", "#!/bin/sh\nexit 0\n")):
            self.write(os.path.join(self.bin, n), t, True)
        self.git("init", "-q", "--bare", os.path.join(self.tmp, "origin"), cwd=self.tmp)
        self.git("init", "-q", "-b", "topic", self.d, cwd=self.tmp)
        for k, v in (("user.name", "t"), ("user.email", "t@example.com"), ("core.hooksPath", ".githooks")):
            self.git("config", k, v)
        os.makedirs(os.path.join(self.d, "tools"))
        shutil.copy(os.path.join(ROOT, "tools", "dev.sh"), os.path.join(self.d, "tools", "dev.sh"))
        self.write("tools/check_public_tree.py", CHECK)
        self.write(".githooks/pre-push", HOOK, True)
        self.write("a.txt", "old\n")
        self.write(".gitignore", ".ci/\nprivate/\n")
        self.git("add", ".")
        self.git("commit", "-q", "-m", "base")
        self.git("remote", "add", "origin", os.path.join(self.tmp, "origin"))
        self.git("push", "-q", "--no-verify", "origin", "topic:integration")
        self.git("fetch", "-q")
        self.write("a.txt", "changed\n")
        self.write("private/x", "p")

    def write(self, name, text, run=False):
        p = os.path.join(self.d, name)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "w").write(text)
        if run:
            os.chmod(p, 0o755)

    def git(self, *a, cwd=None):
        subprocess.run(["git", *a], cwd=cwd or self.d, env=self.env, check=True, capture_output=True)

    def dev(self, *a):
        """(output, the pushed files and the content of a.txt, or None when nothing was pushed)"""
        r = subprocess.run(["bash", "tools/dev.sh", "build", *a], cwd=self.d, env=self.env, capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)                  # the stand-in never starts a run
        return r.stdout + r.stderr, open(self.pushed).read().split() if os.path.exists(self.pushed) else None

    def test_tracked_changes_go(self):
        out, got = self.dev()
        self.assertIn("GitHub started no run", out)
        self.assertEqual(sorted(got), sorted([".dev-run", ".githooks/pre-push", ".gitignore", "a.txt", "tools/check_public_tree.py", "tools/dev.sh", "changed"]))

    def test_an_untracked_file_stops_the_run(self):
        self.write("notes one.txt", "n")
        self.write("new/b.c", "b")
        out, got = self.dev()
        self.assertIsNone(got)
        self.assertIn("  notes one.txt", out)
        self.assertIn("  new/b.c", out)
        self.assertNotIn("private/x", out)
        out, got = self.dev("--add", "new")                   # one named, the other still stops it
        self.assertIsNone(got)
        self.assertNotIn("  new/b.c", out)

    def test_named_untracked_files_go(self):
        self.write("new/b.c", "b")
        out, got = self.dev("--add", "new/b.c")
        self.assertIn("  new/b.c", out)
        self.assertIn("new/b.c", got)
        os.unlink(self.pushed)
        self.write("c.txt", "c")
        out, got = self.dev("--untracked")
        self.assertIn("  c.txt", out)
        self.assertTrue({"new/b.c", "c.txt"} <= set(got))
        self.assertNotIn("private/x", got)

    def test_an_ignored_file_cannot_be_named(self):
        out, got = self.dev("--add", "private/x")
        self.assertIsNone(got)
        self.assertIn("no untracked file of that name", out)

    def test_the_check_of_the_commit_refuses(self):
        self.write("a.txt", "SECRET\n")
        out, got = self.dev()
        self.assertIsNone(got)
        self.assertIn("PUBLIC-TREE: a hit", out)

    def test_without_the_check_or_the_hook_nothing_goes(self):
        self.git("config", "core.hooksPath", "nowhere")
        out, got = self.dev()
        self.assertIsNone(got)
        self.assertIn("pre-push hook", out)
        self.git("config", "core.hooksPath", ".githooks")
        os.unlink(os.path.join(self.d, "tools", "check_public_tree.py"))
        out, got = self.dev()
        self.assertIsNone(got)
        self.assertIn("check_public_tree.py is missing", out)


if __name__ == "__main__":
    unittest.main(verbosity=1)
