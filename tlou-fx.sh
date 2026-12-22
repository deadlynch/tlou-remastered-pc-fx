#!/usr/bin/env bash
# fx fork: plays the game (no time limit) with gamemode (governor performance, GPU high) and the
# MangoHud overlay (FPS/frametime; Shift+F12 hides it). Game folder: $TLOU_GAME or ../CUSA00557/uroot.
cd -- "$(dirname -- "$0")"
game=${TLOU_GAME:-$(dirname "$PWD")/CUSA00557/uroot}
export MANGOHUD=${MANGOHUD:-1} MANGOHUD_CONFIG=${MANGOHUD_CONFIG:-fps,frametime,cpu_stats,core_load,gpu_stats,vram,frame_timing=1,position=top-left}
exec gamemoderun python3 tools/probe_tlou.py --game "$game" --boot --seconds 0 "$@"
