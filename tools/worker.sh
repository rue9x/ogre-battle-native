#!/usr/bin/env bash
# Headless Sonnet worker for one Jira item, run in its own worktree and detached from the caller.
#
#   tools/worker.sh start OGRE-72 [note]   start (or restart) the worker; [note] is added to its prompt
#   tools/worker.sh status                 one line per known worker: key, alive/dead, branch, last log line
#
# The branch is ogre-<number>-work unless one named ogre-<number>-* already exists (locally or on origin);
# a restarted worker continues on that branch. Logs and branch files: ~/.local/state/ogre-cycle/.
# Each worker runs as its own transient systemd user unit (ogre-worker-OGRE-NN), so it outlives the caller:
# a process started from ogre-cycle.service would be killed with that service's cgroup when the cycle exits.
# Inspect one with: systemctl --user status ogre-worker-OGRE-NN
# The Jira site id stays out of the repository: set OGRE_JIRA_CLOUD_ID in the environment or in
# ${XDG_CONFIG_HOME:-~/.config}/ogre-cycle/env (a shell file, for example OGRE_JIRA_CLOUD_ID=...).
cfg=${XDG_CONFIG_HOME:-$HOME/.config}/ogre-cycle/env
[ -f "$cfg" ] && . "$cfg"
set -uo pipefail

# The main checkout (holds ogre.sfc and ogre.state), also when run from a worktree.
repo=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
state=${OGRE_CYCLE_STATE:-$HOME/.local/state/ogre-cycle}
mkdir -p "$state"

unit() { echo "ogre-worker-$1"; }
alive() { systemctl --user -q is-active "$(unit "$1")"; }

case ${1:-} in
status)
    for p in "$state"/OGRE-*.branch; do
        [ -e "$p" ] || { echo "no workers"; exit 0; }
        key=$(basename "$p" .branch)
        st=dead; alive "$key" && st=alive
        echo "$key $st $(cat "$state/$key.branch" 2>/dev/null) | $(tail -c 300 "$state/$key.log" 2>/dev/null | tr '\n' ' ' | tail -c 160)"
    done
    ;;
start)
    key=${2:?usage: tools/worker.sh start OGRE-NN [note]}
    note=${3:-}
    alive "$key" && { echo "$key: already running"; exit 0; }
    num=${key#OGRE-}
    git -C "$repo" fetch -q origin
    branch=$(git -C "$repo" for-each-ref --format='%(refname:lstrip=-1)' "refs/heads/ogre-$num-*" "refs/remotes/origin/ogre-$num-*" | head -1)
    [ -n "$branch" ] || branch=ogre-$num-work
    wt=$repo/.claude/worktrees/$key
    # Reuse a worktree that already has the branch checked out (for example one left by an earlier agent).
    held=$(git -C "$repo" worktree list --porcelain | awk -v b="refs/heads/$branch" '/^worktree /{w=$2} $0=="branch "b{print w}')
    [ -n "$held" ] && wt=$held
    if [ ! -d "$wt" ]; then
        if git -C "$repo" show-ref -q "refs/heads/$branch"; then
            git -C "$repo" worktree add -q "$wt" "$branch"
        elif git -C "$repo" show-ref -q "refs/remotes/origin/$branch"; then
            git -C "$repo" worktree add -q -b "$branch" "$wt" "origin/$branch"
        else
            git -C "$repo" worktree add -q -b "$branch" "$wt" origin/main
        fi || { echo "$key: worktree add failed"; exit 2; }
    fi
    echo "$branch" >"$state/$key.branch"
    prompt="You are the Sonnet worker for Jira item $key (Atlassian cloudId ${OGRE_JIRA_CLOUD_ID:?set OGRE_JIRA_CLOUD_ID (see tools/cycle.sh)}).
Read the item with getJiraIssue (view evidence); it is the spec. Follow AGENTS.md, including its token-budget rules.
You are in worktree $wt on branch $branch. If the branch already has commits, a previous worker stopped (often on a rate limit): review its commits and continue from there.
Commit work in progress often. Configure tests with -DOGRE_TEST_INSTALL=$HOME/.local/share/ogre-test/inst -DOGRE_TEST_STATE=$repo/ogre.state -DOGRE_TEST_ROM=$repo/ogre.sfc.
Finish every acceptance criterion. Run the full ctest suite; all tests must pass. Squash into one conventional commit ending with \"($key)\", rebase onto origin/main, push, and open a PR against main with gh pr create (title starts with \"$key:\"). Never add Co-Authored-By or other attribution lines.
Then add a Jira comment on $key (criteria met, criteria not met, limits) and move it to Code Review with transition \"Work Finished Need Review\". Do NOT merge.
If you cannot continue, move it to Blocked (transition \"In Progress to Blocked\") with a comment saying why.
$note"
    # --collect unloads the unit when it ends, so the same name can be started again after a failure.
    # --allowedTools pre-approves the PR step: the auto-mode classifier denies it otherwise,
    # and the worker stalls with a finished branch and no PR (OGRE-103).
    systemd-run --user -q --collect --unit="$(unit "$key")" --working-directory="$wt" \
        --setenv=PATH="$PATH" --setenv=HOME="$HOME" \
        -p StandardInput=null -p StandardOutput=append:"$state/$key.log" -p StandardError=append:"$state/$key.log" \
        "$(command -v claude)" -p "$prompt" --model sonnet --permission-mode auto \
        --allowedTools "Bash(gh pr create:*)" \
        || { echo "$key: systemd-run failed"; exit 2; }
    echo "$key: started on $branch (log: $state/$key.log)"
    ;;
*)
    echo "usage: tools/worker.sh start OGRE-NN [note] | status"; exit 2 ;;
esac
