# Sandy Bridge build (branch `sandybridge`)

The [fx-tuning](https://github.com/deadlynch/tlou-remastered-pc-fx/tree/fx-tuning) branch of this fork (port release
0.6.6 plus the changes in [FX.md](FX.md)), built with `-march=sandybridge` for Intel's 2nd-generation Core CPUs
(i5-2500 and similar), packaged for Linux as a zip and an AppImage.

What differs from `fx-tuning`:

- `tools/isa_check.py` disassembles the runtime and fails on anything newer than Sandy Bridge.
- `tools/probe_tlou.py` picks the shader index of the dump's title (the EU one included) and turns on
  `GOW3_PARALLEL_PIPELINES`, as `tlou-fx.sh` does, so the launcher has them too.
- `launcher/updater.py` looks only for this build's package: the upstream update would replace it.
- The portable build links a static fmt when there is one. The header-only fmt changes the callers' code, and clang
  then discards the PGO profile of 45 functions of `vk_rasterizer.cpp`, the hottest ones among them.
- `tools/package_appimage.sh` makes the AppImage from the folder `tools/package_linux.sh` leaves in `dist/`.

## Building

Needs clang 21 or newer, lld and the libraries in the README. The profile names static functions by source path, so its
placeholder path is first replaced by your checkout's:

```bash
llvm-profdata merge -text -o /tmp/p.txt gow3_pc/pgo/tlou.profdata
sed -i "s#/__w/tlou-remastered-pc-fx/tlou-remastered-pc-fx/#$PWD/#g" /tmp/p.txt
llvm-profdata merge -o gow3_pc/pgo/tlou.profdata /tmp/p.txt

# FFmpeg: tools/build_ffmpeg_min.sh 6.1.3 <prefix>. SDL 3.4.22 with -DSDL_DEPS_SHARED=ON.
# fmt with -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON.
export PKG_CONFIG_PATH=<ffmpeg>/lib/pkgconfig:<sdl>/lib/pkgconfig CMAKE_PREFIX_PATH=<fmt>
export CFLAGS="-ffile-prefix-map=$PWD=." CXXFLAGS="-ffile-prefix-map=$PWD=." LDFLAGS=-fuse-ld=lld
CC=clang CXX=clang++ GOW3_PORTABLE=1 GOW3_MARCH=sandybridge GOW3_PGO=use bash gow3_pc/build.sh
python3 tools/isa_check.py gow3_pc/out/gow3-probe gow3_pc/out/gpu/libgow3gpu.so
bash tools/package_linux.sh --no-build
APPIMAGETOOL=<appimagetool> bash tools/package_appimage.sh
```
