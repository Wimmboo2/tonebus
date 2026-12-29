#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMGUI_DIR="$ROOT/third_party/imgui"
MA_DIR="$ROOT/third_party/miniaudio"
SS_DIR="$ROOT/third_party/signalsmith-stretch"
JSON_DIR="$ROOT/third_party/json"
OBJ_DIR="$ROOT/build/imgui_obj"
OUT_BIN="$ROOT/build/tonebus_preview"

mkdir -p "$OBJ_DIR" "$ROOT/build"
SDL_CFLAGS=$(sdl2-config --cflags)
SDL_LIBS=$(sdl2-config --libs)

for f in imgui imgui_draw imgui_tables imgui_widgets; do
  if [[ ! -f "$OBJ_DIR/$f.o" || "$IMGUI_DIR/$f.cpp" -nt "$OBJ_DIR/$f.o" ]]; then
    clang++ -std=c++17 -O2 -I"$IMGUI_DIR" -c "$IMGUI_DIR/$f.cpp" -o "$OBJ_DIR/$f.o"
  fi
done
if [[ ! -f "$OBJ_DIR/imgui_impl_sdl2.o" || "$IMGUI_DIR/backends/imgui_impl_sdl2.cpp" -nt "$OBJ_DIR/imgui_impl_sdl2.o" ]]; then
  clang++ -std=c++17 -O2 -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" $SDL_CFLAGS -c "$IMGUI_DIR/backends/imgui_impl_sdl2.cpp" -o "$OBJ_DIR/imgui_impl_sdl2.o"
fi
if [[ ! -f "$OBJ_DIR/imgui_impl_opengl3.o" || "$IMGUI_DIR/backends/imgui_impl_opengl3.cpp" -nt "$OBJ_DIR/imgui_impl_opengl3.o" ]]; then
  clang++ -std=c++17 -O2 -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" -c "$IMGUI_DIR/backends/imgui_impl_opengl3.cpp" -o "$OBJ_DIR/imgui_impl_opengl3.o"
fi
if [[ -f "$MA_DIR/miniaudio.c" && ( ! -f "$OBJ_DIR/miniaudio.o" || "$MA_DIR/miniaudio.c" -nt "$OBJ_DIR/miniaudio.o" ) ]]; then
  clang -O2 -I"$MA_DIR" -c "$MA_DIR/miniaudio.c" -o "$OBJ_DIR/miniaudio.o"
fi
if [[ -f "$ROOT/src/engine/stretch_wrap.cpp" && -f "$SS_DIR/signalsmith-stretch.h" && ( ! -f "$OBJ_DIR/stretch_wrap.o" || "$ROOT/src/engine/stretch_wrap.cpp" -nt "$OBJ_DIR/stretch_wrap.o" ) ]]; then
  clang++ -std=c++17 -O2 -I"$ROOT/src" -I"$SS_DIR" -c "$ROOT/src/engine/stretch_wrap.cpp" -o "$OBJ_DIR/stretch_wrap.o"
fi
if [[ ! -f "$OBJ_DIR/embedded_fonts.o" || "$ROOT/src/ui/embedded_fonts.cpp" -nt "$OBJ_DIR/embedded_fonts.o" ]]; then
  clang++ -std=c++17 -O2 -I"$ROOT/src" -c "$ROOT/src/ui/embedded_fonts.cpp" -o "$OBJ_DIR/embedded_fonts.o"
fi

clang++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -I"$ROOT/src" -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" -I"$JSON_DIR" $SDL_CFLAGS \
  "$ROOT/src/ui/theme.cpp" "$ROOT/src/ui/icons.cpp" "$ROOT/src/ui/widgets.cpp" "$ROOT/src/ui/mock_engine.cpp" "$ROOT/src/ui/app_ui.cpp" "$ROOT/src/platform/preview_linux.cpp" \
  "$OBJ_DIR/embedded_fonts.o" \
  "$OBJ_DIR/imgui.o" "$OBJ_DIR/imgui_draw.o" "$OBJ_DIR/imgui_tables.o" "$OBJ_DIR/imgui_widgets.o" "$OBJ_DIR/imgui_impl_sdl2.o" "$OBJ_DIR/imgui_impl_opengl3.o" \
  $SDL_LIBS -lGL -ldl -lpthread -o "$OUT_BIN"
echo "BUILD_OK $OUT_BIN"

if [[ "${BUILD_TESTS:-0}" == "1" ]]; then
  clang++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/src" -I"$MA_DIR" -I"$JSON_DIR" \
    "$ROOT/tests/dsp_tests.cpp" \
    "$ROOT/src/core/config_store.cpp" \
    "$ROOT/src/platform/driver_mgr.cpp" \
    "$ROOT/src/engine/dsp_chain.cpp" \
    "$ROOT/src/engine/clip_loader.cpp" \
    "$ROOT/src/engine/soundboard_mixer.cpp" \
    "$OBJ_DIR/embedded_fonts.o" \
    "$OBJ_DIR/miniaudio.o" \
    "$OBJ_DIR/stretch_wrap.o" \
    -lpthread -ldl -lm -o "$ROOT/build/dsp_tests"
  echo "BUILD_OK $ROOT/build/dsp_tests"

  clang++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/src" -I"$MA_DIR" -I"$JSON_DIR" \
    "$ROOT/tests/perf_bench.cpp" \
    "$ROOT/src/engine/perf_bench.cpp" \
    "$ROOT/src/engine/dsp_chain.cpp" \
    "$ROOT/src/engine/soundboard_mixer.cpp" \
    "$OBJ_DIR/miniaudio.o" \
    "$OBJ_DIR/stretch_wrap.o" \
    -lpthread -ldl -lm -o "$ROOT/build/perf_bench"
  echo "BUILD_OK $ROOT/build/perf_bench"
fi
