#include "perf_bench.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../core/factory_presets.h"
#include "clip_loader.h"
#include "dsp_chain.h"
#include "soundboard_mixer.h"

#include <miniaudio.h>

#ifdef _WIN32
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace tonebus {

namespace {

constexpr double kPi = 3.14159265358979323846;

double currentRssMb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    return 0.0;
#else
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            double kb = 0.0;
            std::sscanf(line.c_str(), "VmRSS: %lf", &kb);
            return kb / 1024.0;
        }
    }
    return 0.0;
#endif
}

double peakRssMb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return static_cast<double>(pmc.PeakWorkingSetSize) / (1024.0 * 1024.0);
    }
    return currentRssMb();
#else
    struct rusage ru{};
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        return static_cast<double>(ru.ru_maxrss) / 1024.0;  // KB -> MB on Linux
    }
    return currentRssMb();
#endif
}

std::vector<uint8_t> generateStereoWavBytes(float freqHz, uint32_t sampleRate, uint32_t frames) {
    const uint16_t ch = 2;
    const uint16_t bps = 16;
    const uint32_t blockAlign = ch * (bps / 8);
    const uint32_t byteRate = sampleRate * blockAlign;
    const uint32_t dataBytes = frames * blockAlign;
    const uint32_t riffSize = 36 + dataBytes;

    std::vector<uint8_t> buf(44 + dataBytes);
    auto wr32 = [&](size_t off, uint32_t v) {
        buf[off + 0] = static_cast<uint8_t>(v & 0xFF);
        buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
        buf[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
        buf[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
    };
    auto wr16 = [&](size_t off, uint16_t v) {
        buf[off + 0] = static_cast<uint8_t>(v & 0xFF);
        buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    };

    buf[0] = 'R'; buf[1] = 'I'; buf[2] = 'F'; buf[3] = 'F';
    wr32(4, riffSize);
    buf[8] = 'W'; buf[9] = 'A'; buf[10] = 'V'; buf[11] = 'E';
    buf[12] = 'f'; buf[13] = 'm'; buf[14] = 't'; buf[15] = ' ';
    wr32(16, 16);
    wr16(20, 1);
    wr16(22, ch);
    wr32(24, sampleRate);
    wr32(28, byteRate);
    wr16(32, blockAlign);
    wr16(34, bps);
    buf[36] = 'd'; buf[37] = 'a'; buf[38] = 't'; buf[39] = 'a';
    wr32(40, dataBytes);

    int16_t* pcm = reinterpret_cast<int16_t*>(buf.data() + 44);
    for (uint32_t i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float env = 0.6f + 0.4f * std::sin(2.0f * static_cast<float>(kPi) * 2.0f * t);
        const float s = std::sin(2.0f * static_cast<float>(kPi) * freqHz * t) * 0.35f * env;
        const int16_t q = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 32767.0f);
        pcm[i * 2 + 0] = q;
        pcm[i * 2 + 1] = static_cast<int16_t>(q * 0.9f);
    }
    return buf;
}

std::shared_ptr<DecodedClip> decodeClipFromMemory(const std::string& id, const std::vector<uint8_t>& wav, uint32_t targetSr) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, targetSr);
    ma_decoder dec{};
    if (ma_decoder_init_memory(wav.data(), wav.size(), &cfg, &dec) != MA_SUCCESS) {
        return nullptr;
    }

    auto clip = std::make_shared<DecodedClip>();
    clip->clipId = id;
    clip->sampleRate = targetSr;

    ma_uint64 totalFrames = 0;
    ma_decoder_get_length_in_pcm_frames(&dec, &totalFrames);
    if (totalFrames > 0) clip->pcmStereo.reserve(static_cast<size_t>(totalFrames) * 2);

    float chunk[2048 * 2];
    ma_uint64 readFrames = 0;
    while (ma_decoder_read_pcm_frames(&dec, chunk, 2048, &readFrames) == MA_SUCCESS && readFrames > 0) {
        clip->pcmStereo.insert(clip->pcmStereo.end(), chunk, chunk + readFrames * 2);
    }
    ma_decoder_uninit(&dec);

    clip->frameCount = static_cast<uint32_t>(clip->pcmStereo.size() / 2);
    clip->durationSec = static_cast<float>(clip->frameCount) / static_cast<float>(targetSr);
    return clip;
}

