#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "../src/core/audio_routing.h"
#include "../src/core/config_store.h"
#include "../src/core/eq_math.h"
#include "../src/core/purge_safety.h"
#include "../src/core/spsc_queue.h"
#include "../src/engine/clip_loader.h"
#include "../src/engine/dsp_chain.h"
#include "../src/engine/soundboard_mixer.h"
#include "../src/platform/driver_mgr.h"
#include "../src/ui/embedded_fonts.h"

namespace {

int g_failed = 0;

void check(bool cond, const char* name) {
    if (cond) {
        std::cout << "[PASS] " << name << "\n";
    } else {
        std::cout << "[FAIL] " << name << "\n";
        g_failed++;
    }
}

bool allFinite(const std::vector<float>& buf) {
    for (float v : buf) {
        if (!std::isfinite(v)) return false;
    }
    return true;
}

float rmsOf(const std::vector<float>& stereo, size_t startFrame = 0) {
    double sum = 0.0;
    size_t count = 0;
    for (size_t i = startFrame * 2; i < stereo.size(); ++i) {
        sum += static_cast<double>(stereo[i]) * static_cast<double>(stereo[i]);
        count++;
    }
    return count > 0 ? static_cast<float>(std::sqrt(sum / static_cast<double>(count))) : 0.0f;
}

float peakOf(const std::vector<float>& stereo) {
    float p = 0.0f;
    for (float v : stereo) p = std::max(p, std::fabs(v));
    return p;
}

std::vector<float> makeSineMono(float freqHz, float sr, int frames, float amp = 0.35f) {
    std::vector<float> out(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        out[i] = std::sin(2.0f * 3.14159265f * freqHz * static_cast<float>(i) / sr) * amp;
    }
    return out;
}

void writeTestWav(const std::string& path, float freqHz, uint32_t sr, uint32_t frames) {
    const uint16_t numChannels = 2;
    const uint16_t bitsPerSample = 16;
    const uint32_t byteRate = sr * numChannels * (bitsPerSample / 8);
    const uint16_t blockAlign = numChannels * (bitsPerSample / 8);
    const uint32_t dataBytes = frames * blockAlign;
    const uint32_t riffSize = 36 + dataBytes;

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write("RIFF", 4);
    f.write(reinterpret_cast<const char*>(&riffSize), 4);
    f.write("WAVEfmt ", 8);
    const uint32_t fmtSize = 16;
    const uint16_t audioFmt = 1;
    f.write(reinterpret_cast<const char*>(&fmtSize), 4);
    f.write(reinterpret_cast<const char*>(&audioFmt), 2);
    f.write(reinterpret_cast<const char*>(&numChannels), 2);
    f.write(reinterpret_cast<const char*>(&sr), 4);
    f.write(reinterpret_cast<const char*>(&byteRate), 4);
    f.write(reinterpret_cast<const char*>(&blockAlign), 2);
    f.write(reinterpret_cast<const char*>(&bitsPerSample), 2);
    f.write("data", 4);
    f.write(reinterpret_cast<const char*>(&dataBytes), 4);

    for (uint32_t i = 0; i < frames; ++i) {
        const float s = std::sin(2.0f * 3.14159265f * freqHz * static_cast<float>(i) / static_cast<float>(sr)) * 0.5f;
        const int16_t sample = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 32767.0f);
        f.write(reinterpret_cast<const char*>(&sample), 2);
        f.write(reinterpret_cast<const char*>(&sample), 2);
    }
}

void testSpscAndRing() {
    tonebus::SpscQueue<int, 16> q;
    int v = 0;
    check(!q.pop(v), "SPSC empty pop returns false");
    for (int i = 0; i < 15; ++i) check(q.push(i), "SPSC push succeeds");
    check(!q.push(99), "SPSC full push returns false");
    bool orderOk = true;
    for (int i = 0; i < 15; ++i) {
        if (!q.pop(v) || v != i) orderOk = false;
    }
    check(orderOk, "SPSC FIFO order preserved");

    tonebus::AudioRingBuffer<4096> ring;
    std::vector<float> in(2048 * 2, 0.25f);
    std::vector<float> out(512 * 2, 0.0f);
    check(ring.writeStereo(in.data(), 2048) == 2048, "AudioRingBuffer writes 2048 frames");
    ring.readStereoDriftSafe(out.data(), 512, 1024);
    check(allFinite(out) && std::fabs(out[100] - 0.25f) < 0.01f, "AudioRingBuffer drift-safe read preserves signal");
}

