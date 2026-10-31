#!/bin/bash
# Prints the handoff state at the start (or resume, or after compaction) of a session; stdout from a
# SessionStart hook is added to Claude's context.
cd "${CLAUDE_PROJECT_DIR:-.}" || exit 0
echo "=== FPS game: autonomous dev-team handoff ==="
echo "Branch: $(git branch --show-current 2>/dev/null)  HEAD: $(git log -1 --format='%h %s' 2>/dev/null)"
dirty=$(git status --short 2>/dev/null | wc -l | tr -d ' ')
echo "Uncommitted files: $dirty"
if [ -f PROGRESS.md ]; then
  echo
  echo "--- PROGRESS.md (top) ---"
  sed -n '1,45p' PROGRESS.md
fi
if [ -f .claude/last-snapshot.md ]; then
  echo
  echo "--- .claude/last-snapshot.md ---"
  sed -n '1,14p' .claude/last-snapshot.md
fi
echo
echo "Rules: do not change the README version line or push (the user's own workflow does that). Read IMPROVEMENTS.md and KNOWN_ISSUES.md, then continue with 'Next task' in PROGRESS.md (or run /autodev)."
exit 0
