#!/usr/bin/env bash
# fx fork: plays the game (no time limit) with gamemode (governor performance, GPU high) and the
# MangoHud overlay (FPS/frametime; Shift+F12 hides it) and lsfg-vk frame generation (profile
# "Default" of ~/.config/lsfg-vk/conf.toml, x2: the game capped at 30 in tlou.ini -> 60 on a 60 Hz
# screen; LSFGVK_PROFILE= (empty) runs without it). Game folder: $TLOU_GAME or ../CUSA00557/uroot.
cd -- "$(dirname -- "$0")"
game=${TLOU_GAME:-$(dirname "$PWD")/CUSA00557/uroot}
export MANGOHUD=${MANGOHUD:-1} MANGOHUD_CONFIG=${MANGOHUD_CONFIG:-fps,frametime,cpu_stats,core_load,gpu_stats,vram,frame_timing=1,position=top-left}
export LSFGVK_PROFILE=${LSFGVK_PROFILE-Default}
exec gamemoderun python3 tools/probe_tlou.py --game "$game" --boot --seconds 0 "$@"