void testDspModules() {
    constexpr float sr = 48000.0f;
    constexpr int frames = 4096;
    tonebus::DspChain dsp;
    dsp.prepare(sr, 512);

    // 1. Noise Gate attenuates quiet signal
    {
        auto quiet = makeSineMono(440.0f, sr, frames, 0.002f);
        std::vector<float> out(frames * 2, 0.0f);
        tonebus::FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -30.0f; fx.gateReductionDb = -40.0f; fx.gateReleaseMs = 20.0f;
        fx.pitchEnabled = false; fx.eqEnabled = false; fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 100.0f;
        dsp.process(quiet.data(), out.data(), frames, fx, true, false);
        check(allFinite(out), "Noise Gate output finite");
        check(rmsOf(out, frames / 2) < 0.001f, "Noise Gate attenuates below threshold");
    }

    // 2. Signalsmith Pitch & Formant shifting produces finite non-silent output
    {
        dsp.reset();
        auto tone = makeSineMono(220.0f, sr, 8192, 0.35f);
        std::vector<float> out(8192 * 2, 0.0f);
        tonebus::FxParams fx;
        fx.gateEnabled = false; fx.pitchEnabled = true; fx.pitchSemitones = 5.0f; fx.formantShift = -20.0f; fx.pitchMix = 100.0f;
        fx.eqEnabled = false; fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 100.0f;
        dsp.process(tone.data(), out.data(), 8192, fx, true, false);
        check(allFinite(out), "Pitch & Formant output finite");
        check(rmsOf(out, 4096) > 0.05f, "Pitch & Formant outputs active audio");
    }

    // 3. 3-Band EQ real magnitude response + audio boost
    {
        dsp.reset();
        const float boostMag = tonebus::eq::chainMagnitudeDb(1200.0f, sr, 0.0f, 8.0f, 0.0f);
        check(boostMag > 6.5f && boostMag < 8.5f, "EQ math peaking 1.2kHz +8dB matches biquad theory");

        auto midTone = makeSineMono(1200.0f, sr, frames, 0.1f);
        std::vector<float> flatOut(frames * 2, 0.0f);
        std::vector<float> boostOut(frames * 2, 0.0f);
        tonebus::FxParams fx;
        fx.gateEnabled = false; fx.pitchEnabled = false; fx.eqEnabled = true; fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 100.0f;
        dsp.process(midTone.data(), flatOut.data(), frames, fx, true, false);
        dsp.reset();
        fx.eqMidDb = 8.0f;
        dsp.process(midTone.data(), boostOut.data(), frames, fx, true, false);
        check(allFinite(boostOut) && rmsOf(boostOut, 1024) > rmsOf(flatOut, 1024) * 1.8f, "3-Band EQ measurably boosts mid band");
    }

    // 4. Robot / Radio modulation
    {
        dsp.reset();
        auto sig = makeSineMono(300.0f, sr, frames, 0.3f);
        std::vector<float> dryOut(frames * 2, 0.0f);
        std::vector<float> modOut(frames * 2, 0.0f);
        tonebus::FxParams fx;
        fx.gateEnabled = false; fx.pitchEnabled = false; fx.eqEnabled = false; fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 100.0f;
        dsp.process(sig.data(), dryOut.data(), frames, fx, true, false);
        dsp.reset();
        fx.modEnabled = true; fx.drive = 60.0f; fx.robotCarrierHz = 80.0f; fx.radioBandpass = 70.0f; fx.bitcrush = 40.0f;
        dsp.process(sig.data(), modOut.data(), frames, fx, true, false);
        check(allFinite(modOut) && std::fabs(rmsOf(modOut) - rmsOf(dryOut)) > 0.01f, "Robot/Radio modifies signal with no NaN/Inf");
    }

    // 5. Reverb tail persists after impulse stops
    {
        dsp.reset();
        std::vector<float> imp(12000, 0.0f);
        for (int i = 0; i < 64; ++i) imp[i] = 0.6f;
        std::vector<float> out(12000 * 2, 0.0f);
        tonebus::FxParams fx;
        fx.gateEnabled = false; fx.pitchEnabled = false; fx.eqEnabled = false; fx.modEnabled = false;
        fx.reverbEnabled = true; fx.reverbSize = 85.0f; fx.reverbDamp = 30.0f; fx.reverbMix = 60.0f; fx.voiceVolume = 100.0f;
        dsp.process(imp.data(), out.data(), 12000, fx, true, false);
        check(allFinite(out) && rmsOf(out, 4000) > 0.0005f, "Reverb generates finite decaying tail");
    }

    // 6. Soft Limiter ceiling at -0.5 dBFS (<= 0.945)
    {
        std::vector<float> hot(1024 * 2, 4.5f);
        for (size_t i = 1; i < hot.size(); i += 2) hot[i] = -3.8f;
        tonebus::DspChain::applySoftLimiter(hot.data(), 1024);
        check(allFinite(hot) && peakOf(hot) <= 0.945f, "Soft limiter caps peak cleanly at -0.5 dBFS");
    }
}