FxParams makeRadioCopParams() {
    FxParams fx;
    fx.gateEnabled = true;
    fx.gateThresholdDb = -42.0f;
    fx.gateReleaseMs = 70.0f;
    fx.gateReductionDb = -28.0f;
    fx.pitchEnabled = true;
    fx.pitchSemitones = -1.5f;
    fx.formantShift = -14.0f;
    fx.pitchMix = 92.0f;
    fx.eqEnabled = true;
    fx.eqLowDb = -6.0f;
    fx.eqMidDb = 7.5f;
    fx.eqHighDb = -4.0f;
    fx.modEnabled = true;
    fx.drive = 46.0f;
    fx.robotCarrierHz = 85.0f;
    fx.radioBandpass = 72.0f;
    fx.bitcrush = 18.0f;
    fx.reverbEnabled = true;
    fx.reverbSize = 22.0f;
    fx.reverbDamp = 65.0f;
    fx.reverbMix = 14.0f;
    fx.masterDryWet = 96.0f;
    fx.voiceVolume = 86.0f;
    return fx;
}

}  // namespace

BenchReport runPerformanceBenchmarkData() {
    BenchReport report;
    report.sampleRateHz = 48000;
    report.durationSecPerRun = 10;
    report.hardwareThreads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    report.baselineRssMb = currentRssMb();

    // Load 16 factory presets + 8 x 3-second stereo 48 kHz clips decoded via miniaudio.
    const auto presets = factory::createFactoryVoices();
    std::vector<std::shared_ptr<DecodedClip>> clips;
    clips.reserve(8);
    for (int i = 0; i < 8; ++i) {
        const auto wav = generateStereoWavBytes(220.0f + static_cast<float>(i) * 55.0f, 48000, 48000 * 3);
        if (auto c = decodeClipFromMemory("bench_" + std::to_string(i), wav, 48000)) {
            clips.push_back(std::move(c));
        }
    }
    report.loadedRssMb = currentRssMb();

    DspChain dsp;
    dsp.prepare(48000.0f, 1024);
    SoundboardMixer mixer;
    mixer.prepare(48000.0f);

    const FxParams fxRadio = presets.size() > 1 ? presets[1].fx : makeRadioCopParams();
    FxParams fxFull = makeRadioCopParams();
    (void)fxRadio;

    // Pre-generate 1 second of realistic voice-like harmonic signal.
    std::vector<float> micLoop(48000, 0.0f);
    for (int i = 0; i < 48000; ++i) {
        const float t = static_cast<float>(i) / 48000.0f;
        const float env = 0.4f + 0.6f * std::max(0.0f, std::sin(2.0f * static_cast<float>(kPi) * 3.0f * t));
        micLoop[i] = env * (0.20f * std::sin(2.0f * static_cast<float>(kPi) * 180.0f * t) +
                            0.12f * std::sin(2.0f * static_cast<float>(kPi) * 360.0f * t) +
                            0.06f * std::sin(2.0f * static_cast<float>(kPi) * 1120.0f * t));
    }

    auto runOne = [&](const char* label, int blockSize, int mode) {
        const int totalFrames = report.sampleRateHz * report.durationSecPerRun;
        const int numBlocks = totalFrames / blockSize;
        const double budgetUs = (static_cast<double>(blockSize) / static_cast<double>(report.sampleRateHz)) * 1e6;

        std::vector<float> outBuf(static_cast<size_t>(blockSize) * 2, 0.0f);
        std::vector<float> inBuf(static_cast<size_t>(blockSize), 0.0f);
        std::vector<double> timesUs;
        timesUs.reserve(static_cast<size_t>(numBlocks));

        dsp.reset();
        mixer.reset();

        // Warm-up 16 blocks so FFT scratch & CPU caches settle before timing.
        for (int w = 0; w < 16; ++w) {
            std::copy_n(micLoop.data() + ((w * blockSize) % 48000),
                        std::min(blockSize, 48000 - ((w * blockSize) % 48000)),
                        inBuf.data());
            dsp.process(inBuf.data(), outBuf.data(), blockSize, fxFull, mode != 0, false);
        }

        if (mode == 2 && clips.size() >= 4) {
            for (int k = 0; k < 4; ++k) {
                mixer.trigger(k, clips[k].get(), ClipPlayMode::Restart, 0.45f);
            }
        }

        int underruns = 0;
        bool finiteOk = true;
        int micPos = 0;

        for (int b = 0; b < numBlocks; ++b) {
            for (int i = 0; i < blockSize; ++i) {
                inBuf[i] = micLoop[micPos++];
                if (micPos >= 48000) micPos = 0;
            }

            if (mode == 2 && clips.size() >= 4 && (b % ((48000 * 2) / blockSize)) == 0 && b > 0) {
                for (int k = 0; k < 4; ++k) {
                    mixer.trigger(k, clips[(k + (b / 100)) % clips.size()].get(), ClipPlayMode::Restart, 0.45f);
                }
            }

            const auto t0 = std::chrono::steady_clock::now();
            if (mode == 0) {
                dsp.process(inBuf.data(), outBuf.data(), blockSize, fxFull, false, false);
            } else {
                dsp.process(inBuf.data(), outBuf.data(), blockSize, fxFull, true, false);
                if (mode == 2) {
                    mixer.mixAdd(outBuf.data(), blockSize);
                }
            }
            DspChain::applySoftLimiter(outBuf.data(), blockSize);
            const auto t1 = std::chrono::steady_clock::now();

            const double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
            timesUs.push_back(us);
            if (us > budgetUs) underruns++;

            for (float s : outBuf) {
                if (!std::isfinite(s)) {
                    finiteOk = false;
                    break;
                }
            }
        }

        std::sort(timesUs.begin(), timesUs.end());
        double sum = 0.0;
        for (double u : timesUs) sum += u;
        const double avgUs = sum / static_cast<double>(timesUs.size());
        const size_t p99Idx = std::min(timesUs.size() - 1, static_cast<size_t>(std::floor(timesUs.size() * 0.99)));
        const double p99Us = timesUs[p99Idx];
        const double maxUs = timesUs.back();

        BenchRow row;
        row.scenario = label;
        row.blockSize = blockSize;
        row.budgetUs = budgetUs;
        row.avgUs = avgUs;
        row.p99Us = p99Us;
        row.maxUs = maxUs;
        row.singleCoreCpuPct = (avgUs / budgetUs) * 100.0;
        row.totalSystemCpuPct = row.singleCoreCpuPct / static_cast<double>(report.hardwareThreads);
        row.underruns = underruns;
        row.allFinite = finiteOk;
        report.rows.push_back(row);
        if (!finiteOk) report.ok = false;
    };

    for (int blockSize : {128, 256}) {
        runOne("Bypass / Idle Pass-Through", blockSize, 0);
        runOne("Full FX (Radio Cop)", blockSize, 1);
        runOne("Heavy (FX + 4 Clips)", blockSize, 2);
    }

    report.steadyRssMb = currentRssMb();
    report.peakRssMb = peakRssMb();
    return report;
}

