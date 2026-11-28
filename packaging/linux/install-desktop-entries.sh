#!/bin/sh
# Add "Ogre Battle" and "Ogre Battle installer" to the application menu (current user only).
# Run it from the unpacked package folder; it records that folder's path in the entries.
# Remove them again with: rm ~/.local/share/applications/ogre.desktop ~/.local/share/applications/ogre-install.desktop
set -e
dir=$(cd "$(dirname "$0")" && pwd)
tpl=$dir/packaging
[ -d "$tpl" ] || tpl=$dir   # from the source tree the templates sit beside this script
apps=${XDG_DATA_HOME:-$HOME/.local/share}/applications
mkdir -p "$apps"
for n in ogre ogre-install; do
    sed "s|@DIR@|$dir|g" "$tpl/$n.desktop.in" > "$apps/$n.desktop"
    chmod 644 "$apps/$n.desktop"
    echo "wrote $apps/$n.desktop"
done