void testMixerAndDecoder() {
    const std::string wavPath = "/tmp/tonebus_test_tone.wav";
    writeTestWav(wavPath, 440.0f, 48000, 24000);  // 0.5 s stereo

    const auto res = tonebus::ClipLoader::decodeFileSync("c1", wavPath, 48000);
    check(res.ok && res.clip && res.clip->frameCount == 24000, "miniaudio decodes generated WAV");

    const auto missing = tonebus::ClipLoader::decodeFileSync("c_miss", "/tmp/does_not_exist_tonebus.wav", 48000);
    check(!missing.ok && missing.missing, "Missing audio file handled gracefully");

    tonebus::SoundboardMixer mixer;
    mixer.prepare(48000.0f);

    // Overlap stacks 2 voices
    std::vector<float> mix1(512 * 2, 0.0f);
    std::vector<float> mix2(512 * 2, 0.0f);
    mixer.trigger(0, res.clip.get(), tonebus::ClipPlayMode::Overlap, 0.5f);
    mixer.mixAdd(mix1.data(), 512);
    mixer.reset();
    mixer.trigger(0, res.clip.get(), tonebus::ClipPlayMode::Overlap, 0.5f);
    mixer.trigger(0, res.clip.get(), tonebus::ClipPlayMode::Overlap, 0.5f);
    mixer.mixAdd(mix2.data(), 512);
    check(mixer.activeVoiceCount() == 2 && rmsOf(mix2) > rmsOf(mix1) * 1.8f, "Mixer Overlap stacks voices");

    // Toggle stops active voice after fade-out
    mixer.reset();
    mixer.trigger(1, res.clip.get(), tonebus::ClipPlayMode::Toggle, 0.8f);
    mixer.trigger(1, res.clip.get(), tonebus::ClipPlayMode::Toggle, 0.8f);
    std::vector<float> fadeBuf(1024 * 2, 0.0f);
    mixer.mixAdd(fadeBuf.data(), 1024);
    check(!mixer.isClipPlaying(1), "Mixer Toggle cleanly fades out & stops");

    // Restart keeps 1 active non-fading voice + StopAll fades cleanly to zero
    mixer.reset();
    mixer.trigger(2, res.clip.get(), tonebus::ClipPlayMode::Restart, 0.8f);
    mixer.trigger(2, res.clip.get(), tonebus::ClipPlayMode::Restart, 0.8f);
    mixer.stopAll();
    std::vector<float> stopBuf(1024 * 2, 0.0f);
    mixer.mixAdd(stopBuf.data(), 1024);
    check(allFinite(stopBuf) && mixer.activeVoiceCount() == 0, "Mixer StopAll fades to zero cleanly");

    std::error_code ec;
    std::filesystem::remove(wavPath, ec);
}

