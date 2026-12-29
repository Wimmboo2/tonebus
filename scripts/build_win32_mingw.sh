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
STRIP="${MINGW_STRIP:-x86_64-w64-mingw32-strip}"
LD="${MINGW_LD:-x86_64-w64-mingw32-ld}"

mkdir -p "$OBJ_DIR" "$ROOT/build"

# Split-compile cached objects: ImGui + miniaudio + stretch_wrap (-O2 ALWAYS)
# Windows embeds Inter & JetBrains Mono as standard RCDATA in tonebus.rc (not .rdata arrays).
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

echo "[mingw-res] tonebus.rc (icon + manifest + VERSIONINFO + RCDATA fonts)"
"$WINDRES" -I"$ROOT" -I"$ROOT/src/platform" "$ROOT/src/platform/tonebus.rc" -O coff -o "$OBJ_DIR/tonebus_res.o"

echo "[mingw-res] driver_install.rc"
"$WINDRES" -I"$ROOT" -I"$ROOT/src/driver_installer" "$ROOT/src/driver_installer/driver_install.rc" -O coff -o "$OBJ_DIR/driver_install_res.o"

# Prefer d3dcompiler_47 (ships with Windows 8.1/10/11) over legacy d3dcompiler_43.
D3DCOMP_FLAG="-ld3dcompiler"
if "$CXX" -print-file-name=libd3dcompiler_47.a | grep -qv "^libd3dcompiler_47.a$"; then
  D3DCOMP_FLAG="-ld3dcompiler_47"
fi

HARDEN_FLAGS=(-s -Wl,--nxcompat -Wl,--dynamicbase -Wl,--high-entropy-va)
if "$LD" --help 2>/dev/null | grep -q "no-insert-timestamp"; then
  HARDEN_FLAGS+=(-Wl,--no-insert-timestamp)
fi

echo "[mingw-tonebus] linking clean stripped standalone $OUT_EXE (compiler lib: $D3DCOMP_FLAG)"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
  -static -static-libgcc -static-libstdc++ -mwindows "${HARDEN_FLAGS[@]}" \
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
  -lole32 -luuid -lcomdlg32 -lshell32 -lwinmm -lpsapi \
  -static -lpthread \
  -o "$OUT_EXE"

echo "[mingw-installer] linking clean stripped standalone $OUT_INST"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
  -static -static-libgcc -static-libstdc++ "${HARDEN_FLAGS[@]}" \
  -I"$ROOT/src" \
  "$ROOT/src/driver_installer/main.cpp" \
  "$OBJ_DIR/driver_install_res.o" \
  -lsetupapi -lcrypt32 -ladvapi32 -lshell32 -luser32 \
  -static -lpthread \
  -o "$OUT_INST"

# Guarantee zero COFF/DWARF overlay bytes.
"$STRIP" --strip-all "$OUT_EXE"
"$STRIP" --strip-all "$OUT_INST"

echo "[pe-hygiene] verifying zero PE overlay & no cmd.exe inside tonebus.exe"
python3 - "$OUT_EXE" "$OUT_INST" <<'PY'
import struct, sys

for i, path in enumerate(sys.argv[1:]):
    raw = open(path, "rb").read()
    size = len(raw)
    e_lfanew = struct.unpack_from("<I", raw, 0x3C)[0]
    assert raw[e_lfanew:e_lfanew+4] == b"PE\0\0", f"Not a PE: {path}"
    num_sec = struct.unpack_from("<H", raw, e_lfanew + 6)[0]
    opt_size = struct.unpack_from("<H", raw, e_lfanew + 20)[0]
    sec_off = e_lfanew + 24 + opt_size
    max_end = 0
    for s_idx in range(num_sec):
        s = sec_off + s_idx * 40
        raw_size, raw_ptr = struct.unpack_from("<II", raw, s + 16)
        max_end = max(max_end, raw_ptr + raw_size)
    overlay = size - max_end
    print(f"PE_CHECK {path}: size={size} end_of_sections={max_end} overlay_bytes={overlay}")
    if overlay != 0:
        raise SystemExit(f"ERROR: non-zero PE overlay ({overlay} bytes) in {path}")
    if i == 0:
        low = raw.lower()
        assert b"cmd.exe" not in low and "cmd.exe".encode("utf-16le").lower() not in low, \
            "ERROR: cmd.exe string found inside tonebus.exe"
        assert b"currentversion\\run" not in low and "currentversion\\run".encode("utf-16le").lower() not in low, \
            "ERROR: CurrentVersion\\Run string found inside tonebus.exe"
        assert b"createprocessw" not in low, "ERROR: CreateProcessW found inside tonebus.exe"
        assert b"regsetvalueexw" not in low, "ERROR: RegSetValueExW found inside tonebus.exe"
        print("CMD_CHECK tonebus.exe: CLEAN (0 occurrences)")
        print("API_HYGIENE tonebus.exe: CLEAN")
PY

echo "MINGW_OK $OUT_EXE"
echo "MINGW_OK $OUT_INST"
ls -lh "$OUT_EXE" "$OUT_INST"
