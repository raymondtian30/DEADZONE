"""The workflows themselves: every shell step parses, jobs and triggers point at things that exist, and the rules
the merge bot and CI depend on still hold. Needs PyYAML (CI's asset-check job installs it)."""
import re
import subprocess
import unittest
from pathlib import Path

try:
    import yaml
except ImportError:   # (the ci-failures sweep runs these tests too, where PyYAML may be missing)
    yaml = None

WORKFLOWS = Path(__file__).resolve().parent / "workflows"
EXPR = re.compile(r"\$\{\{.*?\}\}", re.S)


def load(path):
    data = yaml.safe_load(path.read_text())
    # PyYAML reads the key `on:` as the boolean True.
    data["on"] = data.pop(True, data.get("on"))
    return data


@unittest.skipUnless(yaml, "PyYAML is not installed")
class WorkflowTests(unittest.TestCase):
    def setUp(self):
        self.flows = {path.name: load(path) for path in sorted(WORKFLOWS.glob("*.yml"))}

    def test_every_shell_step_parses(self):
        for name, flow in self.flows.items():
            for job_id, job in flow["jobs"].items():
                for i, step in enumerate(job.get("steps", [])):
                    if "run" not in step:
                        continue
                    script = EXPR.sub("X", step["run"])   # expressions are filled in before the shell sees them
                    result = subprocess.run(["bash", "-n"], input=script, capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, f"{name} {job_id} step {i}: {result.stderr}")

    def test_every_job_has_a_time_limit(self):
        # Without one a hung job holds a runner for 6 hours (macOS runners are scarce: 2 per CI run).
        for name, flow in self.flows.items():
            for job_id, job in flow["jobs"].items():
                self.assertIn("timeout-minutes", job, f"{name}: job {job_id} has no timeout-minutes")

    def test_needs_point_at_jobs(self):
        for name, flow in self.flows.items():
            jobs = flow["jobs"]
            for job_id, job in jobs.items():
                needs = job.get("needs", [])
                for need in [needs] if isinstance(needs, str) else needs:
                    self.assertIn(need, jobs, f"{name}: {job_id} needs missing job {need}")

    def test_ci_passed_gates_every_required_job(self):
        jobs = self.flows["ci.yml"]["jobs"]
        gate = jobs["all-passed"]
        required = {job_id for job_id, job in jobs.items()
                    if job_id != "all-passed" and "not required yet" not in job.get("name", "")}
        self.assertEqual(set(gate["needs"]), required)
        self.assertEqual(gate["if"], "always()")
        for job_id, job in jobs.items():
            if "not required yet" in job.get("name", ""):
                self.assertTrue(job.get("continue-on-error"), job_id)

    def test_main_runs_are_never_cancelled(self):
        # Each merge pushes main; with cancel-in-progress main's run was always cancelled by the next merge.
        cancel = self.flows["ci.yml"]["concurrency"]["cancel-in-progress"]
        self.assertNotEqual(cancel, True)
        self.assertIn("pull_request", str(cancel))

    def test_workflow_run_triggers_name_real_workflows(self):
        names = {flow["name"] for flow in self.flows.values()}
        for name, flow in self.flows.items():
            run = (flow["on"] or {}).get("workflow_run") if isinstance(flow["on"], dict) else None
            for target in (run or {}).get("workflows", []):
                self.assertIn(target, names, f"{name} waits for unknown workflow {target}")

    def test_merge_bot_queue(self):
        jobs = self.flows["automerge.yml"]["jobs"]
        # Merges run one at a time, and never cancel each other.
        self.assertEqual(jobs["run"]["concurrency"]["group"], "automerge")
        self.assertIs(jobs["run"]["concurrency"]["cancel-in-progress"], False)
        # The label-only job stays out of that group: it used to displace pending merge runs.
        self.assertNotIn("concurrency", jobs["tests-started"])
        self.assertNotIn("concurrency", self.flows["automerge.yml"])
        script = jobs["run"]["steps"][1]["run"]
        # The release is made from the merge commit, before cleanup can fail.
        self.assertLess(script.index('release "$pr"'), script.index('cleanup_merged "$pr" "$head" ||'))
        self.assertIn("--release-version", script)
        # Each PR is handled in its own errexit subshell.
        self.assertIn('( set -e; consider "$1" )', script)


if __name__ == "__main__":
    unittest.main()