void testConfigStoreRoundTrip() {
    const std::string dir = "/tmp/tonebus_cfg_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    {
        tonebus::ConfigStore store(dir);
        tonebus::UiSnapshot s;
        s.driver.inputDevices = {"Mic A", "Mic B"};
        s.driver.monitorDevices = {"Phones A"};
        s.driver.fallbackDevices = {"Out A"};
        store.loadAll(s);
        check(s.voices.size() == 16, "ConfigStore seeds 16 factory presets on first launch");
        check(s.boards.size() == 2, "ConfigStore seeds default soundboards");

        s.selectedVoiceId = "robot";
        s.driver.sampleRateHz = 44100;
        s.driver.bufferSizeSamples = 256;
        s.hearMyself = true;
        s.monitorVolume = 61.5f;
        s.voices[0].fx.eqMidDb = 4.25f;
        s.clips.push_back(tonebus::SoundClip{
            "clip_t1", s.boards[0].id, "Airhorn Test", "/tmp/test.wav",
            tonebus::ClipIcon::Horn, tonebus::AccentTint::Cyan, tonebus::ClipPlayMode::Toggle, 77.0f, 3.1f, "Ctrl+Shift+8"
        });
        check(store.saveAll(s), "ConfigStore atomic saveAll succeeds");
    }

    {
        tonebus::ConfigStore store(dir);
        tonebus::UiSnapshot s2;
        s2.driver.inputDevices = {"Mic A", "Mic B"};
        s2.driver.monitorDevices = {"Phones A"};
        s2.driver.fallbackDevices = {"Out A"};
        store.loadAll(s2);
        check(s2.selectedVoiceId == "robot", "ConfigStore reloads selectedVoiceId");
        check(s2.driver.sampleRateHz == 44100 && s2.driver.bufferSizeSamples == 256, "ConfigStore reloads clock & buffer");
        check(s2.hearMyself && std::fabs(s2.monitorVolume - 61.5f) < 0.01f, "ConfigStore reloads toggles & monitor vol");
        check(s2.clips.size() == 1 && s2.clips[0].hotkey == "Ctrl+Shift+8", "ConfigStore reloads soundboard clips & hotkeys");
    }

    std::filesystem::remove_all(dir, ec);
}

bool hasValidFontMagic(const unsigned char* data, size_t size) {
    if (!data || size < 4) return false;
    const uint32_t tag = (static_cast<uint32_t>(data[0]) << 24) |
                         (static_cast<uint32_t>(data[1]) << 16) |
                         (static_cast<uint32_t>(data[2]) << 8)  |
                         static_cast<uint32_t>(data[3]);
    return (tag == 0x00010000u || tag == 0x4F54544Fu /*OTTO*/ || tag == 0x74727565u /*true*/);
}

void testEmbeddedFonts() {
    check(tonebus::fonts_data::kInterRegularTtfSize > 100000 &&
              hasValidFontMagic(tonebus::fonts_data::kInterRegularTtf, tonebus::fonts_data::kInterRegularTtfSize),
          "Embedded Inter-Regular TTF present & valid header");
    check(tonebus::fonts_data::kInterMediumTtfSize > 100000 &&
              hasValidFontMagic(tonebus::fonts_data::kInterMediumTtf, tonebus::fonts_data::kInterMediumTtfSize),
          "Embedded Inter-Medium TTF present & valid header");
    check(tonebus::fonts_data::kJetBrainsMonoRegularTtfSize > 50000 &&
              hasValidFontMagic(tonebus::fonts_data::kJetBrainsMonoRegularTtf, tonebus::fonts_data::kJetBrainsMonoRegularTtfSize),
          "Embedded JetBrainsMono-Regular TTF present & valid header");
}

