import os
import tempfile
import unittest
from pathlib import Path

from readme_merge import git, oid, prepare, resolve, resolved_tree, tested_parent


class ReadmeTests(unittest.TestCase):
    def test_versions(self):
        self.assertEqual(resolve(b"version 1.2.10\n", b"version 1.2.1\n",
                                 b"version 1.2.9\n"), b"version 1.2.10\n")

    def test_resolution(self):
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as tmp:
            self.addCleanup(os.chdir, old)
            os.chdir(tmp)
            git("init", "-q", "-b", "main")
            git("config", "user.name", "test")
            git("config", "user.email", "test@example.org")
            git("init", "-q", "--bare", "remote.git")
            git("remote", "add", "origin", "remote.git")
            for name in ("base", "main", "topic"):
                if name == "topic":
                    git("switch", "-q", "-c", "topic", "HEAD~1")
                Path("README.md").write_text(name + "\na\nb\nc\n" + ("keep" if name == "main" else "old") + "\n")
                Path(name).write_text("keep")
                git("add", "README.md", name)
                git("commit", "-qm", name)
            git("push", "-q", "origin", "main", "topic")
            head = oid("rev-parse", "topic")
            new = prepare(head, "topic")
            self.assertEqual(tested_parent(new), head)
            self.assertEqual(tested_parent(head), "")
            self.assertEqual(oid("rev-parse", new + "^1"), head)
            self.assertEqual(oid("rev-parse", new + "^2"), oid("rev-parse", "main"))
            self.assertEqual(git("show", new + ":README.md"), b"topic\na\nb\nc\nkeep\n")
            for file in ("topic", "main"):
                self.assertEqual(git("show", new + ":" + file), b"keep")
            for branch in ("main", "topic"):
                git("switch", "-q", branch)
                Path("base").write_text(branch)
                git("commit", "-qam", "conflict")
            self.assertIsNone(resolved_tree("main", "topic"))
            os.chdir(old)
