#!/bin/sh
# Installs the project from the build folder $1 into an empty folder and checks the files of the extension.
folder=$(mktemp -d) || exit 1
trap 'rm -rf "$folder"' EXIT
DESTDIR=$folder cmake --install "$1" --prefix /usr >"$folder/log" 2>&1 || { cat "$folder/log" >&2; exit 1; }

extension=$folder/usr/share/gnome-shell/extensions/punto@devlab.by
cd "$extension" || exit 1
result=0
for file in metadata.json extension.js prefs.js icons/punto-symbolic.svg \
    $(sed -n "s/.* from '\.\/\([^']*\)';\$/\1/p" ./*.js | sort -u); do
    [ -s "$file" ] || { echo "missing: $file" >&2; result=1; }
done
[ -s setup.js ] || { echo "missing: setup.js" >&2; result=1; }
[ -x "$folder/usr/bin/punto-gnome-setup" ] || { echo "missing: usr/bin/punto-gnome-setup" >&2; result=1; }
gjs -c '
const [, bytes] = imports.gi.GLib.file_get_contents("metadata.json");
const data = JSON.parse(new TextDecoder().decode(bytes));
if (data.uuid !== "punto@devlab.by" || JSON.stringify(data["shell-version"]) !== "[\"50\"]")
    throw new Error(`metadata.json: ${JSON.stringify(data)}`);' || result=1
exit $result
