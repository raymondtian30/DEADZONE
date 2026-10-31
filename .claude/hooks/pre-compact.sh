#!/bin/bash
# Runs before Claude Code compacts the conversation. Saves a machine snapshot (git state, build
# artefact times) next to the human-written notes, so the next context can pick up exactly here.
# It cannot write PROGRESS.md for the model; the model must keep that file current itself.
cd "${CLAUDE_PROJECT_DIR:-.}" || exit 0
out=.claude/last-snapshot.md
{
  echo "# Auto snapshot (written by the PreCompact hook)"
  echo
  echo "- time: $(date '+%Y-%m-%d %H:%M:%S')"
  echo "- branch: $(git branch --show-current 2>/dev/null)"
  echo "- HEAD: $(git log -1 --format='%h %s' 2>/dev/null)"
  echo "- binary: $(ls -l build/fpsgame 2>/dev/null | awk '{print $6, $7, $8}')"
  echo
  echo "## Uncommitted changes"
  git status --short 2>/dev/null | head -60
  echo
  echo "## Diff summary"
  git diff --stat 2>/dev/null | tail -25
  echo
  echo "Context is being compacted: re-read PROGRESS.md, IMPROVEMENTS.md and KNOWN_ISSUES.md before continuing."
} > "$out" 2>/dev/null
exit 0
