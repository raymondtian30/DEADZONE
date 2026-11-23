# Instructions for code agents

## Top project priority: OGRE migration

OGRE evaluation and migration (#222) is the owner's top project priority for the
next coding agent and subsequent development sessions. Before selecting backlog
work or running the autonomous development loop, read [OGRE-HANDOFF.md](OGRE-HANDOFF.md)
and [OGRE-PLAN.md](OGRE-PLAN.md). Resume the next incomplete block whose dependencies
are satisfied. The initial next block is A01. Work on branch `ogre-migration` or
the dedicated implementation branch recorded in the handoff.

Prioritize these blocks over unrelated features, cleanup and backlog items unless
the user explicitly directs otherwise. Honor the plan's evaluation, owner-decision
and review gates; priority does not bypass them. If the next block is blocked,
record why and choose another eligible OGRE block when one is available.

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
