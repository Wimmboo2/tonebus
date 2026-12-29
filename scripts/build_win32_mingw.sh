#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMGUI_DIR="$ROOT/third_party/imgui"
MA_DIR="$ROOT/third_party/miniaudio"
SS_DIR="$ROOT/third_party/signalsmith-stretch"
JSON_DIR="$ROOT/third_party/json"
OBJ_DIR="$ROOT/build/mingw_obj"
OUT_EXE="$ROOT/build/tonebus.exe"
OUT_INST="$ROOT/build/tonebus_driver_install.exe"

CXX="${MINGW_CXX:-x86_64-w64-mingw32-g++-posix}"
CC="${MINGW_CC:-x86_64-w64-mingw32-gcc-posix}"
WINDRES="${MINGW_WINDRES:-x86_64-w64-mingw32-windres}"

mkdir -p "$OBJ_DIR" "$ROOT/build"

# Split-compile cached objects: ImGui + miniaudio + stretch_wrap (-O2 ALWAYS) + embedded_fonts
for f in imgui imgui_draw imgui_tables imgui_widgets; do
  if [[ ! -f "$OBJ_DIR/$f.o" || "$IMGUI_DIR/$f.cpp" -nt "$OBJ_DIR/$f.o" ]]; then
    echo "[mingw-imgui] $f.cpp"
    "$CXX" -std=c++17 -O2 -I"$IMGUI_DIR" -c "$IMGUI_DIR/$f.cpp" -o "$OBJ_DIR/$f.o"
  fi
done

for b in imgui_impl_win32 imgui_impl_dx11; do
  if [[ ! -f "$OBJ_DIR/$b.o" || "$IMGUI_DIR/backends/$b.cpp" -nt "$OBJ_DIR/$b.o" ]]; then
    echo "[mingw-imgui] $b.cpp"
    "$CXX" -std=c++17 -O2 -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" \
      -c "$IMGUI_DIR/backends/$b.cpp" -o "$OBJ_DIR/$b.o"
  fi
done

if [[ ! -f "$OBJ_DIR/miniaudio.o" || "$MA_DIR/miniaudio.c" -nt "$OBJ_DIR/miniaudio.o" ]]; then
  echo "[mingw-audio] miniaudio.c (-O2)"
  "$CC" -O2 -DMA_ENABLE_ONLY_SPECIFIC_BACKENDS -DMA_ENABLE_WASAPI \
    -I"$MA_DIR" -c "$MA_DIR/miniaudio.c" -o "$OBJ_DIR/miniaudio.o"
fi

if [[ ! -f "$OBJ_DIR/stretch_wrap.o" || "$ROOT/src/engine/stretch_wrap.cpp" -nt "$OBJ_DIR/stretch_wrap.o" ]]; then
  echo "[mingw-dsp] stretch_wrap.cpp (-O2)"
  "$CXX" -std=c++17 -O2 -I"$ROOT/src" -I"$SS_DIR" \
    -c "$ROOT/src/engine/stretch_wrap.cpp" -o "$OBJ_DIR/stretch_wrap.o"
fi

if [[ ! -f "$OBJ_DIR/embedded_fonts.o" || "$ROOT/src/ui/embedded_fonts.cpp" -nt "$OBJ_DIR/embedded_fonts.o" ]]; then
  echo "[mingw-fonts] embedded_fonts.cpp (-O2)"
  "$CXX" -std=c++17 -O2 -I"$ROOT/src" \
    -c "$ROOT/src/ui/embedded_fonts.cpp" -o "$OBJ_DIR/embedded_fonts.o"
fi

echo "[mingw-res] tonebus.rc"
"$WINDRES" -I"$ROOT" -I"$ROOT/src/platform" "$ROOT/src/platform/tonebus.rc" -O coff -o "$OBJ_DIR/tonebus_res.o"

echo "[mingw-res] driver_install.rc"
"$WINDRES" -I"$ROOT" -I"$ROOT/src/driver_installer" "$ROOT/src/driver_installer/driver_install.rc" -O coff -o "$OBJ_DIR/driver_install_res.o"

# Prefer d3dcompiler_47 (ships with Windows 8.1/10/11) over legacy d3dcompiler_43.
D3DCOMP_FLAG="-ld3dcompiler"
if "$CXX" -print-file-name=libd3dcompiler_47.a | grep -qv "^libd3dcompiler_47.a$"; then
  D3DCOMP_FLAG="-ld3dcompiler_47"
fi

echo "[mingw-tonebus] linking standalone $OUT_EXE (compiler lib: $D3DCOMP_FLAG)"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
  -static -static-libgcc -static-libstdc++ -mwindows \
  -I"$ROOT/src" -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" -I"$MA_DIR" -I"$JSON_DIR" \
  "$ROOT/src/core/config_store.cpp" \
  "$ROOT/src/engine/dsp_chain.cpp" \
  "$ROOT/src/engine/clip_loader.cpp" \
  "$ROOT/src/engine/soundboard_mixer.cpp" \
  "$ROOT/src/engine/audio_engine.cpp" \
  "$ROOT/src/engine/perf_bench.cpp" \
  "$ROOT/src/ui/theme.cpp" \
  "$ROOT/src/ui/icons.cpp" \
  "$ROOT/src/ui/widgets.cpp" \
  "$ROOT/src/ui/app_ui.cpp" \
  "$ROOT/src/platform/driver_mgr.cpp" \
  "$ROOT/src/platform/win32_hotkeys.cpp" \
  "$ROOT/src/platform/win32_main.cpp" \
  "$OBJ_DIR/embedded_fonts.o" \
  "$OBJ_DIR/tonebus_res.o" \
  "$OBJ_DIR/imgui.o" \
  "$OBJ_DIR/imgui_draw.o" \
  "$OBJ_DIR/imgui_tables.o" \
  "$OBJ_DIR/imgui_widgets.o" \
  "$OBJ_DIR/imgui_impl_win32.o" \
  "$OBJ_DIR/imgui_impl_dx11.o" \
  "$OBJ_DIR/miniaudio.o" \
  "$OBJ_DIR/stretch_wrap.o" \
  -ld3d11 -ldxgi "$D3DCOMP_FLAG" -lgdi32 -ldwmapi \
  -lole32 -luuid -lcomdlg32 -lshell32 -ladvapi32 -lwinmm -lpsapi \
  -static -lpthread \
  -o "$OUT_EXE"

echo "[mingw-installer] linking standalone $OUT_INST"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
  -static -static-libgcc -static-libstdc++ \
  -I"$ROOT/src" \
  "$ROOT/src/driver_installer/main.cpp" \
  "$OBJ_DIR/driver_install_res.o" \
  -lsetupapi -lcrypt32 -ladvapi32 -lshell32 -luser32 \
  -static -lpthread \
  -o "$OUT_INST"

echo "MINGW_OK $OUT_EXE"
echo "MINGW_OK $OUT_INST"
ls -lh "$OUT_EXE" "$OUT_INST"
