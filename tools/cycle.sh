#!/usr/bin/env bash
# One orchestration cycle in a fresh headless session (tools/cycle_prompt.md). Run by the
# ogre-cycle systemd user timer; safe to run by hand. A lock keeps two cycles from overlapping.
set -uo pipefail
# The main checkout (holds ogre.sfc and ogre.state), also when run from a worktree.
repo=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
state=${OGRE_CYCLE_STATE:-$HOME/.local/state/ogre-cycle}
mkdir -p "$state"
exec 9>"$state/cycle.lock"
flock -n 9 || { echo "cycle already running"; exit 0; }
[ -f "$state/paused" ] && { echo "paused ($state/paused exists)"; exit 0; }
cd "$repo" || exit 2
# The Jira site id stays out of the repository: set OGRE_JIRA_CLOUD_ID in the environment or in
# ${XDG_CONFIG_HOME:-~/.config}/ogre-cycle/env (a shell file, for example OGRE_JIRA_CLOUD_ID=...).
cfg=${XDG_CONFIG_HOME:-$HOME/.config}/ogre-cycle/env
[ -f "$cfg" ] && . "$cfg"
cid=${OGRE_JIRA_CLOUD_ID:?set OGRE_JIRA_CLOUD_ID (see tools/cycle.sh)}
{
    echo "=== cycle $(date -Is)"
    claude -p "$(sed "s/@JIRA_CLOUD_ID@/$cid/g" tools/cycle_prompt.md)" --model "${OGRE_CYCLE_MODEL:-opus}" --permission-mode auto 2>&1 | tail -20
} >>"$state/cycle.log"
# A cycle that finds the release ready creates the pause file: tell the owner once.
if [ -f "$state/paused" ] && [ ! -f "$state/paused.notified" ]; then
    notify-send -u critical "OGRE" "Release ready: draft release v1.0.0 waits for you. Cycles are paused." 2>/dev/null
    touch "$state/paused.notified"
fi
tail -20 "$state/cycle.log"