std::string formatBenchmarkReport(const BenchReport& r) {
    std::ostringstream oss;
    oss << std::fixed;
    oss << "tonebus Performance & Resource Benchmark\n";
    oss << "========================================\n";
    oss << "Sample Rate: " << r.sampleRateHz << " Hz | Simulated Duration: " << r.durationSecPerRun
        << " s per case | Logical Cores: " << r.hardwareThreads << "\n";
    oss << "Memory (RSS): baseline=" << std::setprecision(2) << r.baselineRssMb
        << " MB | loaded(16 presets+8x3s clips)=" << r.loadedRssMb
        << " MB | post-10s-steady=" << r.steadyRssMb
        << " MB | peak=" << r.peakRssMb
        << " MB (delta=" << (r.steadyRssMb - r.loadedRssMb) << " MB)\n\n";

    oss << "| Scenario                     | Block | Budget (us) | Avg (us) | p99 (us) | Max (us) | 1-Core CPU % | Est Sys CPU % | Underruns |\n";
    oss << "|------------------------------|------:|------------:|---------:|---------:|---------:|-------------:|--------------:|----------:|\n";
    for (const auto& row : r.rows) {
        oss << "| " << std::left << std::setw(28) << row.scenario << std::right
            << " | " << std::setw(5) << row.blockSize
            << " | " << std::setw(11) << std::setprecision(1) << row.budgetUs
            << " | " << std::setw(8) << std::setprecision(1) << row.avgUs
            << " | " << std::setw(8) << std::setprecision(1) << row.p99Us
            << " | " << std::setw(8) << std::setprecision(1) << row.maxUs
            << " | " << std::setw(11) << std::setprecision(2) << row.singleCoreCpuPct << "%"
            << " | " << std::setw(12) << std::setprecision(2) << row.totalSystemCpuPct << "%"
            << " | " << std::setw(9) << row.underruns
            << " |\n";
    }
    oss << "\nStatus: " << (r.ok ? "OK (all outputs finite)" : "FAIL (non-finite output detected)") << "\n";
    return oss.str();
}

std::string runPerformanceBenchmark() {
    return formatBenchmarkReport(runPerformanceBenchmarkData());
}

}  // namespace tonebus
