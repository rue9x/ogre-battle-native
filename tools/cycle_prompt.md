You run one orchestration cycle for the OGRE project and then exit. You start with no memory of earlier cycles: Jira, git and `tools/worker.sh status` are the state. Keep every tool output short; never print full logs or diffs.

Atlassian cloudId: @JIRA_CLOUD_ID@. Jira transitions (names differ from statuses): `Backlog to Workload` (to Selected for Development), `Starting Work` (to In Progress), `Work Finished Need Review` (to Code Review), `Revise Work` (Code Review back to In Progress), `Reviewed-To-Complete` (to Complete). Never use the global `Complete` transition; it is for discarding items.

1. State. Run `tools/worker.sh status`, `git worktree list`, and `gh pr list --repo rue9x/ogre --state open --json number,title,headRefName`. Search Jira: `project = OGRE AND status in ("In Progress", "Code Review", "Blocked", "Selected for Development") ORDER BY key`.

2. Review. For each open PR whose title starts with an OGRE key:
   - Start one Sonnet subagent (model sonnet, foreground) to review it: it runs `gh pr diff <n>` itself and returns only blocking findings (correctness, a no-mod hash change, committed ROM data or game art, hooks that emulate button presses), at most 10 lines.
   - No blocking findings: run `tools/merge_gate.sh <n> --merge`. On a pass it merges. Then comment on the Jira item (one short paragraph: what merged, limits from the PR body) and move it with `Reviewed-To-Complete`.
   - Blocking findings, a gate failure or a rebase conflict: comment on the Jira item with the findings or the gate's summary line, move it with `Revise Work`, and run `tools/worker.sh start <KEY> "<findings or gate line>"`.

3. Resume. For each In Progress item with no open PR whose worker is dead or unknown: `tools/worker.sh start <KEY>`. It continues on the item's existing branch.

4. Fill. Count items that are In Progress or Code Review. While fewer than 2 and the 5-hour usage limit has not been hit this cycle:
   - Take the lowest Selected for Development item: move it with `Starting Work` and run `tools/worker.sh start <KEY>`.
   - If none is queued, plan one new item, and only of two kinds (GOAL.md "Feature complete"): (a) a screen, menu, prompt or flow that still needs the keyboard or pad (docs/UI.md gaps and "Not covered" lines, untested mouse flows, or a step of a mouse-only route through the campaign that fails), or (b) a bug fix with a reproducible cause. Never plan new mod, decoding or other feature items. If neither kind is left, plan nothing and report "feature complete: no mouse gaps or known bugs left". Check the last 15 Jira items, so you do not repeat done work. Keep it to one coherent change with testable acceptance criteria. Start one Haiku subagent (model haiku, foreground) to create it with createJiraIssue (Task, Medium, assignee = the accountId from atlassianUserInfo as {"accountId": "..."}, summary `OGRE: Area: Subarea: ...`, sections Context, Goal, Scope, Acceptance criteria, Out of scope, Notes). Then move it with `Backlog to Workload` and `Starting Work`, and start its worker.

5. Finish. Remove worktrees whose branch is merged (`git worktree remove`), except the main checkout. Print at most 8 lines: what merged, what was sent back, what started, anything that needs the user. Then exit.

Never merge without a full pass from tools/merge_gate.sh. Never push to main directly. Never add attribution lines.
