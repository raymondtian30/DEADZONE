"""Prepare a normal merge of main into a tested PR.

README.md conflicts are resolved in favour of the PR; the result merges on the PR's own green CI. A PR that bumps
the version always lands with a version main has not had, so every such merge makes its own release: its own number
when that is above main's, otherwise main's bumped at the PR's level (patch, minor or major). `--needs-bump` finds
a PR whose README merges cleanly but whose version is already taken (prepare then makes that merge), and
`--release-version <merge commit>` names the version a merge releases (none unless it changed the version line). Conflicts in other text files are resolved only when every conflicting hunk is lines both sides
added at the same place (nothing either side changed or removed): both additions are kept whole, main's first. That
result is new code, so the workflow tests it before it merges.
"""
import difflib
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
    wanted = merged_version(main, original, incoming)
    if wanted is not None and len(VERSION.findall(result)) == 1:
        result = VERSION.sub(b"version " + wanted, result)
    return result


VERSION = re.compile(rb"^version (\d+\.\d+\.\d+)$", re.M)


def _version(text):
    found = VERSION.findall(text)
    return tuple(map(int, found[0].split(b"."))) if len(found) == 1 else None


def merged_version(main, original, incoming):
    """The version line the merge must carry (bytes), or None to leave it as merged.

    Independent branches allocate versions out of order. A PR that did not bump keeps main's. A PR that bumped
    keeps its own number when it is above main's; otherwise it takes main's bumped at the PR's level (x.0.0 major,
    x.y.0 minor, anything else patch), so the merge
    always names a version main has not had and gets its own release."""
    vm, vb, vp = _version(main), _version(original), _version(incoming)
    if vm is None or vp is None:
        return None
    if vb is not None and vp == vb:
        return ".".join(map(str, vm)).encode()   # the PR did not touch the version: main's stands
    if vp > vm:
        return ".".join(map(str, vp)).encode()
    # The PR's level, read from its own number (bumping resets the lower parts): x.0.0 major, x.y.0 minor, else patch.
    level = 0 if vp[1:] == (0, 0) else 1 if vp[2] == 0 else 2
    bumped = list(vm[:level]) + [vm[level] + 1] + [0] * (2 - level)
    return ".".join(map(str, bumped)).encode()


def _readme(ref):
    """README.md at ref, or b"" when ref has none (or no merge base was found)."""
    result = subprocess.run(["git", "show", ref + ":README.md"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    return result.stdout if result.returncode == 0 else b""


def needs_bump(main, head):
    """True when head bumped the version but main already has that number or a later one."""
    base = subprocess.run(["git", "merge-base", main, head], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    vm, vp = _version(_readme(main)), _version(_readme(head))
    vb = _version(_readme(base.stdout.decode().strip())) if base.returncode == 0 else None
    return None not in (vm, vp) and vp != vb and vp <= vm


def release_version(merge):
    """The version a merge commit on main releases: its README's, when that differs from its first parent's.

    Empty when the merge did not change the version line (a PR that did not bump, or no version line): main may
    carry a version that was never released (a merge by hand), and a later unrelated merge must not release it
    under its own notes. Read from the merge commit itself, not from main's tip, which a later merge may move."""
    parents = oid("rev-list", "--parents", "-n", "1", merge).split()[1:]
    if not parents:
        return ""
    now, before = VERSION.findall(_readme(merge)), VERSION.findall(_readme(parents[0]))
    if len(now) != 1 or now == before:
        return ""
    return now[0].decode()


def _inserts(base, side):
    """side's edits to base as (start, end, lines), or None if the line diff is unusable."""
    ops = difflib.SequenceMatcher(None, base, side, autojunk=False).get_opcodes()
    return [(i1, i2, side[j1:j2]) for tag, i1, i2, j1, j2 in ops if tag != "equal"]


def both_added(main, original, incoming):
    """Both sides' edits applied to the base, or None if two edits touch the same base lines.

    Two edits may meet only as pure insertions at the same point; then main's lines come first, each side's
    inserted block whole (git merge-file --union shares lines common to both insertions, such as a closing brace,
    and can leave a block unclosed).
    """
    if any(b"\0" in text for text in (main, original, incoming)):
        return None
    base, ours, theirs = (t.splitlines(keepends=True) for t in (original, main, incoming))
    edits = []
    for side, text in ((0, ours), (1, theirs)):
        for i1, i2, lines in _inserts(base, text):
            edits.append((i1, i2, side, lines))
    edits.sort(key=lambda e: (e[0], e[1], e[2]))
    for (a1, a2, sa, _), (b1, b2, sb, _) in zip(edits, edits[1:]):
        if sa == sb:
            continue
        same_point = a1 == a2 == b1 == b2
        if not same_point and b1 < a2 or (a1 == a2 == b1 and b2 > b1) or (b1 == b2 == a1 and a2 > a1):
            return None   # both sides touched the same base lines (or one edits where the other inserts)
    out, at = [], 0
    for i1, i2, _, lines in edits:
        out.extend(base[at:i1])
        out.extend(lines)
        at = max(at, i2)
    out.extend(base[at:])
    return b"".join(out)


MESSAGE = "Merge main and resolve README.md for auto-merge"
ADDED_MESSAGE = "Merge main and keep both sides' added lines for auto-merge"


def resolved_tree(main, head, additions=False):
    """The merge of head and main with its conflicts resolved, or None. Without additions: README.md only.

    A merge with no conflicts gives a tree too when the PR's version is already taken on main (needs_bump): the
    clean merge with README.md's version line set by merged_version."""
    merge = subprocess.run(["git", "merge-tree", "--write-tree", "--name-only",
                            "--no-messages", "-z", main, head], stdout=subprocess.PIPE)
    tree, *paths = merge.stdout.split(b"\0")
    paths = [p for p in paths if p]
    if merge.returncode == 0 and not additions and needs_bump(main, head):
        paths = [b"README.md"]   # clean, but the version must move: re-resolve README.md over the merged tree
    elif merge.returncode != 1 or not paths:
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


def check_bump(head, branch):
    """"yes" when the PR at head (on branch) bumped to a version main already has: it needs prepare's merge."""
    ref = "refs/heads/" + branch
    git("check-ref-format", ref)
    git("fetch", "--quiet", "--no-tags", "origin", "refs/heads/main", ref)
    main = oid("rev-parse", "FETCH_HEAD")
    return "yes" if needs_bump(main, head) else ""


if __name__ == "__main__":
    if sys.argv[1] == "--tested-parent":
        print(tested_parent(sys.argv[2]))
    elif sys.argv[1] == "--needs-bump":
        print(check_bump(sys.argv[2], sys.argv[3]))
    elif sys.argv[1] == "--release-version":
        print(release_version(sys.argv[2]))
    else:
        print(prepare(*sys.argv[1:]))
