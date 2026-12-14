#!/usr/bin/env bash
# Merge gate for one pull request: rebase onto main if needed, build, run the full ctest suite
# (including the in-game tests), and print one summary line. With --merge it also pushes a
# rebased branch and squash-merges the PR, but only when every test passes.
#
#   tools/merge_gate.sh <pr-number> [--merge]
#
# Exit status: 0 pass (and merged with --merge), 1 tests or build failed, 2 rebase conflict or setup error.
# Full build and test logs go to $OGRE_GATE_LOGS (default ~/.local/state/ogre-gate); only the summary
# is printed, so a calling agent does not take the logs into its context.
#
# Environment:
#   OGRE_ROM            ROM used to make the test install and for ROM tests (default <repo>/ogre.sfc)
#   OGRE_TEST_INSTALL   test install (default ~/.local/share/ogre-test/inst, made on first use)
#   OGRE_TEST_STATE     save state for the state tests (default <repo>/ogre.state)
set -uo pipefail

pr=${1:?usage: tools/merge_gate.sh <pr-number> [--merge]}
merge=${2:-}
# The main checkout (holds ogre.sfc and ogre.state), also when run from a worktree.
repo=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
logs=${OGRE_GATE_LOGS:-$HOME/.local/state/ogre-gate}
rom=${OGRE_ROM:-$repo/ogre.sfc}
inst=${OGRE_TEST_INSTALL:-$HOME/.local/share/ogre-test/inst}
state=${OGRE_TEST_STATE:-$repo/ogre.state}
mkdir -p "$logs"
log=$logs/pr-$pr.log
: >"$log"

fail() { echo "PR #$pr: $2 (log: $log)"; exit "$1"; }

[ -f "$rom" ] || fail 2 "ROM not found at $rom"
branch=$(gh pr view "$pr" --repo rue9x/ogre-battle-native --json headRefName,state -q 'select(.state=="OPEN") | .headRefName') ||
    fail 2 "cannot read PR"
[ -n "$branch" ] || fail 2 "PR is not open"

git -C "$repo" fetch -q origin main "$branch" >>"$log" 2>&1 || fail 2 "fetch failed"
wt=$repo/.claude/worktrees/gate-$pr
git -C "$repo" worktree remove --force "$wt" >/dev/null 2>&1
git -C "$repo" worktree add -q --detach "$wt" "origin/$branch" >>"$log" 2>&1 || fail 2 "worktree add failed"
cleanup() { git -C "$repo" worktree remove --force "$wt" >/dev/null 2>&1; }
trap cleanup EXIT
cd "$wt" || fail 2 "no worktree"

rebased=0
orig=$(git rev-parse HEAD)
if ! git merge-base --is-ancestor origin/main HEAD; then
    if git -c user.name="$(git -C "$repo" config user.name)" -c user.email="$(git -C "$repo" config user.email)" \
        rebase -q origin/main >>"$log" 2>&1; then
        rebased=1
    else
        files=$(git diff --name-only --diff-filter=U | tr '\n' ' ')
        git rebase --abort >/dev/null 2>&1
        fail 2 "rebase onto main conflicts in: $files"
    fi
fi

build=build-gate
cmake -B "$build" -S . -DOGRE_ROM="$rom" >>"$log" 2>&1 || fail 1 "cmake configure failed"
cmake --build "$build" -j"$(nproc)" >>"$log" 2>&1 || {
    echo "PR #$pr: build failed (log: $log)"; grep -E 'error' "$log" | head -5; exit 1; }

# The in-game tests need an install made from the ROM by this build's installer.
if [ -z "$(ls -A "$inst/data/base" 2>/dev/null)" ]; then
    mkdir -p "$inst"
    "./$build/ogre-install" "$rom" --dest "$inst" >>"$log" 2>&1 || fail 2 "test install failed"
fi

cmake -B "$build" -S . -DOGRE_TEST_INSTALL="$inst" -DOGRE_TEST_STATE="$state" -DOGRE_TEST_ROM="$rom" >>"$log" 2>&1 ||
    fail 1 "cmake configure with test paths failed"
cmake --build "$build" -j"$(nproc)" >>"$log" 2>&1 || fail 1 "build failed"
ctest --test-dir "$build" -j8 --output-on-failure >>"$log" 2>&1
summary=$(grep -E 'tests passed' "$log" | tail -1)
failed=$(sed -n '/The following tests FAILED/,$p' "$log" | grep -E '^\s+[0-9]+ - ' | sed 's/^ *[0-9]* - //' | tr '\n' ';')
[ -n "$summary" ] || fail 1 "ctest did not run"
case $summary in
    "100% tests passed"*) ;;
    *) fail 1 "$summary; failed: $failed" ;;
esac

note=""
[ $rebased = 1 ] && note=" (rebased onto main)"
if [ "$merge" = "--merge" ]; then
    if [ $rebased = 1 ]; then
        git push -q --force-with-lease="refs/heads/$branch:$orig" origin "HEAD:$branch" >>"$log" 2>&1 || fail 2 "push of rebased branch failed"
        sleep 5
    fi
    # The merge commit is made by GitHub: give it the repository's commit email, or GitHub uses the
    # account's primary email (personal data in a public history).
    gh pr merge "$pr" --repo rue9x/ogre-battle-native --squash --delete-branch \
        --author-email "$(git -C "$repo" config user.email)" >>"$log" 2>&1 || fail 2 "gh pr merge failed"
    git -C "$repo" pull -q --ff-only >>"$log" 2>&1
    echo "PR #$pr: $summary$note; merged as $(git -C "$repo" rev-parse --short HEAD)"
else
    echo "PR #$pr: $summary$note; not merged"
fi
