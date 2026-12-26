#!/usr/bin/env python3
"""Unit check of the `# known red: #N | text` mark of tests/ui/runner.py: a failure with the text is tolerated, any other failure is red, the mark ends at a Scenario line."""
import os
import re
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tests", "ui"))
import runner  # noqa: E402
import steps  # noqa: E402

FEATURE = """Feature: mark
  Scenario: one
    Given a step
    # known red: #9 | the still is wrong
    Then a failing step
    And a passing step
  Scenario: two
    Then a failing step
"""


class Ctx:
    scenario = "f__s"

    def attach_failure(self):
        return None


class KnownRed(unittest.TestCase):
    def setUp(self):
        self.saved = steps.STEPS
        self.msg = "the still is wrong: 3 blocks"
        def fail(c):
            raise steps.AssertionFailed(self.msg)
        steps.STEPS = [(re.compile("a step"), lambda c: None), (re.compile("a passing step"), lambda c: None), (re.compile("a failing step"), fail)]
        runner.SKIPPED.clear()
        fd, self.path = tempfile.mkstemp(suffix=".feature")
        os.write(fd, FEATURE.encode())
        os.close(fd)
        self.f = runner.parse(self.path)

    def tearDown(self):
        steps.STEPS = self.saved
        os.unlink(self.path)

    def test_parse(self):
        one, two = self.f.scenarios[0][1], self.f.scenarios[1][1]
        self.assertEqual(one[1][3], ("#9", "the still is wrong"))
        self.assertIsNone(one[0][3])
        self.assertIsNone(two[0][3])      # the mark does not cross the Scenario line

    def test_known_message_is_tolerated(self):
        out = []
        runner.run_steps(Ctx(), self.f.scenarios[0][1], "", out)
        self.assertEqual(len(runner.SKIPPED), 1)
        self.assertTrue(any("SKIPPED out loud: #9" in o for o in out))

    def test_other_message_is_red(self):
        self.msg = "something else broke"
        with self.assertRaises(steps.AssertionFailed):
            runner.run_steps(Ctx(), self.f.scenarios[0][1], "", [])
        self.assertEqual(runner.SKIPPED, [])

    def test_unmarked_failure_is_red(self):
        with self.assertRaises(steps.AssertionFailed):
            runner.run_steps(Ctx(), self.f.scenarios[1][1], "", [])

    def test_mark_without_text_is_refused(self):
        with open(self.path, "w") as h:
            h.write("Feature: x\n  Scenario: s\n    # known red: #9\n    Then a failing step\n")
        with self.assertRaises(SystemExit):
            runner.parse(self.path)

    def test_nothing_ran_is_red(self):
        with open(self.path, "w") as h:
            h.write("# no-emulator\nFeature: x\n  Scenario: s\n    Then a step\n")
        self.assertEqual(runner.main([self.path]), 0)
        self.assertEqual(runner.main([self.path, "--only", "no such scenario"]), 1)
        with open(self.path, "w") as h:
            h.write("# core: diag+ovtest\nFeature: x\n  Scenario: s\n    Then a step\n")
        saved, runner.fixtures.ovtest_app = runner.fixtures.ovtest_app, lambda core=None: self.path + ".none"
        try:
            self.assertEqual(runner.main([self.path]), 1)      # the one feature of the job ovtest-emu, skipped
        finally:
            runner.fixtures.ovtest_app = saved


if __name__ == "__main__":
    unittest.main(verbosity=2)
