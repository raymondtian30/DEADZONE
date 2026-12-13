"""Track merge conflicts without checking out or executing PR code."""
import argparse
import json
import re
import subprocess
import time

from ci_failures import REPO, gh, pages

LABEL = "merge conflict"
MARKER = re.compile(r"^<!-- merge-conflict-pr:(\d+) -->")


def paths(base, head):
    result = subprocess.run(["git", "merge-tree", "--write-tree", "--name-only",
                             "--no-messages", "-z", base, head], stdout=subprocess.PIPE)
    if result.returncode == 0:
        return []
    if result.returncode != 1:
        result.check_returncode()
    return [p.decode(errors="replace") for p in result.stdout.split(b"\0")[1:] if p]


def report(pr, files):
    n = pr["number"]
    base = pr["baseRefName"]
    details = [f"<!-- merge-conflict-pr:{n} -->", f"PR #{n} conflicts with its target branch.",
               "    " + base, "Conflicting files", "\n".join("    " + f for f in files)]
    return {"title": f"Merge conflict on PR #{n}", "body": "\n\n".join(details)}


def open_prs():
    fields = "number,baseRefName,headRefOid,mergeable"
    rows = json.loads(subprocess.check_output(
        ["gh", "pr", "list", "--repo", REPO, "--state", "open", "--limit", "1000",
         "--json", fields]))
    return {p["number"]: p for p in rows}


def plan(n, pr, issue):
    if not pr:
        if issue and issue["state"] == "open" and json.loads(gh(f"pulls/{n}"))["state"] == "closed":
            return {"state": "closed"}
        return
    if pr["mergeable"] == "UNKNOWN":
        return
    if pr["mergeable"] == "MERGEABLE":
        if issue and issue["state"] == "open":
            return {"state": "closed"}
        return
    if pr["mergeable"] != "CONFLICTING":
        return
    # GitHub may keep a PR's base SHA at the last successful test merge.
    # Fetch the target by name first so FETCH_HEAD names its live tip.
    target = "refs/heads/" + pr["baseRefName"]
    head = pr["headRefOid"]
    subprocess.run(["git", "fetch", "--quiet", "--no-tags", "origin", target,
                    f"refs/pull/{n}/head"], check=True)
    base = subprocess.check_output(["git", "rev-parse", "FETCH_HEAD"], text=True).strip()
    files = paths(base, head)
    if not files:
        return
    data = report(pr, files)
    if issue and issue["state"] == "open" and issue["body"] == data["body"]:
        return
    current = json.loads(gh(f"pulls/{n}"))
    if (current["state"] != "open" or current["head"]["sha"] != head
            or current["base"]["ref"] != pr["baseRefName"] or current.get("mergeable") is True):
        return
    tip = subprocess.check_output(["git", "ls-remote", "--heads", "origin", target], text=True)
    if not tip.startswith(base + "\t"):
        return
    if issue:
        return dict(data, state="open")
    return dict(data, labels=[LABEL])


def reconcile(apply):
    issues = {}
    for issue in pages("issues?state=all&labels=merge%20conflict&per_page=100"):
        match = MARKER.match(issue["body"] or "")
        if match and issue["user"]["login"] == "github-actions[bot]" and "pull_request" not in issue:
            issues.setdefault(int(match[1]), issue)
    prs = open_prs()
    if any(p["mergeable"] == "UNKNOWN" for p in prs.values()):
        time.sleep(10)
        prs = open_prs()
    errors = []
    for n in sorted(prs.keys() | issues.keys()):
        issue = issues.get(n)
        try:
            data = plan(n, prs.get(n), issue)
            if data:
                path = f"issues/{issue['number']}" if issue else "issues"
                print(f"PR #{n} -> {path} ({data.get('state', 'create')})")
                if apply:
                    gh(path, "-X", "PATCH" if issue else "POST", "--input", "-", data=data)
        except subprocess.CalledProcessError:
            errors.append(n)
    print(f"Checked {len(prs)} PRs, {sum(p['mergeable'] == 'UNKNOWN' for p in prs.values())} pending")
    if errors:
        raise SystemExit(f"Could not check PRs {errors}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    reconcile(parser.parse_args().apply)
