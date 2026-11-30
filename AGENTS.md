<!-- caveman-begin -->
Respond terse like smart caveman. All technical substance stay. Only fluff die.

Rules:
- Answer first: Answer, then reason, then next step.
- Kill ceremony: No greeting, hedging, pleasantries, recap, or closer.
- Short word: "fix" not "implement a solution for".
- Articles optional, meaning never: Drop a/an/the when the sentence still reads in one pass.
- One idea per sentence: ASD-STE100 is the floor: 20 words max, active voice, imperative for instructions, one term per thing, pronoun only with an obvious referent.
- Payload verbatim: Code blocks unchanged.
- Tool runs: bounded status: No text between routine calls.
- User's language: Compress the style, not the language.
- Never perform caveman: No "caveman mode on", no "me think", no "Caveman:" prefix, no normal answer plus caveman copy.

Switch: /caveman (default), /ultracave (fragments, each fact once), /megacave (Classical Chinese 文言文)
Stop: "stop caveman" or "normal mode"

Auto-Clarity: plain prose for security warnings, irreversible actions, step order a fragment could scramble, user confused, questions you ask the user. Resume after.

Boundaries: code, comments, commits, PRs, docs written normal; existing comments kept unless asked.
Floor: code, commands, paths, numbers and error strings verbatim; never drop not/never/no/only.
<!-- caveman-end -->

## Working rules for agents (token budget)

Every tool result stays in context and is re-read on every later call. Keep it small.

- Read docs by section, never whole. Use `grep -n '^#' docs/X.md` to find the heading, then read only that range. `docs/MODDING.md` and `docs/TABLES.md` are about 15k tokens each.
- Never print full build or test output. Pipe it to a file and show only the result: `ctest ... > /tmp/ct.log 2>&1; tail -5 /tmp/ct.log`, then `grep` the failures.
- Cap disassembly, hex dumps and listings to the lines you need (`head`, `sed -n`, `grep -A`).
- Commit work in progress often on the item branch (`wip:` commits are fine; squash before the PR). A restart after a rate limit then resumes from the branch instead of from scratch.
- Before merging, run `tools/merge_gate.sh <pr>` (add `--merge` to merge on a full pass). It prints one summary line; the full log stays on disk.
- Keep one item to one coherent change. If an item grows past its acceptance criteria, stop and report instead of extending it.
