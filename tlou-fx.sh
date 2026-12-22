#!/usr/bin/env bash
# fx fork: plays the game (no time limit) with gamemode (governor performance, GPU high) and the
# MangoHud overlay (FPS/frametime; Shift+F12 hides it) and lsfg-vk frame generation (profile
# "Default" of ~/.config/lsfg-vk/conf.toml, x2: the game capped at 30 in tlou.ini -> 60 on a 60 Hz
# screen; LSFGVK_PROFILE= (empty) runs without it). Game folder: $TLOU_GAME or ../CUSA00557/uroot.
cd -- "$(dirname -- "$0")"
game=${TLOU_GAME:-$(dirname "$PWD")/CUSA00557/uroot}
export MANGOHUD=${MANGOHUD:-1} MANGOHUD_CONFIG=${MANGOHUD_CONFIG:-fps,frametime,cpu_stats,core_load,gpu_stats,vram,frame_timing=1,position=top-left}
export LSFGVK_PROFILE=${LSFGVK_PROFILE-Default}
# Shader preparation (whole-game list, once per shader cache: "Preparing shaders..." at the first
# start, ~10 min on an FX), with the shader index of this dump's title (CUSA00557 = EU);
# GOW3_SHADER_PREP=0 turns it off.
export GOW3_SHADER_PREP=${GOW3_SHADER_PREP:-1}
# New pipelines of a burst (a new area) built at once on the compiler threads, the draw waiting
# for its own (no draw skipped, unlike async shaders); upstream opt-in. GOW3_PARALLEL_PIPELINES=0: off.
export GOW3_PARALLEL_PIPELINES=${GOW3_PARALLEL_PIPELINES:-1}
title=$(grep -aoE 'CUSA[0-9]{5}' "$game/sce_sys/param.sfo" 2>/dev/null | head -1)
if [ -z "${GOW3_SHADER_LOCATIONS:-}" ] && [ -n "$title" ] && [ -f "gow3_pc/shaders/shader_locations_$title.txt" ]; then
    export GOW3_SHADER_LOCATIONS=$PWD/gow3_pc/shaders/shader_locations_$title.txt
fi
exec gamemoderun python3 tools/probe_tlou.py --game "$game" --boot --seconds 0 "$@"
