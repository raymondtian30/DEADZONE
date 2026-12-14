import os
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import conflicts


class ConflictTests(unittest.TestCase):
    def setUp(self):
        self.pr = dict(number=42, baseRefName="feature/base", baseRefOid="a",
                       headRefOid="b", mergeable="CONFLICTING")
        self.issue = dict(state="open", body="old")

    def test_real_conflict(self):
        with tempfile.TemporaryDirectory() as tmp:
            previous = os.getcwd()
            self.addCleanup(os.chdir, previous)
            os.chdir(tmp)

            def git(*args):
                subprocess.check_call(["git", "-c", "user.name=test", "-c",
                                       "user.email=test@example.org", *args])

            git("init", "-q", "-b", "base")
            for line in ["original", "target", "change"]:
                if line == "change":
                    git("switch", "-q", "-c", "topic", "HEAD~1")
                with open("file with spaces", "w") as f:
                    f.write(line + "\n")
                git("add", ".")
                git("commit", "-qm", line)
            self.assertEqual(conflicts.paths("base", "topic"), ["file with spaces"])
            self.assertEqual(conflicts.paths("base", "base"), [])
            os.chdir(previous)

    @patch("conflicts.gh")
    def test_resolution(self, api):
        self.pr["mergeable"] = "UNKNOWN"
        self.assertIsNone(conflicts.plan(42, self.pr, self.issue))
        self.pr["mergeable"] = "MERGEABLE"
        self.assertEqual(conflicts.plan(42, self.pr, self.issue), {"state": "closed"})
        api.return_value = '{"state":"closed"}'
        self.assertEqual(conflicts.plan(42, None, self.issue), {"state": "closed"})

    @patch("conflicts.subprocess.check_output")
    @patch("conflicts.subprocess.run")
    @patch("conflicts.paths", return_value=["a.cpp"])
    @patch("conflicts.gh")
    def test_report(self, api, paths, run, output):
        output.side_effect = lambda cmd, **kw: "live" if cmd[1] == "rev-parse" else "live\trefs/heads/feature/base"
        api.return_value = '{"state":"open","head":{"sha":"b"},"base":{"sha":"a","ref":"feature/base"}}'
        data = conflicts.plan(42, self.pr, None)
        paths.assert_called_once_with("live", "b")
        self.assertIn("refs/heads/feature/base", run.call_args.args[0])
        self.assertIn("feature/base", data["body"])
        self.assertIn("a.cpp", data["body"])
        self.assertEqual(data["labels"], ["merge conflict"])
        self.assertEqual(conflicts.plan(42, self.pr, self.issue)["state"], "open")
        self.issue["body"] = data["body"]
        self.assertIsNone(conflicts.plan(42, self.pr, self.issue))
        self.issue["state"] = "closed"
        self.assertEqual(conflicts.plan(42, self.pr, self.issue)["state"], "open")
        self.pr["headRefOid"] = "new"
        self.assertIsNone(conflicts.plan(42, self.pr, self.issue))
