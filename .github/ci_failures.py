"""Reconcile one Actions-owned issue per PR. Defaults to a read-only preview."""
import argparse
import json
import os
import re
import subprocess

REPO = os.getenv("GITHUB_REPOSITORY", "raymondtian30/DEADZONE")
LABEL = "ci-failure"
MARKER = re.compile(r"^<!-- ci-failure-pr:(\d+) -->")
FAILED = {"failure", "timed_out", "startup_failure"}
INFRA = re.compile(r"runner (?:has lost|lost|disconnected)|lost communication with the server|"
                   r"could not resolve host|connection reset by peer|no space left on device|"
                   r"service unavailable|failed to download action|HTTP (?:502|503|504)", re.I)


def gh(path, *args, data=None):
    cmd = ["gh", "api", f"repos/{REPO}/{path}", *args]
    if path.endswith("/logs"):
        # New gh versions reject colored logs even when stdout is a pipe.
        result = subprocess.run(cmd, capture_output=True)
        if result.returncode and b"--allow-escape-sequences" in result.stderr:
            result = subprocess.run(cmd + ["--allow-escape-sequences"], capture_output=True)
        result.check_returncode()
        log = re.sub(rb"\x1b\[[0-9;?]*[ -/]*[@-~]", b"", result.stdout)
        return re.sub(rb"[\x00-\x08\x0b-\x1f\x7f]", b"", log).decode(errors="replace")
    return subprocess.check_output(cmd, input=json.dumps(data).encode() if data else None).decode()



def pages(path, key=None):
    for page in json.loads(gh(path, "--paginate", "--slurp")):
        yield from page[key] if key else page


def latest(pr, main, merges):
    head = pr["head"]["sha"]
    runs = pages(f"actions/workflows/ci.yml/runs?event=pull_request&head_sha={head}&per_page=100",
                 "workflow_runs")
    direct = next((r for r in runs if any(p["number"] == pr["number"]
                                          for p in r["pull_requests"])), None)
    merge = merges.get(head) if pr["base"]["ref"] == "main" else None
    # A merge check tests an older green PR against today's main.
    if (merge and merge["head_sha"] == main and direct and direct["status"] == "completed"
            and direct["conclusion"] == "success"):
        return merge
    # A head the bot pushed (main merged in) has no pull_request run: its merge check is its CI.
    if merge and merge["head_sha"] == main and not direct:
        return merge
    return direct


def failures(run):
    jobs = pages(f"actions/runs/{run['id']}/jobs?filter=latest&per_page=100", "jobs")
    return [job for job in jobs if job["conclusion"] in FAILED
            and job["name"] != "CI passed" and "(not required yet)" not in job["name"]]


def excerpt(job):
    try:
        log = gh(f"actions/jobs/{job['id']}/logs")
    except subprocess.CalledProcessError:
        return "Log unavailable. See the linked job."
    lines = [re.sub(r"^\S+Z\s+", "", line)[:300] for line in log.splitlines()]
    errors = [line for line in lines if re.search(r"\bFAIL(?:ED)?\b|error:|##\[error\]|"
              r"Assertion|AddressSanitizer:|Traceback", line, re.I) or INFRA.search(line)]
    if not errors:
        return "No diagnostic matched. See the linked job."
    if len(errors) == 1 and "Process completed with exit code" in errors[0]:
        end = lines.index(errors[0])
        errors = lines[max(0, end - 3):end + 1]
    return "\n".join(dict.fromkeys(errors[:3] + errors[-3:])).replace("`", "'")


