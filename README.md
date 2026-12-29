# tonebus

Ultra-lightweight, open-source C++ voice changer + soundboard frontend prototype built with **Dear ImGui** and a decoupled `MockEngine` (no real audio backend, `miniaudio`, `signalsmith stretch`, or virtual driver code in this phase).

## Architecture

- [`src/core/contracts.h`](src/core/contracts.h): Plain C++17 data structs + `IAudioEngine` interface. Zero ImGui or OS headers.
- [`src/ui/`](src/ui/): 100% OS-agnostic Dear ImGui frontend (`theme`, `icons`, `widgets`, `app_ui`, `mock_engine`). Zero `<windows.h>`, OpenGL, SDL, or DX11 calls.
- [`src/platform/preview_linux.cpp`](src/platform/preview_linux.cpp): SDL2 + OpenGL3 preview host for Linux visual testing.
- [`src/platform/win32_stub.cpp`](src/platform/win32_stub.cpp): Clean Win32 + DX11 drop-in production host stub.
- [`scripts/build_linux.sh`](scripts/build_linux.sh): Fast split `clang++` build (compiles Dear ImGui object files once).
- [`scripts/build_win32.ps1`](scripts/build_win32.ps1): Fast split MSVC Win32 + DX11 build script.
- [`scripts/vendor_imgui.ps1`](scripts/vendor_imgui.ps1): Vendors Dear ImGui `v1.91.8` locally into `third_party/imgui/`.

## Views

1. **Voicebox**: Search, `All`/`Favorites` filter, `A-Z`/`Recent` sort, randomize button, 16 custom-icon presets in a breathable 4-column grid, and contextual right inspector (module toggles, 6 custom sliders with numeric boxes, keybind assignment, `Duplicate` / `Reset`).
2. **Soundboard**: Board pills (`Main Board`, `Gaming`, `+ Board`), search, `Add Clip`, 12 sound pads with live teal bottom playback progress sweeps, and contextual clip inspector (`Play`/`Stop`, `Overlap`/`Restart`/`Toggle`, volume, keybind, file path, `Duplicate`/`Delete`).
3. **FX Rack**: Full 5-stage left-to-right signal chain (`Noise Gate` -> `Pitch & Formant` -> `3-Band EQ` with live response curve -> `Robot / Radio` -> `Reverb`) + bottom `Dry / Wet`, `Output Gain`, and `A / B Compare`.
4. **Hotkeys**: Searchable, filterable bindings table highlighting the intentional `Ctrl+Shift+3` conflict (`Robot` <-> `Airhorn`) in coral with a click-to-capture modal.
5. **Audio & Setup**: Mic/monitor pickers with live meter, test tone, sample rate / buffer size with latency readout, `tonebus Virtual Driver` status card, and tray / portable / startup toggles.
