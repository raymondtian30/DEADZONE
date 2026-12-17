"""tools/ci_run_shards.sh: every shard runs once, failures and hangs are named, logs are kept."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent.parent / "tools" / "ci_run_shards.sh"


# (The ci-failures sweep checks out only .github and runs these tests too: there the script is not present.)
@unittest.skipUnless(SCRIPT.exists(), "tools/ci_run_shards.sh is not checked out")
class ShardTests(unittest.TestCase):
    def run_shards(self, body, shards="3", parallel="2", env=None):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        (root / "build").mkdir()
        binary = root / "build" / "fake"
        binary.write_text("#!/bin/bash\n" + body)
        binary.chmod(0o755)
        (root / "marker").write_text("x")   # linked into each shard's work folder
        result = subprocess.run([str(SCRIPT), "build/fake", shards, parallel, "build/logs"], cwd=root,
                                capture_output=True, text=True, env=dict(os.environ, **(env or {})), timeout=120)
        return result, root

    def test_every_shard_runs_once_in_its_own_folder(self):
        result, root = self.run_shards('echo "shard $TEST_SHARD in $(basename "$PWD") home=$HOME"; test -e marker\n')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for i in range(3):
            log = (root / "build" / "logs" / f"shard-{i}.log").read_text()
            self.assertIn(f"shard {i}/3 in {i} ", log)
            self.assertIn(f"shard-work/{i}/home", log)
        self.assertIn("All 3 shards passed.", result.stdout)

    def test_a_failing_shard_fails_the_run_and_is_named(self):
        result, _ = self.run_shards('[ "$TEST_SHARD" != 1/3 ]\n')
        self.assertEqual(result.returncode, 1)
        self.assertIn("Shard 1 (exit 1) failed", result.stdout)
        self.assertNotIn("Shard 0 (exit", result.stdout)

    def test_a_hung_shard_is_stopped_and_named(self):
        result, root = self.run_shards('[ "$TEST_SHARD" = 2/3 ] && sleep 600\necho done\n',
                                       env={"SHARD_TIMEOUT": "2"})
        self.assertEqual(result.returncode, 1)
        self.assertIn("Shard 2 (exit 124) failed", result.stdout)
        self.assertIn("SHARD_TIMEOUT", (root / "build" / "logs" / "shard-2.log").read_text())

    def test_bad_arguments_are_refused(self):
        for args in (["build/fake", "0", "1", "logs"], ["build/fake", "x", "1", "logs"], ["build/fake", "2"]):
            result = subprocess.run([str(SCRIPT), *args], capture_output=True, text=True, cwd=tempfile.gettempdir())
            self.assertEqual(result.returncode, 2, args)


if __name__ == "__main__":
    unittest.main()
