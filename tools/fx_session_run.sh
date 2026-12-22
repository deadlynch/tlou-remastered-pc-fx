#!/usr/bin/env bash
# fx fork: runs a command (over ssh, for example) inside the logged-in desktop session: DISPLAY,
# XAUTHORITY, XDG_RUNTIME_DIR and DBUS_SESSION_BUS_ADDRESS taken from a session process.
#
# Why: on 22 Dec 2026 `gamemoderun` was started over ssh without DBUS_SESSION_BUS_ADDRESS.
# libgamemode then fell back to D-Bus autolaunch (dbus-launch --autolaunch), which looped into a
# fork bomb of ~31,000 processes and needed a reboot. This script refuses to run without the
# session bus.
#
# usage: tools/fx_session_run.sh <command> [args...]
#   e.g. tools/fx_session_run.sh gamemoderun python3 tools/fx_ab.py --rounds 3
set -euo pipefail
if [[ $# -eq 0 ]]; then
    echo "usage: $0 <command> [args...]" >&2
    exit 2
fi
session=""
for name in xfce4-panel xfce4-session plasmashell gnome-shell xfwm4; do
    session=$(pgrep -u "$(id -u)" -x "$name" | head -1 || true)
    [[ -n $session ]] && break
done
if [[ -z $session ]]; then
    echo "No desktop session process found (log in first)." >&2
    exit 1
fi
while IFS= read -r -d '' entry; do
    case $entry in
        DISPLAY=*|XAUTHORITY=*|XDG_RUNTIME_DIR=*|DBUS_SESSION_BUS_ADDRESS=*|WAYLAND_DISPLAY=*)
            export "${entry?}" ;;
    esac
done < "/proc/$session/environ"
if [[ -z ${DBUS_SESSION_BUS_ADDRESS:-} ]]; then
    echo "The session has no DBUS_SESSION_BUS_ADDRESS: refusing to run (gamemode would autolaunch D-Bus)." >&2
    exit 1
fi
# Never let libdbus autolaunch a bus of its own.
export DBUS_SESSION_BUS_ADDRESS
exec "$@"
