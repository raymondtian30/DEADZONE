import os
import tempfile
import unittest
from pathlib import Path

from readme_merge import (ADDED_MESSAGE, both_added, git, merged_version, needs_bump, oid, prepare, release_version,
                          resolve, resolved_tree, tested_parent)


class ReadmeTests(unittest.TestCase):
    def test_versions(self):
        def merged(main, base, pr):
            return resolve(b"version %s\n" % main, b"version %s\n" % base, b"version %s\n" % pr)
        # The PR did not touch the version: main's stands.
        self.assertEqual(merged(b"1.2.10", b"1.2.1", b"1.2.1"), b"version 1.2.10\n")
        # The PR's number is above main's: it keeps it (compared numerically, not as text).
        self.assertEqual(merged(b"1.2.9", b"1.2.1", b"1.2.10"), b"version 1.2.10\n")
        # The PR's number is taken: main's is bumped at the PR's level, so the merge gets its own release.
        self.assertEqual(merged(b"1.2.10", b"1.2.1", b"1.2.9"), b"version 1.2.11\n")
        self.assertEqual(merged(b"1.3.2", b"1.2.1", b"1.3.0"), b"version 1.4.0\n")
        self.assertEqual(merged(b"2.1.4", b"1.2.1", b"2.0.0"), b"version 3.0.0\n")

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

    def test_both_added(self):
        base = b"a\nb\n"
        self.assertEqual(both_added(b"a\nmain\nb\n", base, b"a\npr\nb\n"), b"a\nmain\npr\nb\n")
        self.assertIsNone(both_added(b"a\nmain\n", base, b"a\npr\n"))   # both changed b: not an addition
        # Two tests added before the same one: each keeps its own closing brace (merge-file --union shared it).
        base = b"TEST(a) {\n}\n\nTEST(z) {\n}\n"
        main = b"TEST(a) {\n}\n\nTEST(m) {\n    m();\n}\n\nTEST(z) {\n}\n"
        pr = b"TEST(a) {\n}\n\nTEST(p) {\n    p();\n}\n\nTEST(z) {\n}\n"
        merged = both_added(main, base, pr)
        self.assertEqual(merged.count(b"{"), merged.count(b"}"))
        self.assertEqual(merged.count(b"TEST("), 4)
        self.assertLess(merged.index(b"TEST(m)"), merged.index(b"TEST(p)"))
        self.assertTrue(merged.endswith(b"TEST(z) {\n}\n"))
        # An edit elsewhere on either side still applies.
        self.assertEqual(both_added(b"x\na\nb\n", b"a\nb\n", b"a\nb\ny\n"), b"x\na\nb\ny\n")

    def test_added_lines_merge_for_retest(self):
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as tmp:
            self.addCleanup(os.chdir, old)
            os.chdir(tmp)
            git("init", "-q", "-b", "main")
            git("config", "user.name", "test")
            git("config", "user.email", "test@example.org")
            git("init", "-q", "--bare", "remote.git")
            git("remote", "add", "origin", "remote.git")
            Path("tests").mkdir()
            Path("README.md").write_text("version 1.0.0\n")
            Path("tests/t.cpp").write_text("one\nend\n")
            git("add", ".")
            git("commit", "-qm", "base")
            for name, version in (("main", "1.0.1"), ("topic", "1.0.2")):
                if name == "topic":
                    git("switch", "-q", "-c", "topic", "HEAD~1")
                Path("README.md").write_text("version " + version + "\n")
                Path("tests/t.cpp").write_text("one\n" + name + "\nend\n")
                git("commit", "-qam", name)
            git("push", "-q", "origin", "main", "topic")
            head = oid("rev-parse", "topic")
            self.assertIsNone(resolved_tree("main", "topic"))   # not README-only
            out = prepare(head, "topic")
            self.assertTrue(out.startswith("retest "))
            new = out.split()[1]
            self.assertEqual(oid("log", "-1", "--format=%s", new), ADDED_MESSAGE)
            self.assertEqual(tested_parent(new), "")   # never merged on the PR's old CI
            self.assertEqual(git("show", new + ":tests/t.cpp"), b"one\nmain\ntopic\nend\n")
            self.assertEqual(git("show", new + ":README.md"), b"version 1.0.2\n")
            # A line both sides changed is still for a person.
            git("switch", "-q", "main")
            Path("tests/t.cpp").write_text("one\nmain\nEND\n")
            git("commit", "-qam", "main end")
            git("switch", "-q", "topic")
            git("reset", "-q", "--hard", head)
            Path("tests/t.cpp").write_text("one\ntopic\nfin\n")
            git("commit", "-qam", "topic end")
            git("push", "-q", "-f", "origin", "main", "topic")
            self.assertEqual(prepare(oid("rev-parse", "topic"), "topic"), "")
            os.chdir(old)

    def test_version_edges(self):
        v = lambda x: b"version " + x + b"\n"
        # No version line on a side: the line is left as merged.
        self.assertIsNone(merged_version(b"no version\n", v(b"1.0.0"), v(b"1.0.1")))
        self.assertIsNone(merged_version(v(b"1.0.0"), v(b"1.0.0"), b"no version\n"))
        # Two version lines are ambiguous: none is rewritten.
        twice = v(b"1.0.0") + v(b"1.0.0")
        self.assertEqual(resolve(twice, twice, twice), twice)
        # A PR that moved its number down is still a bump: it lands above main.
        self.assertEqual(merged_version(v(b"1.0.5"), v(b"1.0.4"), v(b"1.0.3")), b"1.0.6")
        # The base had no version line (README added since): the PR's number above main's stands.
        self.assertEqual(merged_version(v(b"1.0.5"), b"", v(b"1.1.0")), b"1.1.0")

    def test_release_version_and_needs_bump(self):
        old = os.getcwd()
        with tempfile.TemporaryDirectory() as tmp:
            self.addCleanup(os.chdir, old)
            os.chdir(tmp)
            git("init", "-q", "-b", "main")
            git("config", "user.name", "test")
            git("config", "user.email", "test@example.org")
            Path("README.md").write_text("version 1.0.0\n")
            git("add", "README.md")
            git("commit", "-qm", "base")
            base = oid("rev-parse", "HEAD")
            # A merge that did not touch the version line releases nothing.
            git("switch", "-q", "-c", "docs")
            Path("other").write_text("x")
            git("add", "other")
            git("commit", "-qm", "docs")
            git("switch", "-q", "main")
            git("merge", "-q", "--no-ff", "-m", "merge docs", "docs")
            self.assertEqual(release_version("HEAD"), "")
            # A merge that bumped it releases the new number, read from the merge commit itself.
            git("switch", "-q", "-c", "bump")
            Path("README.md").write_text("version 1.0.1\n")
            git("commit", "-qam", "bump")
            git("switch", "-q", "main")
            git("merge", "-q", "--no-ff", "-m", "merge bump", "bump")
            merge = oid("rev-parse", "HEAD")
            self.assertEqual(release_version(merge), "1.0.1")
            # A commit on main with no parent change to README (a later merge moved main on): still none for it.
            Path("more").write_text("y")
            git("add", "more")
            git("commit", "-qm", "more")
            self.assertEqual(release_version("HEAD"), "")
            self.assertEqual(release_version(merge), "1.0.1")
            # A root commit has no parent to compare with.
            self.assertEqual(release_version(base), "")
            # needs_bump: a branch that bumped to a number main already has; one with no README is never a bump.
            git("switch", "-q", "-c", "late", base)
            Path("README.md").write_text("version 1.0.1\n")
            git("commit", "-qam", "late")
            self.assertTrue(needs_bump("main", "late"))
            git("switch", "-q", "-c", "nodoc", base)
            git("rm", "-q", "README.md")
            git("commit", "-qm", "no readme")
            self.assertFalse(needs_bump("main", "nodoc"))
            os.chdir(old)

