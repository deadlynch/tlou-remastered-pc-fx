# Fork FX: The Last of Us Remastered em AMD FX (Piledriver) + Linux

Fork de [ravencaio/tlou-remastered-pc](https://github.com/ravencaio/tlou-remastered-pc),
ajustado para o FX-6300 + RX 580 rodando Void Linux. Branch de trabalho: `fx-tuning`.
O `main` acompanha o upstream (`git fetch upstream && git merge upstream/main`).

## O que muda em relação ao upstream

| Mudança | Arquivo | Por quê |
|---|---|---|
| Fixação das threads de GPU no **Linux** (`GOW3_GPU_THREAD_CORES`, padrão `auto`) | `gow3_pc/gpu/shim/gow3_threads.h` | No upstream isso só existe no Windows (medido lá: 36–42 → 46–48 FPS). O `auto` lê a topologia em `/sys` e distribui as threads pelos módulos do FX (cluster): no FX-6300 ficam `1,2,4` |
| `GOW3_MARCH` / `GOW3_CFLAGS` também no runtime em C | `gow3_pc/build.sh` | Antes, o `-march` só valia para a lib de GPU |
| `\n` literal no comando do cmake | `gow3_pc/build.sh` | Bug do upstream: passava um argumento `n` perdido para o cmake |
| `tlou_bench.py` no Linux | `tools/tlou_bench.py` | Carga da GPU via `gpu_busy_percent` (amdgpu), CPU por thread via `/proc`, encerra com `kill` |
| Runner A/B | `tools/fx_ab.py` | Compara configurações intercaladas (A B C A B C…) |
| **Anel de constantes consulta o driver no máximo a cada 100 µs** (`GOW3_RING_REFRESH_US`, 0 = upstream) | `gow3_pc/gpu/shadps4/video_core/renderer_vulkan/vk_constant_ring.h` | **+8–9% de FPS no FX** (ver abaixo) |

## Build no phenom (Void)

Dependências (uma vez):

```bash
sudo xbps-install -S SDL3-devel ffmpeg6-devel fmt-devel boost-devel robin-map xxHash-devel \
  glslang-devel VulkanMemoryAllocator SPIRV-Headers SPIRV-Tools-devel python3-pip
# Zydis/Zycore não existem no Void: compilados em ~/.local (~/build/zydis, v4.1.1)
```

Build otimizado para Piledriver:

```bash
cd gow3_pc
CMAKE_PREFIX_PATH=$HOME/.local CXXFLAGS=-I$HOME/.local/include CC=clang CXX=clang++ \
  GOW3_MARCH=bdver2 bash build.sh
# o FX não tem MOVBE: o port emula a instrução no boot, e para isso precisa do iced-x86
python3 -m pip install --no-cache-dir --target out/pydeps iced-x86
```

## Medir

Perfil de teste: copie um save para `analysis/tlou-test-saves` (o bench continua o checkpoint dele).

Sempre pelo `tools/fx_session_run.sh`, que importa o D-Bus da sessão. Rodar o `gamemoderun` por
SSH sem `DBUS_SESSION_BUS_ADDRESS` virou um fork bomb de `dbus-launch --autolaunch` em 22/12.

```bash
tools/fx_session_run.sh gamemoderun python3 tools/fx_ab.py --rounds 3 --seconds 30   # todas
tools/fx_session_run.sh gamemoderun python3 tools/fx_ab.py --only upstream,pin --turn    # só algumas, girando a câmera
```

Configurações candidatas (ver `CONFIGS` em `tools/fx_ab.py`):

O `tools/probe_tlou.py` já liga o draw pipe (`GOW3_DRAW_PIPE=1`) em toda execução.

- `upstream`: como o Linux rodava antes do fork (sem fixar threads)
- `pin`: threads de GPU fixas (padrão do fork)
- `nopipe`: draw pipe desligado (referência)
- `spin0`: spin-waits zerados (calibrados para 8 threads no upstream)
- `prep2`: 2 workers de preparação em vez de 3
- `prio-high`: prioridade alta nas threads de GPU e nas do jogo (precisa de `RLIMIT_NICE`; no phenom é 30)

## Pendências / hipóteses a medir

- ~~Custo da emulação do MOVBE~~: são só 154 instruções no eboot 1.11 (20 de leitura, 134 de escrita), custo desprezível
- Page faults do rastreamento de memória da GPU (`write faults/s` nas Frame stats)
- Afinidade das threads do jogo no Linux (`GOW3_GUEST_AFFINITY` só existe no Windows)

## Primeiro boot (22/12/2026, CUSA00557 com a 1.11 mesclada, FX @ 4,2 GHz)

Intro (casa da Sarah): 60 FPS cravados (vsync), thread de comandos da GPU 80–90% ociosa;
pinos 1,2,4; MOVBE emulado; 25 escritas de patch aplicadas no eboot europeu.

## Perf: a thread de comandos da GPU passava ~40% do tempo no kernel (22/12/2026)

Mesmo checkpoint (prólogo), FPS destravado, 1080p, FX @ 4,2 GHz, RX 580.

- `perf record` na thread `shadPS4:GpuComm` (89% de um núcleo, gargalo): **~40% em kernel**, quase todo em
  `drm_syncobj_query` (consulta do valor de um timeline semaphore).
- `perf stat -e syscalls:sys_enter_ioctl`: **~313.000 ioctl/s**, ~4,5 por draw.
- Unwinding DWARF: todos vêm de `Rasterizer::CollectRingBindings → ConstantRing::Allocate → ConstantRing::Retire
  → Semaphore::Refresh`. Com a GPU alguns quadros atrás, o anel de 32 MiB vive cheio, e **toda** alocação chamava
  `Retire`, que **sempre** consultava o driver, quase sempre para ouvir "ainda em uso".
- Anel de 128 MiB (`GOW3_CONSTANT_RING_MB=128`): os ioctl caem 99,9%, mas o FPS **cai** (42,7 → 40,3). A GPU
  passa a ler as constantes da memória do sistema pelo **PCIe 2.0** da AM3+ (carga da GPU 34% → 60%).
- Correção: o anel continua em 32 MiB, mas `Retire` só consulta o driver se a última consulta tiver mais de 100 µs.

| Config | FPS | µs/draw (GpuComm) | Pior quadro |
|---|---|---|---|
| Correção (A) | **47,0** | 10,33 | 36 ms |
| Original (`GOW3_RING_REFRESH_US=0`) | 43,8 | 12,51 | 28 ms |
| Correção (B) | **47,7** | 10,07 | 37 ms |

Pior quadro maior: com a CPU mais livre, a thread passa a esperar mais a GPU (9,9% → 14%).

Pinning das threads (`GOW3_GPU_THREAD_CORES`): **sem efeito no FX** (42,8 solto contra 42,5 fixo).

## Shader preparation for CUSA00557 (EU), 22/12/2026

`gow3_pc/shaders/shader_locations_CUSA00557.txt`: index generated with `tools/tlou_shader_locations.py --index` on
the EU files (59 s on the FX), keeping the shaders of the upstream list. Load patches (`p=`) were copied from the
CUSA00552 index by hash: same code, and the code length matches for all of them. Coverage is 16,429 of 16,518 shaders
(12,335 at the same offset as in the US files). `tlou-fx.sh` turns on `GOW3_SHADER_PREP=1` and picks the index from the
`param.sfo` title.

First start on the FX: **15,172 variants translated in 30 s** (4 threads, 58 failures from the shaders missing in the
EU index, 6,244 already cached), then the background precompile built **5,108 pipelines in 50 s**. Done once per
shader cache.

### Fresh cache: the whole list, and the 32 MB walker buffer (22/12/2026)

Shader preparation only stores the pipeline keys whose stages it translated itself. Shaders already in the cache
from play keep their own permutation numbers, so their keys are left out: on a cache with 6,244 variants from play,
only 5,492 of the list's keys went in, and gameplay still stalled for up to 0.9 s (236 compiles at once). **Prepare
on a fresh cache** (move `analysis/tlou-user/cache` aside): **24,102 keys** go in.

With the whole list, the background precompile crashed at ~19k pipelines with `code is too big` (xbyak). The SRT
walkers (JIT code reading each shader's resource tables) live in a fixed 32 MB buffer
(`flatten_extended_userdata_pass.cpp`). It is now 256 MB, reserved and not committed. The precompile then
finished: 24,778 pipelines checked, 0 unusable.

### Compiling new pipelines in parallel (`GOW3_PARALLEL_PIPELINES=1`), 22/12/2026

The shaders still missing from the list (outside the upstream's checkpoint walk) are translated and compiled on
first use. Before, the GPU thread compiled them **one after another**: 236 compiles meant a ~900 ms frame. The
port already has an opt-in that builds new pipelines **at once on the compiler threads**, the draw waiting for its
own pipeline (**no draw skipped**, unlike `async_shaders`, which the author keeps off for crashes). `tlou-fx.sh` turns
it on.

| Burst | Before | Parallel |
|---|---|---|
| ~130–150 compiles | ~900 ms | 90–276 ms |
| ~40–50 compiles | ~250 ms | ~98 ms |
| ~14 compiles | 80–115 ms | ~51 ms |

No graphical errors or crashes in the session. What remains is shader translation, still serial on the GPU thread,
and bursts that use up every core when entering a new area.

Considered and dropped: **Graphics Pipeline Library**. In the measured session, **every** new pipeline came with a
new shader (0 of 322 reused only known modules). GPL would split the compile, not remove it: an estimated 20–30%,
for days of work.

## PGO on Linux (clang), 22/12/2026

Profile from **~11 min of play** in the military city (heavy area) with the instrumented build, then the optimized
build. Interleaved A/B at the same checkpoint, uncapped:

| | No PGO | PGO (A) | PGO (B) |
|---|---|---|---|
| FPS | 45.9 | **52.5** | **52.2** |
| µs/draw (GPU command thread) | 10.46 | 8.55 | 8.64 |
| Draw recording thread (the bottleneck) busy | 79.8% | 75.1% | 75.2% |

**+14% FPS.** The profile is spread thin over the recording thread (BindBuffers, GetSharp, ObtainBuffer...), and
that is where PGO pays off. Day total at this checkpoint: 43.8 → 52.3 FPS (+20%).

How to (the profile is tied to the source; `pgo/` is git-ignored, redo it after updates):

```bash
cd gow3_pc
GOW3_PGO=generate <build vars> bash build.sh     # instrumented: slower, writes pgo/*.profraw every 30 s
../tlou-fx.sh                                    # play 10-15 min, heavy areas
llvm-profdata merge -o pgo/tlou.profdata pgo/*.profraw
<build vars> bash build.sh                       # build.sh now uses pgo/tlou.profdata by itself
```
