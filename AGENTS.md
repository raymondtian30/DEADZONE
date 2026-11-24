# Instructions for code agents

## OGRE migration: merged, owner and Linux blocks remain

The OGRE-Next migration (#222) is merged into `main` (PR #223, v12.0.0) and is no
longer the default priority. Pick work from the open GitHub issues and
`IMPROVEMENTS.md` unless the user names something. Six blocks in
[OGRE-PLAN.md](OGRE-PLAN.md) are still open because they need a Linux host or the
owner (#238, #240, #241); removing the legacy renderer waits on them (#242). Work
on them only when asked or when the needed host or sign-off is available, and read
[OGRE-HANDOFF.md](OGRE-HANDOFF.md) first.

## Mark every completed block done

As soon as a block's completion check passes, change its checkbox in
`OGRE-PLAN.md` from `- [ ]` to `- [x]`. Record the block ID, result, verification
evidence and next eligible block in `OGRE-HANDOFF.md` before starting another
block or handing off. Do not leave completed blocks unchecked. Leave partial or
blocked blocks unchecked and record the remaining work; split it into further
approximately 30-minute blocks as needed.

Read `CLAUDE.md` for the repository's build, test, review and contribution
conventions. Preserve unrelated local edits. Current explicit user requests take
precedence over the default project priority.
