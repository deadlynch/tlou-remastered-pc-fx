#!/usr/bin/env bash
# Makes dist/TLOU-Remastered-sandybridge-x86_64.AppImage from the folder tools/package_linux.sh leaves
# in dist/. APPIMAGETOOL names the appimagetool program (https://github.com/AppImage/appimagetool).
# The player data goes to ~/.local/share/tlou-remastered (tools/gow3_data.py). No game file ships.
set -euo pipefail
cd -- "$(dirname -- "$0")/.."
tool=${APPIMAGETOOL:?path of appimagetool}
package=dist/TLOU-Remastered-linux-sandybridge
appdir=dist/AppDir
out=dist/TLOU-Remastered-sandybridge-x86_64.AppImage
[[ -x $package/TLOU-Launcher ]] || { echo 'Run tools/package_linux.sh first' >&2; exit 1; }
rm -rf -- "$appdir" "$out"
mkdir -p "$appdir/usr"
cp -a "$package" "$appdir/usr/tlou"
cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
# No argument: the launcher. --play: the game with the settings last saved in the launcher.
here=$(dirname -- "$(readlink -f -- "$0")")
export GOW3_DATA_DIR="${GOW3_DATA_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/tlou-remastered}"
export PYTHONDONTWRITEBYTECODE=1
mkdir -p -- "$GOW3_DATA_DIR"
if [ "${1:-}" = --play ]; then
    shift
    exec "$here/usr/tlou/TLOU-Game" "$@"
fi
exec "$here/usr/tlou/TLOU-Launcher" "$@"
EOF
chmod 755 "$appdir/AppRun"
cat > "$appdir/tlou-remastered-sandybridge.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=TLOU Remastered PC port (Sandy Bridge)
Exec=AppRun
Icon=tlou-remastered-sandybridge
Terminal=false
Categories=Game;
EOF
# A plain icon of our own: the game's art does not ship.
cat > "$appdir/tlou-remastered-sandybridge.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256"><rect width="256" height="256" rx="48" fill="#26312b"/><path d="M96 72v112l88-56z" fill="#d9c79a"/></svg>
EOF
ARCH=x86_64 "$tool" --appimage-extract-and-run --no-appstream "$appdir" "$out"
rm -rf -- "$appdir"
ls -la "$out"
