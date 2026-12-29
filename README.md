# tonebus

Ultra-lightweight, open-source C++ voice changer and soundboard for Windows 10/11 built with **Dear ImGui**, **DX11**, **WASAPI (`miniaudio`)**, and **Signalsmith Stretch**.

- **Zero runtime dependencies:** single standalone static executable (`tonebus.exe`) with embedded `Inter` and `JetBrains Mono` fonts, multi-resolution icon, and PerMonitorV2 DPI manifest.
- **No external DLLs, no Electron, no Qt, no stray `imgui.ini`.**
- **5-stage real-time DSP chain:** Noise Gate -> Pitch & Formant -> 3-Band EQ -> Robot / Radio -> Stereo Reverb -> transparent `-0.5 dBFS` soft limiter.
- **16-voice soundboard mixer:** `.wav`, `.mp3`, `.flac` decoding off the audio thread, `Overlap`/`Restart`/`Toggle` modes, drag-and-drop import, global hotkeys with live conflict detection.
- **Zero-trace uninstall:** built-in confirmation modal + elevated `tonebus_driver_install.exe --purge-all` removes virtual driver, Driver Store package, test cert, `%APPDATA%\tonebus\`, startup registry key, and allowlisted binaries safely (never deletes parent folders like `Desktop` or `Downloads`).

## Quickstart (Windows 10/11)

1. Double-click **`build\tonebus.exe`** (move it anywhere — no extra files needed).
2. Open **Audio & Setup** to select your microphone, monitor headphones, and output device.
3. Optional virtual mic routing:
   - **Recommended on anti-cheat systems:** install a signed virtual cable (MIT `VirtualDrivers/Virtual-Audio-Driver` or `VB-Cable`) — **tonebus** auto-detects both and routes cleanly in `Fallback Output`.
   - **Custom `TonebusAudio` kernel driver:** run **Actions -> Build Driver** on GitHub, extract `tonebus-driver-x64-testsigned.zip` into `driver\` next to `tonebus.exe`, and click **Install** inside `Audio & Setup`. See [driver/README.md](driver/README.md) for test-signing and production signing details.

## Binaries

| File | Type | Size | Runtime DLLs |
| --- | --- | ---: | --- |
| `tonebus.exe` | Single-file GUI (`PE32+ x86-64`, stripped, `RCDATA` fonts) | `3.85 MB` (`4,034,048` bytes) | Windows system DLLs only (`D3DCOMPILER_47`, `d3d11`, `dwmapi`, `PSAPI`, etc.) |
| `tonebus_driver_install.exe` | Elevated UAC helper (`PE32+ x86-64`, stripped) | `1.09 MB` (`1,143,808` bytes) | Windows system DLLs only (`SETUPAPI`, `CRYPT32`, `SHELL32`, `ADVAPI32`, etc.) |

## Performance & Resource Footprint

Measured via `./build/perf_bench` (`-O2`, 48 kHz, 10 seconds per case, 8 logical cores):

- **Memory (RSS):** baseline `1.88 MB` | loaded (16 presets + 8×3s stereo clips) `13.50 MB` | post-10s steady `13.95 MB` | peak `13.95 MB` (`+0.44 MB` delta — zero leak)

| Scenario | Block | Budget (µs) | Avg (µs) | p99 (µs) | Max (µs) | 1-Core RT CPU % | Est Sys CPU % | Underruns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Bypass / Idle Pass-Through | 128 | 2666.7 | 52.1 | 119.4 | 173.6 | 1.95% | 0.24% | 0 |
| Full FX (Radio Cop) | 128 | 2666.7 | 39.5 | 85.9 | 124.0 | 1.48% | 0.19% | 0 |
| Heavy (FX + 4 Clips) | 128 | 2666.7 | 40.7 | 90.8 | 133.0 | 1.52% | 0.19% | 0 |
| Bypass / Idle Pass-Through | 256 | 5333.3 | 99.9 | 173.9 | 197.9 | 1.87% | 0.23% | 0 |
| Full FX (Radio Cop) | 256 | 5333.3 | 79.3 | 148.6 | 158.6 | 1.49% | 0.19% | 0 |
| Heavy (FX + 4 Clips) | 256 | 5333.3 | 81.1 | 151.2 | 181.8 | 1.52% | 0.19% | 0 |

Run the exact same benchmark natively on your own Windows hardware:

```cmd
tonebus.exe --bench
```

When invoked from a terminal it prints the table directly; if launched without a parent console it writes `tonebus_bench.txt` next to `tonebus.exe` and displays a summary dialog.

## Building

```bash
# Headless DSP unit tests + performance benchmark + Linux preview GUI
BUILD_TESTS=1 bash scripts/build_linux.sh
./build/dsp_tests
./build/perf_bench

# Cross-compile standalone Windows executables (MinGW-w64)
bash scripts/build_win32_mingw.sh
```

See `.github/workflows/build-driver.yml` (cloud WDK `.sys`/`.inf`/`.cat` build) and `.github/workflows/release.yml` (combined app + driver release packaging).

## License

MIT License — see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
