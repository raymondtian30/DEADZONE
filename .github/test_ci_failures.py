import json
import unittest
from unittest.mock import patch

import ci_failures as tracker


class TrackerTests(unittest.TestCase):
    def setUp(self):
        self.pr = dict(number=42, state="open", head={"sha": "head"}, base={"ref": "main"})
        self.run = dict(id=1, event="pull_request", status="completed", conclusion="failure",
                        html_url="run", pull_requests=[{"number": 42}])
        self.job = dict(id=2, name="Tests", conclusion="failure", steps=[], html_url="job")
        self.prs, self.issues, self.merges = [self.pr], [], []
        self.jobs = [self.job]
        self.writes = []
        self.log = "FAIL tests/example.cpp:12"
        self.current = self.pr
        mock = patch.object(tracker, "gh", self.api)
        mock.start()
        self.addCleanup(mock.stop)

    def api(self, path, *args, data=None):
        if data:
            self.writes.append((path, data))
            return "{}"
        if path == "git/ref/heads/main":
            return '{"object":{"sha":"main"}}'
        if path == "pulls/42":
            return json.dumps(self.current)
        if path.startswith("pulls?"):
            return json.dumps([self.prs])
        if path.startswith("issues?"):
            return json.dumps([self.issues])
        if "runs?branch=main" in path:
            return json.dumps([{"workflow_runs": getattr(self, "integration", [])}])
        if "event=" in path:
            runs = self.merges if "workflow_dispatch" in path else [self.run]
            return json.dumps([{"workflow_runs": runs}])
        if "/jobs?" in path:
            return json.dumps([{"jobs": self.jobs}])
        if path.endswith("/logs"):
            return self.log
        self.fail(path)

    def sweep(self):
        self.writes.clear()
        tracker.reconcile(True)
        return self.writes.copy()

    def test_integration(self):
        self.prs.clear()
        run = dict(self.run, event="workflow_dispatch", display_title="CI", head_sha="main")
        self.integration = [run]
        [(_, data)] = self.sweep()
        self.assertEqual(data["title"], "CI failure on main")
        self.issues.append(dict(data, number=8, state="open", user={"login": "github-actions[bot]"}))
        self.assertEqual(self.sweep(), [])
        run["conclusion"] = "success"
        self.assertEqual(self.sweep(), [("issues/8", {"state": "closed"})])

    def test_lifecycle(self):
        [(path, data)] = self.sweep()
        self.assertEqual(path, "issues")
        self.assertEqual(data["labels"], ["ci-failure"])
        self.assertIn(self.log, data["body"])
        issue = dict(data, number=7, state="open", user={"login": "github-actions[bot]"})
        self.issues.append(issue)
        self.assertEqual(self.sweep(), [])
        self.log = "runner lost communication"
        [(path, changed)] = self.sweep()
        self.assertEqual(path, "issues/7")
        self.assertIn("infrastructure", changed["body"])
        self.run["conclusion"] = "success"
        closed = [("issues/7", {"state": "closed"})]
        self.assertEqual(self.sweep(), closed)
        issue["state"] = "closed"
        self.run["conclusion"] = "failure"
        self.assertEqual(self.sweep()[0][1]["state"], "open")
        issue["state"] = "open"
        self.prs.clear()
        self.assertEqual(self.sweep(), closed)
        issue["user"]["login"] = "human"
        self.assertEqual(self.sweep(), [])

    def test_ignore_noise(self):
        for conclusion in ("cancelled", "skipped", None):
            self.run["conclusion"] = conclusion
            self.assertEqual(self.sweep(), [])
        self.run["conclusion"] = "failure"
        self.jobs = [dict(self.job, name="CI passed"), dict(self.job, conclusion="cancelled"),
                     dict(self.job, name="Sounds (not required yet)")]
        self.assertEqual(self.sweep(), [])

    def test_ignore_superseded_head_and_unrelated_run(self):
        self.current = dict(self.pr, head={"sha": "new"})
        self.assertEqual(self.sweep(), [])
        self.current = self.pr
        self.run["pull_requests"] = [{"number": 43}]
        self.assertEqual(self.sweep(), [])

    def test_current_merge_only(self):
        self.merges = [dict(self.run, display_title="Merge check head", head_sha="old",
                            event="workflow_dispatch")]
        self.run["conclusion"] = "success"
        self.assertEqual(self.sweep(), [])
        self.merges[0]["head_sha"] = "main"
        self.assertIn("against main", self.sweep()[0][1]["body"])
        self.merges[0]["status"] = "queued"
        self.assertEqual(self.sweep(), [])

    def test_merge_check_is_ci_for_bot_pushed_head(self):
        self.run["pull_requests"] = []
        self.merges = [dict(self.run, display_title="Merge check head", head_sha="main",
                            event="workflow_dispatch")]
        self.assertIn("against main", self.sweep()[0][1]["body"])
        self.merges[0]["head_sha"] = "old"
        self.assertEqual(self.sweep(), [])


class LogTests(unittest.TestCase):
    @patch("subprocess.run")
    def test_colored_logs(self, run):
        from subprocess import CompletedProcess
        run.side_effect = [CompletedProcess([], 1, b"", b"pass --allow-escape-sequences"),
                           CompletedProcess([], 0, b"\x1b[31mFAIL test\x1b[0m\n")]
        self.assertEqual(tracker.gh("actions/jobs/1/logs"), "FAIL test\n")
        self.assertIn("--allow-escape-sequences", run.call_args.args[0])
