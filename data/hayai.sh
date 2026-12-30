#!/bin/sh
# Two copies would overwrite each other's progress and downloads.
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/hayai.lock"
if ! flock -n 9; then
    notify-send -a Hayai -i hayai "Hayai is already open" 2>/dev/null
    exit 0
fi
trap 'kill "$app" 2>/dev/null; wait "$app"; exit 1' INT HUP TERM
"$(dirname "$(readlink -f "$0")")/../lib/hayai/hayai" "$@" 9>&- &
app=$!
wait "$app"