void testDriverEndpointClassification() {
    using tonebus::driver_mgr::EndpointKind;
    check(tonebus::driver_mgr::classifyEndpointName("Microphone (Tonebus - Voice Changer)") == EndpointKind::TonebusVirtual,
          "Classifies Tonebus capture endpoint");
    check(tonebus::driver_mgr::classifyEndpointName("Speakers (Tonebus Virtual Out)") == EndpointKind::TonebusVirtual,
          "Classifies Tonebus render endpoint");
    check(tonebus::driver_mgr::classifyEndpointName("Virtual Audio Driver by VirtualDrivers") == EndpointKind::OpenVirtualDriver,
          "Classifies MIT Virtual Audio Driver");
    check(tonebus::driver_mgr::classifyEndpointName("CABLE Input (VB-Audio Virtual Cable)") == EndpointKind::VbCable,
          "Classifies VB-Cable Input");
    check(tonebus::driver_mgr::classifyEndpointName("Realtek High Definition Audio") == EndpointKind::Standard,
          "Classifies standard audio device");

    // Priority check: Tonebus > OpenVirtualDriver > VbCable
    const auto m1 = tonebus::driver_mgr::detectVirtualCable(
        {"Realtek Speakers", "CABLE Input (VB-Audio Virtual Cable)", "Speakers (Tonebus Virtual Out)"},
        {"USB Mic", "Microphone (Tonebus - Voice Changer)"});
    check(m1.kind == EndpointKind::TonebusVirtual && m1.playbackIdx == 2 && m1.captureIdx == 1,
          "detectVirtualCable prefers TonebusVirtual pair");

    const auto m2 = tonebus::driver_mgr::detectVirtualCable(
        {"Realtek Speakers", "CABLE Input (VB-Audio Virtual Cable)", "Virtual Audio Driver"},
        {"USB Mic", "Virtual Mic Driver"});
    check(m2.kind == EndpointKind::OpenVirtualDriver && m2.playbackIdx == 2 && m2.captureIdx == 1,
          "detectVirtualCable falls back to OpenVirtualDriver before VB-Cable");

    const auto m3 = tonebus::driver_mgr::detectVirtualCable(
        {"Realtek Speakers", "CABLE Input (VB-Audio Virtual Cable)"},
        {"USB Mic", "CABLE Output (VB-Audio Virtual Cable)"});
    check(m3.kind == EndpointKind::VbCable && m3.playbackIdx == 1 && m3.captureIdx == 1,
          "detectVirtualCable recognizes VB-Cable");
}

void testPurgeSafetyValidator() {
    using namespace tonebus::purge_safety;
    check(isSafeAppDataPurgePath("C:\\Users\\Alice\\AppData\\Roaming\\tonebus"),
          "Accepts valid %APPDATA%\\tonebus path");
    check(isSafeAppDataPurgePath("C:/Users/Alice/AppData/Roaming/tonebus/"),
          "Accepts normalized forward-slash %APPDATA%\\tonebus path");
    check(!isSafeAppDataPurgePath("C:\\"), "Rejects drive root C:\\");
    check(!isSafeAppDataPurgePath("C:\\tonebus"), "Rejects shallow C:\\tonebus");
    check(!isSafeAppDataPurgePath("C:\\Users\\Alice\\Desktop"), "Rejects Desktop folder");
    check(!isSafeAppDataPurgePath("C:\\Users\\Alice\\Downloads"), "Rejects Downloads folder");
    check(!isSafeAppDataPurgePath("C:\\Windows\\System32\\tonebus"), "Rejects Windows directory");
    check(!isSafeAppDataPurgePath("C:\\Users\\Alice\\AppData\\Roaming\\..\\tonebus"), "Rejects path traversal ..");
    check(!isSafeAppDataPurgePath("C:\\Users\\Alice\\Desktop\\tonebus"), "Rejects bare Desktop\\tonebus");

    check(isAllowlistedAppBinary("tonebus.exe"), "Allowlists tonebus.exe");
    check(isAllowlistedAppBinary("driver\\TonebusAudio.inf"), "Allowlists driver\\TonebusAudio.inf");
    check(isAllowlistedAppBinary("driver/TonebusAudio.sys"), "Allowlists driver/TonebusAudio.sys");
    check(isAllowlistedAppBinary("driver\\TonebusAudio.cat"), "Allowlists driver\\TonebusAudio.cat");
    check(isAllowlistedAppBinary("driver\\TonebusAudioTest.cer"), "Allowlists driver\\TonebusAudioTest.cer");
    check(!isAllowlistedAppBinary("notes.txt"), "Rejects non-allowlisted notes.txt");
    check(!isAllowlistedAppBinary("../tonebus.exe"), "Rejects parent traversal ../tonebus.exe");
    check(!isAllowlistedAppBinary("sub\\tonebus.exe"), "Rejects unexpected subfolder binary");
}