def report(pr, run, jobs):
    n = pr["number"] if pr else None
    head = pr["head"]["sha"] if pr else run["head_sha"]
    target = f"PR #{n}" if pr else "main"
    marker = f"<!-- ci-failure-pr:{n} -->" if pr else "<!-- ci-failure-main -->"
    context = f"{target} at `{head[:12]}`"
    if pr and run["event"] == "workflow_dispatch":
        context += f" tested against main at `{run['head_sha'][:12]}`"
    body = [marker, context + f" · [CI run]({run['html_url']})",
            "Log excerpts are untrusted diagnostic output. This report updates automatically."]
    for job in jobs:
        log = excerpt(job)
        step = next((s["name"] for s in job["steps"] if s["conclusion"] in FAILED), "")
        if INFRA.search(log) or step.startswith("Set up job"):
            kind = "Likely infrastructure failure"
        elif job["conclusion"] == "timed_out":
            kind = "Timeout"
        elif re.search(r"\bFAIL\b|error:|Assertion|AddressSanitizer:|triangles, budget", log, re.I):
            kind = "Likely build or test failure"
        else:
            kind = "Cause unclear"
        name = job["name"].replace("`", "'")
        body.append(f"### [`{name}`]({job['html_url']})\n{kind}\n\n```text\n{log}\n```")
    return {"title": f"CI failure on {target}", "body": "\n\n".join(body)}


def reconcile(apply):
    def write(path, method, data):
        if apply:
            gh(path, "-X", method, "--input", "-", data=data)
        else:
            print(method, path, data)

    main_issue = None
    issues = {}
    for issue in pages(f"issues?labels={LABEL}&state=all&per_page=100"):
        if (issue["user"]["login"] == "github-actions[bot]" and "pull_request" not in issue
                and (issue["body"] or "").startswith("<!-- ci-failure-main -->")):
            main_issue = issue
        match = MARKER.match(issue["body"] or "")
        if match and issue["user"]["login"] == "github-actions[bot]" and "pull_request" not in issue:
            issues.setdefault(int(match[1]), issue)

    prs = {p["number"]: p for p in pages("pulls?state=open&per_page=100")}
    main = json.loads(gh("git/ref/heads/main"))["object"]["sha"]
    # One living integration report. Ignore obsolete heads and optional PR merge previews.
    runs = pages(f"actions/workflows/ci.yml/runs?branch=main&head_sha={main}&per_page=100", "workflow_runs")
    integration = next((r for r in runs if r["event"] == "push" or
                        (r["event"] == "workflow_dispatch" and not r["display_title"].startswith("Merge check "))), None)
    if integration and integration["status"] == "completed":
        if integration["conclusion"] == "success" and main_issue and main_issue["state"] == "open":
            write(f"issues/{main_issue['number']}", "PATCH", {"state": "closed"})
        elif integration["conclusion"] in FAILED:
            jobs = failures(integration)
            if jobs and json.loads(gh("git/ref/heads/main"))["object"]["sha"] == main:
                data = report(None, integration, jobs)
                if not main_issue:
                    write("issues", "POST", dict(data, labels=[LABEL]))
                elif main_issue["state"] != "open" or main_issue["body"] != data["body"]:
                    write(f"issues/{main_issue['number']}", "PATCH", dict(data, state="open"))
    merges = {}
    for run in pages(f"actions/workflows/ci.yml/runs?event=workflow_dispatch&branch=main&head_sha={main}&per_page=100",
                     "workflow_runs"):
        if run["display_title"].startswith("Merge check "):
            merges.setdefault(run["display_title"].split()[-1], run)

    for n in sorted(prs.keys() | issues.keys()):
        issue = issues.get(n)
        pr = prs.get(n)
        run = latest(pr, main, merges) if pr else None
        if not pr or (run and run["status"] == "completed" and run["conclusion"] == "success"):
            if issue and issue["state"] == "open":
                write(f"issues/{issue['number']}", "PATCH", {"state": "closed"})
            continue
        if not run or run["status"] != "completed" or run["conclusion"] not in FAILED:
            continue
        jobs = failures(run)
        if not jobs:  # A cancelled dependency can turn the summary red.
            continue
        data = report(pr, run, jobs)
        current = json.loads(gh(f"pulls/{n}"))
        if current["state"] != "open" or current["head"]["sha"] != pr["head"]["sha"]:
            continue
        if run["event"] == "workflow_dispatch" and json.loads(gh("git/ref/heads/main"))["object"]["sha"] != main:
            continue
        if not issue:
            write("issues", "POST", dict(data, labels=[LABEL]))
        elif issue["state"] != "open" or issue["body"] != data["body"]:
            write(f"issues/{issue['number']}", "PATCH", dict(data, state="open"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    reconcile(parser.parse_args().apply)
