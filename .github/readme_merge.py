"""Prepare a normal merge of main into a tested PR.

README.md conflicts are resolved in favour of the PR (keeping the higher version); the result merges on the PR's
own green CI. Conflicts in other text files are resolved only when every conflicting hunk is lines both sides
added at the same place (nothing either side changed or removed): both additions are kept, main's first. That
result is new code, so the workflow tests it before it merges.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path


def git(*args, data=None):
    return subprocess.check_output(["git", *args], input=data)


def oid(*args, data=None):
    return git(*args, data=data).decode().strip()


def resolve(main, original, incoming):
    if any(b"\0" in text for text in (main, original, incoming)):
        raise ValueError("README must be text")
    with tempfile.TemporaryDirectory() as tmp:
        files = [Path(tmp) / name for name in ("main", "base", "pr")]
        for path, data in zip(files, (main, original, incoming)):
            path.write_bytes(data)
        result = git("merge-file", "-p", "--theirs", *files)
    # Independent branches can allocate versions out of order.
    version = re.compile(rb"^version (\d+\.\d+\.\d+)$", re.M)
    candidates = version.findall(main) + version.findall(incoming)
    if candidates and len(version.findall(result)) == 1:
        latest = max(candidates, key=lambda v: tuple(map(int, v.split(b"."))))
        result = version.sub(b"version " + latest, result)
    return result


def both_added(main, original, incoming):
    """Main and the PR both added lines at the same places and changed nothing else there: keep both, or None."""
    if any(b"\0" in text for text in (main, original, incoming)):
        return None
    with tempfile.TemporaryDirectory() as tmp:
        files = [Path(tmp) / name for name in ("main", "base", "pr")]
        for path, data in zip(files, (main, original, incoming)):
            path.write_bytes(data)
        marked = subprocess.run(["git", "merge-file", "-p", "--diff3", *files], stdout=subprocess.PIPE).stdout
        in_base = False
        for line in marked.splitlines():
            if line.startswith(b"||||||| "):
                in_base = True
            elif line.startswith(b"=======") and in_base:
                in_base = False
            elif in_base:
                return None   # the base had lines here that one side changed or removed: not a pure addition
        return git("merge-file", "-p", "--union", *files)


MESSAGE = "Merge main and resolve README.md for auto-merge"
ADDED_MESSAGE = "Merge main and keep both sides' added lines for auto-merge"


def resolved_tree(main, head, additions=False):
    """The merge of head and main with its conflicts resolved, or None. Without additions: README.md only."""
    merge = subprocess.run(["git", "merge-tree", "--write-tree", "--name-only",
                            "--no-messages", "-z", main, head], stdout=subprocess.PIPE)
    tree, *paths = merge.stdout.split(b"\0")
    paths = [p for p in paths if p]
    if merge.returncode != 1 or not paths:
        return None
    if not additions and paths != [b"README.md"]:
        return None
    if additions and paths == [b"README.md"]:
        return None   # (README-only: the plain resolution, which merges on the PR's own CI)
    refs = [main, oid("merge-base", main, head), head]
    blobs = {}
    for path in paths:
        name = path.decode()
        if not all(git("ls-tree", ref, "--", name).startswith(b"100644 blob ") for ref in refs):
            return None
        texts = [git("show", ref + ":" + name) for ref in refs]
        text = resolve(*texts) if path == b"README.md" else both_added(*texts)
        if text is None:
            return None
        blobs[name] = git("hash-object", "-w", "--stdin", data=text).strip().decode()
    with tempfile.TemporaryDirectory() as tmp:
        env = dict(os.environ, GIT_INDEX_FILE=str(Path(tmp) / "index"))
        subprocess.check_call(["git", "read-tree", tree.decode()], env=env)
        for name, blob in blobs.items():
            subprocess.check_call(["git", "update-index", "--cacheinfo", "100644," + blob + "," + name], env=env)
        return subprocess.check_output(["git", "write-tree"], env=env).decode().strip()


def tested_parent(head):
    # An interrupted run may leave the generated merge at the tip. Never trust
    # a commit message alone. Reproduce the entire tree from both parents.
    if oid("log", "-1", "--format=%s", head) != MESSAGE:
        return ""
    parents = oid("log", "-1", "--format=%P", head).split()
    if len(parents) != 2:
        return ""
    tested, base = parents
    if subprocess.call(["git", "merge-base", "--is-ancestor", base, "origin/main"]):
        return ""
    if resolved_tree(base, tested) == oid("rev-parse", head + "^{tree}"):
        return tested
    return ""


def prepare(head, branch):
    if branch == "main":
        raise ValueError("Cannot update main")
    ref = "refs/heads/" + branch
    git("check-ref-format", ref)
    git("fetch", "--quiet", "--no-tags", "origin", "refs/heads/main", ref)
    main = oid("rev-parse", "FETCH_HEAD")
    if oid("ls-remote", "origin", ref).split("\t")[0] != head:
        raise ValueError("PR branch moved")
    tree, message, prefix = resolved_tree(main, head), MESSAGE, ""
    if not tree:
        # New code from both sides: the workflow tests this head before it merges ("retest <sha>").
        tree, message, prefix = resolved_tree(main, head, additions=True), ADDED_MESSAGE, "retest "
    if not tree:
        return ""
    commit = oid("-c", "user.name=github-actions[bot]", "-c",
                 "user.email=41898282+github-actions[bot]@users.noreply.github.com",
                 "commit-tree", tree, "-p", head, "-p", main, "-m", message)
    git("push", "origin", commit + ":" + ref)
    return prefix + commit


if __name__ == "__main__":
    if sys.argv[1] == "--tested-parent":
        print(tested_parent(sys.argv[2]))
    else:
        print(prepare(*sys.argv[1:]))
