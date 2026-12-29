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

# Fast split-compile cache: ImGui + miniaudio + stretch_wrap (-O2 ALWAYS)
for f in imgui imgui_draw imgui_tables imgui_widgets; do
  if [[ ! -f "$OBJ_DIR/$f.o" || "$IMGUI_DIR/$f.cpp" -nt "$OBJ_DIR/$f.o" ]]; then
    echo "[imgui] $f.cpp"
    clang++ -std=c++17 -O2 -I"$IMGUI_DIR" -c "$IMGUI_DIR/$f.cpp" -o "$OBJ_DIR/$f.o"
  fi
done

if [[ ! -f "$OBJ_DIR/imgui_impl_sdl2.o" ]]; then
  clang++ -std=c++17 -O2 -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" $SDL_CFLAGS \
    -c "$IMGUI_DIR/backends/imgui_impl_sdl2.cpp" -o "$OBJ_DIR/imgui_impl_sdl2.o"
fi

if [[ ! -f "$OBJ_DIR/imgui_impl_opengl3.o" ]]; then
  clang++ -std=c++17 -O2 -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" \
    -c "$IMGUI_DIR/backends/imgui_impl_opengl3.cpp" -o "$OBJ_DIR/imgui_impl_opengl3.o"
fi

if [[ -f "$MA_DIR/miniaudio.c" ]]; then
  if [[ ! -f "$OBJ_DIR/miniaudio.o" || "$MA_DIR/miniaudio.c" -nt "$OBJ_DIR/miniaudio.o" ]]; then
    echo "[miniaudio] miniaudio.c"
    clang -O2 -I"$MA_DIR" -c "$MA_DIR/miniaudio.c" -o "$OBJ_DIR/miniaudio.o"
  fi
fi

if [[ -f "$ROOT/src/engine/stretch_wrap.cpp" && -f "$SS_DIR/signalsmith-stretch.h" ]]; then
  if [[ ! -f "$OBJ_DIR/stretch_wrap.o" || "$ROOT/src/engine/stretch_wrap.cpp" -nt "$OBJ_DIR/stretch_wrap.o" ]]; then
    echo "[dsp] stretch_wrap.cpp (-O2)"
    clang++ -std=c++17 -O2 -I"$ROOT/src" -I"$SS_DIR" \
      -c "$ROOT/src/engine/stretch_wrap.cpp" -o "$OBJ_DIR/stretch_wrap.o"
  fi
fi

echo "[tonebus] linking $OUT_BIN"
clang++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
  -I"$ROOT/src" -I"$IMGUI_DIR" -I"$IMGUI_DIR/backends" -I"$JSON_DIR" $SDL_CFLAGS \
  "$ROOT/src/ui/theme.cpp" \
  "$ROOT/src/ui/icons.cpp" \
  "$ROOT/src/ui/widgets.cpp" \
  "$ROOT/src/ui/mock_engine.cpp" \
  "$ROOT/src/ui/app_ui.cpp" \
  "$ROOT/src/platform/preview_linux.cpp" \
  "$OBJ_DIR/imgui.o" \
  "$OBJ_DIR/imgui_draw.o" \
  "$OBJ_DIR/imgui_tables.o" \
  "$OBJ_DIR/imgui_widgets.o" \
  "$OBJ_DIR/imgui_impl_sdl2.o" \
  "$OBJ_DIR/imgui_impl_opengl3.o" \
  $SDL_LIBS -lGL -ldl -lpthread \
  -o "$OUT_BIN"

echo "BUILD_OK $OUT_BIN"
