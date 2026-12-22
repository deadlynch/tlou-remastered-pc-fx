# Fork FX: The Last of Us Remastered em AMD FX (Piledriver) + Linux

Fork privado de [ravencaio/tlou-remastered-pc](https://github.com/ravencaio/tlou-remastered-pc),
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

```bash
python3 tools/fx_ab.py --rounds 3 --seconds 30            # todas as configurações
python3 tools/fx_ab.py --only upstream,pin+pipe --turn    # só algumas, girando a câmera
```

Configurações candidatas (ver `CONFIGS` em `tools/fx_ab.py`):

- `upstream`: como o Linux rodava antes do fork (sem fixar threads)
- `pin`: threads de GPU fixas (padrão do fork)
- `pin+pipe`: + `GOW3_DRAW_PIPE=1`. O draw pipe em dois estágios (+18–19% medido no upstream) só liga sozinho com 8 threads ou mais, então no FX fica desligado
- `pipe+spin0`: + spin-waits zerados (calibrados para 8 threads no upstream)
- `pipe+prep2`: + 2 workers de preparação em vez de 3
- `pipe+prio`: + prioridade alta nas threads de GPU (precisa de `RLIMIT_NICE`, por exemplo via gamemode)

## Pendências / hipóteses a medir

- Custo da emulação do MOVBE (`perf` nos sites quentes; trocar por `mov`+`bswap` inline sem `frame_in`/`frame_out` quando possível)
- Page faults do rastreamento de memória da GPU (`write faults/s` nas Frame stats)
- Afinidade das threads do jogo no Linux (`GOW3_GUEST_AFFINITY` só existe no Windows)
- Se `pin+pipe` ganhar, ligar o draw pipe por padrão com 6 threads ou mais
