# TonebusAudio Virtual Audio Driver (WDK)

MIT-licensed Windows 10 (2004+) / Windows 11 x64 kernel-mode PortCls/WaveRT loopback driver providing:

- **Render endpoint (app output):** `Speakers (Tonebus Virtual Out)`
- **Capture endpoint (Discord/OBS mic input):** `Microphone (Tonebus - Voice Changer)`
- **Hardware ID:** `ROOT\TonebusAudio`
- **Formats:** `44.1 kHz` & `48 kHz`, stereo, `16-bit PCM` and `32-bit float`
- **Architecture:** Single spinlock-safe kernel circular ring buffer bridging render -> capture with zero-fill silence on underrun (based on Microsoft SysVAD, `VirtualDrivers/Virtual-Audio-Driver`, and `JannesP/AudioMirror` conventions).

## Automated Cloud Build (Recommended — Zero Local SDK Required)

Push to GitHub and run **Actions -> Build Driver** (`.github/workflows/build-driver.yml`). It builds `Release|x64` with Visual Studio 2022 + WDK, creates `TonebusAudio.cat` with `Inf2Cat`, test-signs with a CI-generated cert, and uploads `tonebus-driver-x64-testsigned.zip`:

- `TonebusAudio.inf`
- `TonebusAudio.sys`
- `TonebusAudio.cat`
- `TonebusAudioTest.cer`

Extract those files into a `driver\` folder next to `tonebus.exe` and `tonebus_driver_install.exe`, then click **Install** inside `Audio & Setup`.

## Test-Signing vs. Signed Alternatives (Anti-Cheat Note)

Loading a test-signed kernel driver requires:

```cmd
bcdedit /set testsigning on
```

followed by a reboot. Some kernel anti-cheat games (e.g., Valorant Vanguard, Faceit, EAC configs) refuse to launch while Test-Signing mode is enabled. If you play those games, keep Test-Signing **off** and use a signed MIT/free virtual cable (such as `VirtualDrivers/Virtual-Audio-Driver` signed release or `VB-Cable`) — **tonebus** automatically detects both and routes through them in `Fallback Output`.

## Production Signing (Partner Center / SignPath)

For public zero-prompt installation on Windows 10/11 without Test-Signing:

1. Obtain an EV Code Signing Certificate (or apply for open-source signing via SignPath Foundation / Hardware Dev Center).
2. Run **Windows Hardware Lab Kit (HLK)** tests for `MEDIA` / audio adapter drivers against `TonebusAudio.sys`.
3. Submit the signed `.hlkx` package to the **Microsoft Partner Center Hardware Dashboard** for WHQL attestation/release signing.
4. Distribute the Microsoft-signed `.inf`/`.sys`/`.cat` (without any `.cer` file — `tonebus_driver_install.exe` automatically skips test-cert steps when no `.cer` is present).

## Local WDK Build

Requires Visual Studio 2022 + Desktop C++ + Windows Driver Kit (WDK 10/11):

```cmd
msbuild driver\TonebusAudio.sln /p:Configuration=Release /p:Platform=x64
```