void testAudioRoutingAndBypass() {
    using namespace tonebus::routing;
    constexpr size_t N = 256;
    std::vector<float> voice(N * 2, 0.5f);
    std::vector<float> clips(N * 2, 0.2f);
    std::vector<float> zeros(N * 2, 0.0f);
    std::vector<float> primary(N * 2, 0.0f);
    std::vector<float> monitor(N * 2, 0.0f);

    // 1. Same device (Headphones == Fallback), Hear Myself OFF -> ZERO mic voice output!
    {
        RouteParams p;
        p.usingSameDeviceForMonitor = true;
        p.separateMonitor = false;
        p.hearGainStart = 0.0f;
        p.hearGainEnd = 0.0f;
        p.monVolStart = 0.8f;
        p.monVolEnd = 0.8f;
        mixVoiceAndClips(voice.data(), zeros.data(), primary.data(), nullptr, N, p);
        check(peakOf(primary) == 0.0f, "Same-device Hear Myself OFF outputs strictly zero voice");

        mixVoiceAndClips(voice.data(), clips.data(), primary.data(), nullptr, N, p);
        check(std::fabs(primary[10] - 0.16f) < 0.001f, "Same-device Hear Myself OFF still plays soundboard clips at monitor volume");
    }

    // 2. Same device (Headphones == Fallback), Hear Myself ON -> voice + clips at monitor volume
    {
        RouteParams p;
        p.usingSameDeviceForMonitor = true;
        p.separateMonitor = false;
        p.hearGainStart = 1.0f;
        p.hearGainEnd = 1.0f;
        p.monVolStart = 0.5f;
        p.monVolEnd = 0.5f;
        mixVoiceAndClips(voice.data(), clips.data(), primary.data(), nullptr, N, p);
        check(std::fabs(primary[10] - 0.35f) < 0.001f, "Same-device Hear Myself ON outputs voice + clips scaled by monitor volume");
    }

    // 3. Separate monitor (Virtual Cable + Headphones), Hear Myself OFF -> Discord gets voice+clips, headphones get clips only
    {
        RouteParams p;
        p.usingSameDeviceForMonitor = false;
        p.separateMonitor = true;
        p.hearGainStart = 0.0f;
        p.hearGainEnd = 0.0f;
        p.monVolStart = 0.75f;
        p.monVolEnd = 0.75f;
        mixVoiceAndClips(voice.data(), clips.data(), primary.data(), monitor.data(), N, p);
        check(std::fabs(primary[10] - 0.70f) < 0.001f, "Separate-monitor Hear Myself OFF keeps full voice+clips on virtual cable");
        check(std::fabs(monitor[10] - 0.15f) < 0.001f, "Separate-monitor Hear Myself OFF silences voice on headphones while keeping clips");
    }

    // 4. Separate monitor, Hear Myself ON -> both virtual cable and headphones get voice+clips
    {
        RouteParams p;
        p.usingSameDeviceForMonitor = false;
        p.separateMonitor = true;
        p.hearGainStart = 1.0f;
        p.hearGainEnd = 1.0f;
        p.monVolStart = 0.5f;
        p.monVolEnd = 0.5f;
        mixVoiceAndClips(voice.data(), clips.data(), primary.data(), monitor.data(), N, p);
        check(std::fabs(primary[10] - 0.70f) < 0.001f, "Separate-monitor Hear Myself ON keeps full voice+clips on virtual cable");
        check(std::fabs(monitor[10] - 0.35f) < 0.001f, "Separate-monitor Hear Myself ON mirrors voice+clips to headphones");
    }

    // 5. DspChain bypass passes dry mic at unity 1.0x even if preset voiceVolume is 50%
    {
        tonebus::DspChain dsp;
        dsp.prepare(48000.0f, 512);
        auto drySig = makeSineMono(440.0f, 48000.0f, 4096, 0.4f);
        std::vector<float> out(4096 * 2, 0.0f);
        tonebus::FxParams fx;
        fx.gateEnabled = false;
        fx.voiceVolume = 50.0f;
        dsp.process(drySig.data(), out.data(), 4096, fx, false /*voiceChangerEnabled*/, false /*micMuted*/);
        const float expectedRms = 0.4f / std::sqrt(2.0f);
        const float actualRms = rmsOf(out, 2048);
        check(std::fabs(actualRms - expectedRms) < 0.02f, "DspChain bypass outputs unity-gain dry mic regardless of preset Voice Volume");
    }
}

}  // namespace

int main() {
    testSpscAndRing();
    testDspModules();
    testMixerAndDecoder();
    testConfigStoreRoundTrip();
    testEmbeddedFonts();
    testDriverEndpointClassification();
    testPurgeSafetyValidator();
    testAudioRoutingAndBypass();
    if (g_failed == 0) {
        std::cout << "\nALL TESTS PASSED\n";
        return 0;
    }
    std::cout << "\nFAILED: " << g_failed << " test(s)\n";
    return 1;
}
