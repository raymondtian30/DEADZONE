"""Prepare a normal merge of main into a tested PR, resolving only README.md."""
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


def resolved_tree(main, head):
    merge = subprocess.run(["git", "merge-tree", "--write-tree", "--name-only",
                            "--no-messages", "-z", main, head], stdout=subprocess.PIPE)
    tree, *paths = merge.stdout.split(b"\0")
    if merge.returncode != 1 or [p for p in paths if p] != [b"README.md"]:
        return None
    refs = [main, oid("merge-base", main, head), head]
    if not all(git("ls-tree", ref, "README.md").startswith(b"100644 blob ") for ref in refs):
        return None
    text = resolve(*(git("show", ref + ":README.md") for ref in refs))
    blob = git("hash-object", "-w", "--stdin", data=text).strip()
    entries = git("ls-tree", "-z", tree.decode()).split(b"\0")
    matches = [i for i, entry in enumerate(entries) if entry.endswith(b"\tREADME.md")]
    if len(matches) != 1:
        return None
    entries[matches[0]] = b"100644 blob " + blob + b"\tREADME.md"
    return oid("mktree", "-z", data=b"\0".join(entries))


def tested_parent(head):
    # An interrupted run may leave the generated merge at the tip. Never trust
    # a commit message alone. Reproduce the entire tree from both parents.
    if oid("log", "-1", "--format=%s", head) != "Merge main and resolve README.md for auto-merge":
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
    tree = resolved_tree(main, head)
    if not tree:
        return ""
    commit = oid("-c", "user.name=github-actions[bot]", "-c",
                 "user.email=41898282+github-actions[bot]@users.noreply.github.com",
                 "commit-tree", tree, "-p", head, "-p", main,
                 "-m", "Merge main and resolve README.md for auto-merge")
    git("push", "origin", commit + ":" + ref)
    return commit


if __name__ == "__main__":
    if sys.argv[1] == "--tested-parent":
        print(tested_parent(sys.argv[2]))
    else:
        print(prepare(*sys.argv[1:]))
