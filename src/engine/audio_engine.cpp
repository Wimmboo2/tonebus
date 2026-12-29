#include "audio_engine.h"
#include "../core/audio_routing.h"
#include "../platform/driver_mgr.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

#include <miniaudio.h>

namespace tonebus {

namespace {

std::string toLowerCopy(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return s;
}

float clamp01(float v) noexcept {
    return std::max(0.0f, std::min(1.0f, v));
}

std::string clipTitleFromPath(const std::string& path) {
    std::error_code ec;
    const std::filesystem::path p(path);
    std::string stem = p.stem().string();
    if (stem.empty()) return "Imported Clip";
    for (char& ch : stem) {
        if (ch == '_' || ch == '-') ch = ' ';
    }
    if (stem.size() > 22) stem.resize(22);
    return stem;
}

constexpr float kTwoPi = 6.2831853f;

}  // namespace

struct RealAudioEngine::MaImpl {
    ma_context context{};
    bool contextReady = false;

    ma_device duplexDev{};
    bool duplexOpen = false;

    ma_device captureDev{};
    bool captureOpen = false;

    ma_device playbackDev{};
    bool playbackOpen = false;

    ma_device monitorDev{};
    bool monitorOpen = false;

    // Used when capture and playback run as two separate devices (non-duplex fallback).
    AudioRingBuffer<16384> micBridge;

    static void duplexCallback(ma_device* dev, void* out, const void* in, ma_uint32 frameCount) {
        auto* self = static_cast<RealAudioEngine*>(dev->pUserData);
        if (!self) return;
        self->onPrimaryAudio(static_cast<float*>(out),
                             static_cast<const float*>(in),
                             frameCount,
                             dev->capture.channels);
    }

    static void captureOnlyCallback(ma_device* dev, void*, const void* in, ma_uint32 frameCount) {
        auto* self = static_cast<RealAudioEngine*>(dev->pUserData);
        if (!self || !in) return;
        const float* fIn = static_cast<const float*>(in);
        const uint32_t ch = std::max<uint32_t>(1, dev->capture.channels);
        float tmp[512 * 2];
        ma_uint32 offset = 0;
        while (offset < frameCount) {
            const ma_uint32 chunk = std::min<ma_uint32>(512, frameCount - offset);
            for (ma_uint32 i = 0; i < chunk; ++i) {
                float s = 0.0f;
                for (uint32_t c = 0; c < ch; ++c) s += fIn[(offset + i) * ch + c];
                s /= static_cast<float>(ch);
                tmp[i * 2] = s;
                tmp[i * 2 + 1] = s;
            }
            self->ma_->micBridge.writeStereo(tmp, chunk);
            offset += chunk;
        }
    }

    static void playbackOnlyCallback(ma_device* dev, void* out, const void*, ma_uint32 frameCount) {
        auto* self = static_cast<RealAudioEngine*>(dev->pUserData);
        if (!self || !out) return;
        float stereoTmp[512 * 2];
        float monoTmp[512];
        float* fOut = static_cast<float*>(out);
        ma_uint32 offset = 0;
        while (offset < frameCount) {
            const ma_uint32 chunk = std::min<ma_uint32>(512, frameCount - offset);
            self->ma_->micBridge.readStereoDriftSafe(stereoTmp, chunk, 512);
            for (ma_uint32 i = 0; i < chunk; ++i) monoTmp[i] = stereoTmp[i * 2];
            self->onPrimaryAudio(fOut + offset * 2, monoTmp, chunk, 1);
            offset += chunk;
        }
    }

    static void monitorCallback(ma_device* dev, void* out, const void*, ma_uint32 frameCount) {
        auto* self = static_cast<RealAudioEngine*>(dev->pUserData);
        if (!self || !out) return;
        self->onMonitorAudio(static_cast<float*>(out), frameCount);
    }

    static void notificationCallback(const ma_device_notification* n) {
        if (!n || !n->pDevice || !n->pDevice->pUserData) return;
        if (n->type == ma_device_notification_type_stopped ||
            n->type == ma_device_notification_type_rerouted) {
            auto* self = static_cast<RealAudioEngine*>(n->pDevice->pUserData);
            if (n->type == ma_device_notification_type_stopped) {
                self->atomStreamError_.store(1, std::memory_order_relaxed);
            }
        }
    }
};

RealAudioEngine::RealAudioEngine(std::string explicitConfigDir,
                                 DriverActionCallback driverActionCb,
                                 StartupCallback startupCb)
    : ma_(std::make_unique<MaImpl>()),
      store_(std::move(explicitConfigDir)),
      driverActionCb_(std::move(driverActionCb)),
      startupCb_(std::move(startupCb)) {
    state_.activeNav = NavSection::Voicebox;

    initAudioContext();
    enumerateDevices(true);
    store_.loadAll(state_);
    recomputeConflicts();
    syncHotkeyStrings();
    updateLatencyEstimate();

    if (!state_.driver.inputDevices.empty()) {
        state_.driver.selectedInputIdx = std::clamp(state_.driver.selectedInputIdx, 0,
                                                    static_cast<int>(state_.driver.inputDevices.size()) - 1);
    }
    if (!state_.driver.monitorDevices.empty()) {
        state_.driver.selectedMonitorIdx = std::clamp(state_.driver.selectedMonitorIdx, 0,
                                                      static_cast<int>(state_.driver.monitorDevices.size()) - 1);
    }
    if (!state_.driver.fallbackDevices.empty()) {
        state_.driver.selectedFallbackIdx = std::clamp(state_.driver.selectedFallbackIdx, 0,
                                                       static_cast<int>(state_.driver.fallbackDevices.size()) - 1);
    }

    // Pre-select first clip on active board if needed.
    if (state_.selectedClipId.empty()) {
        for (const auto& c : state_.clips) {
            if (c.boardId == state_.activeBoardId) {
                state_.selectedClipId = c.id;
                break;
            }
        }
    }

    rtMonoIn_.assign(4096, 0.0f);
    rtVoiceBuf_.assign(4096 * 2, 0.0f);
    rtClipBuf_.assign(4096 * 2, 0.0f);
    rtMonBuf_.assign(4096 * 2, 0.0f);

    queueAllClipsForDecode();
    restartStreams();

    if (startupCb_) {
        startupCb_(state_.driver.autoStartWithOs);
    }
}

RealAudioEngine::~RealAudioEngine() {
    shutdownForExit(false);
}

void RealAudioEngine::shutdownForExit(bool skipSave) {
    if (!skipSave) {
        flushDirtySaves();
    }
    stopStreams();
    shutdownAudioContext();
}

void RealAudioEngine::initAudioContext() {
    ma_context_config ctxCfg = ma_context_config_init();
#ifdef _WIN32
    ma_backend backends[] = {ma_backend_wasapi};
    const ma_result r = ma_context_init(backends, 1, &ctxCfg, &ma_->context);
#else
    const ma_result r = ma_context_init(nullptr, 0, &ctxCfg, &ma_->context);
#endif
    ma_->contextReady = (r == MA_SUCCESS);
    if (!ma_->contextReady) {
        state_.driver.audioError = true;
        state_.driver.errorMessage = "Audio backend unavailable";
    }
}

void RealAudioEngine::shutdownAudioContext() {
    if (ma_->contextReady) {
        ma_context_uninit(&ma_->context);
        ma_->contextReady = false;
    }
}

void RealAudioEngine::enumerateDevices(bool applyDefaults) {
    captureDevs_.clear();
    playbackDevs_.clear();
    state_.driver.inputDevices.clear();
    state_.driver.monitorDevices.clear();
    state_.driver.fallbackDevices.clear();

    if (ma_->contextReady) {
        ma_device_info* pPlay = nullptr;
        ma_uint32 playCount = 0;
        ma_device_info* pCap = nullptr;
        ma_uint32 capCount = 0;

        if (ma_context_get_devices(&ma_->context, &pPlay, &playCount, &pCap, &capCount) == MA_SUCCESS) {
            for (ma_uint32 i = 0; i < capCount; ++i) {
                DeviceEntry e;
                e.name = pCap[i].name;
                const auto kind = driver_mgr::classifyEndpointName(e.name);
                e.isVirtualTonebus = (kind == driver_mgr::EndpointKind::TonebusVirtual);
                e.isVbCable = (kind == driver_mgr::EndpointKind::VbCable);
                e.isDefault = (pCap[i].isDefault != 0);
                std::memcpy(e.rawId, &pCap[i].id, std::min(sizeof(e.rawId), sizeof(pCap[i].id)));
                captureDevs_.push_back(e);
                state_.driver.inputDevices.push_back(e.name);
            }
            for (ma_uint32 i = 0; i < playCount; ++i) {
                DeviceEntry e;
                e.name = pPlay[i].name;
                const auto kind = driver_mgr::classifyEndpointName(e.name);
                e.isVirtualTonebus = (kind == driver_mgr::EndpointKind::TonebusVirtual);
                e.isVbCable = (kind == driver_mgr::EndpointKind::VbCable);
                e.isDefault = (pPlay[i].isDefault != 0);
                std::memcpy(e.rawId, &pPlay[i].id, std::min(sizeof(e.rawId), sizeof(pPlay[i].id)));
                playbackDevs_.push_back(e);
                state_.driver.monitorDevices.push_back(e.name);
                state_.driver.fallbackDevices.push_back(e.name);
            }
        }
    }

    const auto match = driver_mgr::detectVirtualCable(state_.driver.fallbackDevices, state_.driver.inputDevices);

    if (applyDefaults) {
        // Pick Windows default non-Tonebus capture device to avoid accidental feedback loops.
        int defCap = -1;
        for (size_t i = 0; i < captureDevs_.size(); ++i) {
            if (captureDevs_[i].isDefault && !captureDevs_[i].isVirtualTonebus) { defCap = static_cast<int>(i); break; }
        }
        if (defCap < 0) {
            for (size_t i = 0; i < captureDevs_.size(); ++i) {
                if (!captureDevs_[i].isVirtualTonebus) { defCap = static_cast<int>(i); break; }
            }
        }
        state_.driver.selectedInputIdx = std::max(0, defCap);

        // Pick Windows default non-virtual playback device for Monitor Output.
        int defMon = -1;
        for (size_t i = 0; i < playbackDevs_.size(); ++i) {
            if (playbackDevs_[i].isDefault && !playbackDevs_[i].isVirtualTonebus && !playbackDevs_[i].isVbCable) {
                defMon = static_cast<int>(i);
                break;
            }
        }
        if (defMon < 0) {
            for (size_t i = 0; i < playbackDevs_.size(); ++i) {
                if (playbackDevs_[i].isDefault) { defMon = static_cast<int>(i); break; }
            }
        }
        state_.driver.selectedMonitorIdx = std::max(0, defMon);

        // Default Fallback Output to detected virtual cable if present, else same as Monitor Output.
        state_.driver.selectedFallbackIdx = (match.playbackIdx >= 0) ? match.playbackIdx : state_.driver.selectedMonitorIdx;
    }

    if (state_.driver.inputDevices.empty()) {
        state_.driver.inputDevices.push_back("No capture device found");
    }
    if (state_.driver.monitorDevices.empty()) {
        state_.driver.monitorDevices.push_back("No playback device found");
        state_.driver.fallbackDevices.push_back("No playback device found");
    }

    if (match.kind == driver_mgr::EndpointKind::TonebusVirtual) {
        state_.driver.state = DriverState::Ready;
        state_.driver.usingFallback = false;
        state_.driver.compatibleCableDetected = false;
        state_.driver.compatibleCableLabel.clear();
        state_.driver.virtualRenderName = !match.renderDeviceName.empty()
            ? match.renderDeviceName
            : "Speakers (Tonebus Virtual Out)";
        state_.driver.virtualCaptureName = !match.captureDeviceName.empty()
            ? match.captureDeviceName
            : "Microphone (Tonebus - Voice Changer)";
        state_.driver.virtualDeviceName = state_.driver.virtualCaptureName;
        state_.driver.statusDetail = "Kernel endpoint active";
        if (match.playbackIdx >= 0) {
            state_.driver.selectedFallbackIdx = match.playbackIdx;
        }
    } else if (match.kind == driver_mgr::EndpointKind::OpenVirtualDriver ||
               match.kind == driver_mgr::EndpointKind::VbCable) {
        state_.driver.state = DriverState::NotInstalled;
        state_.driver.usingFallback = true;
        state_.driver.compatibleCableDetected = true;
        state_.driver.compatibleCableLabel = match.cableLabel;
        if (match.playbackIdx >= 0 && state_.driver.selectedFallbackIdx == 0) {
            state_.driver.selectedFallbackIdx = match.playbackIdx;
        }
        const int fbIdx = std::clamp(state_.driver.selectedFallbackIdx, 0,
                                     static_cast<int>(state_.driver.fallbackDevices.size()) - 1);
        state_.driver.virtualRenderName = !match.renderDeviceName.empty()
            ? match.renderDeviceName
            : state_.driver.fallbackDevices[fbIdx];
        state_.driver.virtualCaptureName = !match.captureDeviceName.empty()
            ? match.captureDeviceName
            : match.cableLabel;
        state_.driver.virtualDeviceName = state_.driver.virtualRenderName;
        state_.driver.statusDetail = "Compatible cable active: " + match.cableLabel;
    } else {
        state_.driver.state = DriverState::NotInstalled;
        state_.driver.usingFallback = true;
        state_.driver.compatibleCableDetected = false;
        state_.driver.compatibleCableLabel.clear();
        const int fbIdx = std::clamp(state_.driver.selectedFallbackIdx, 0,
                                     static_cast<int>(state_.driver.fallbackDevices.size()) - 1);
        state_.driver.virtualRenderName = state_.driver.fallbackDevices[fbIdx];
        state_.driver.virtualCaptureName = "Microphone (Tonebus - Voice Changer)";
        state_.driver.virtualDeviceName = state_.driver.virtualRenderName;
        state_.driver.statusDetail = "Not installed - fallback active";
    }
}

void RealAudioEngine::stopStreams() {
    if (ma_->monitorOpen) {
        ma_device_uninit(&ma_->monitorDev);
        ma_->monitorOpen = false;
    }
    if (ma_->duplexOpen) {
        ma_device_uninit(&ma_->duplexDev);
        ma_->duplexOpen = false;
    }
    if (ma_->captureOpen) {
        ma_device_uninit(&ma_->captureDev);
        ma_->captureOpen = false;
    }
    if (ma_->playbackOpen) {
        ma_device_uninit(&ma_->playbackDev);
        ma_->playbackOpen = false;
    }
}

void RealAudioEngine::restartStreams() {
    stopStreams();
    atomStreamError_.store(0, std::memory_order_relaxed);
    if (!ma_->contextReady) return;

    const ma_uint32 sr = static_cast<ma_uint32>(state_.driver.sampleRateHz);
    const ma_uint32 period = static_cast<ma_uint32>(std::clamp(state_.driver.bufferSizeSamples, 64, 2048));

    dsp_.prepare(static_cast<float>(sr), 4096);
    mixer_.prepare(static_cast<float>(sr));
    monitorRing_.reset();
    ma_->micBridge.reset();

    const int inIdx = std::clamp(state_.driver.selectedInputIdx, 0,
                                 std::max(0, static_cast<int>(captureDevs_.size()) - 1));
    const int outIdx = std::clamp(state_.driver.selectedFallbackIdx, 0,
                                  std::max(0, static_cast<int>(playbackDevs_.size()) - 1));
    const int monIdx = std::clamp(state_.driver.selectedMonitorIdx, 0,
                                  std::max(0, static_cast<int>(playbackDevs_.size()) - 1));

    const bool hasCap = !captureDevs_.empty();
    const bool hasPlay = !playbackDevs_.empty();
    usingSameDeviceForMonitor_ = (hasPlay && outIdx == monIdx);
    separateMonitor_ = (hasPlay && outIdx != monIdx);

    if (hasPlay && state_.driver.usingFallback) {
        state_.driver.virtualDeviceName = playbackDevs_[outIdx].name;
        state_.driver.virtualRenderName = playbackDevs_[outIdx].name;
    }

    // Streams are stopped right now, so initialize RT monitor ramps cleanly without race.
    rtHearMyself_ = state_.hearMyself;
    rtMonitorVol_ = clamp01(state_.monitorVolume / 100.0f);
    rtHearSmooth_ = rtHearMyself_ ? 1.0f : 0.0f;
    rtMonVolSmooth_ = rtMonitorVol_;

    ma_device_id capId{};
    ma_device_id outId{};
    ma_device_id monId{};
    if (hasCap) std::memcpy(&capId, captureDevs_[inIdx].rawId, sizeof(capId));
    if (hasPlay) {
        std::memcpy(&outId, playbackDevs_[outIdx].rawId, sizeof(outId));
        std::memcpy(&monId, playbackDevs_[monIdx].rawId, sizeof(monId));
    }

    // Attempt primary duplex stream first.
    if (hasCap && hasPlay) {
        ma_device_config cfg = ma_device_config_init(ma_device_type_duplex);
        cfg.sampleRate = sr;
        cfg.periodSizeInFrames = period;
        cfg.capture.pDeviceID = &capId;
        cfg.capture.format = ma_format_f32;
        cfg.capture.channels = 1;
        cfg.playback.pDeviceID = &outId;
        cfg.playback.format = ma_format_f32;
        cfg.playback.channels = 2;
        cfg.dataCallback = &MaImpl::duplexCallback;
        cfg.notificationCallback = &MaImpl::notificationCallback;
        cfg.pUserData = this;

        if (ma_device_init(&ma_->context, &cfg, &ma_->duplexDev) == MA_SUCCESS) {
            if (ma_device_start(&ma_->duplexDev) == MA_SUCCESS) {
                ma_->duplexOpen = true;
            } else {
                ma_device_uninit(&ma_->duplexDev);
            }
        }
    }

    // Fallback: separate capture + playback devices if duplex failed.
    if (!ma_->duplexOpen) {
        if (hasCap) {
            ma_device_config cCfg = ma_device_config_init(ma_device_type_capture);
            cCfg.sampleRate = sr;
            cCfg.periodSizeInFrames = period;
            cCfg.capture.pDeviceID = &capId;
            cCfg.capture.format = ma_format_f32;
            cCfg.capture.channels = 1;
            cCfg.dataCallback = &MaImpl::captureOnlyCallback;
            cCfg.pUserData = this;
            if (ma_device_init(&ma_->context, &cCfg, &ma_->captureDev) == MA_SUCCESS &&
                ma_device_start(&ma_->captureDev) == MA_SUCCESS) {
                ma_->captureOpen = true;
            }
        }
        if (hasPlay) {
            ma_device_config pCfg = ma_device_config_init(ma_device_type_playback);
            pCfg.sampleRate = sr;
            pCfg.periodSizeInFrames = period;
            pCfg.playback.pDeviceID = &outId;
            pCfg.playback.format = ma_format_f32;
            pCfg.playback.channels = 2;
            pCfg.dataCallback = &MaImpl::playbackOnlyCallback;
            pCfg.pUserData = this;
            if (ma_device_init(&ma_->context, &pCfg, &ma_->playbackDev) == MA_SUCCESS &&
                ma_device_start(&ma_->playbackDev) == MA_SUCCESS) {
                ma_->playbackOpen = true;
            }
        }
    }

    // Open separate monitor headphones output ONLY when distinct from main output (avoids double playback).
    if (separateMonitor_) {
        ma_device_config mCfg = ma_device_config_init(ma_device_type_playback);
        mCfg.sampleRate = sr;
        mCfg.periodSizeInFrames = period;
        mCfg.playback.pDeviceID = &monId;
        mCfg.playback.format = ma_format_f32;
        mCfg.playback.channels = 2;
        mCfg.dataCallback = &MaImpl::monitorCallback;
        mCfg.pUserData = this;
        if (ma_device_init(&ma_->context, &mCfg, &ma_->monitorDev) == MA_SUCCESS &&
            ma_device_start(&ma_->monitorDev) == MA_SUCCESS) {
            ma_->monitorOpen = true;
        }
    }

    state_.driver.audioError = (!ma_->duplexOpen && !ma_->playbackOpen);
    if (state_.driver.audioError) {
        state_.driver.errorMessage = "Audio device failed to open";
    } else {
        state_.driver.errorMessage.clear();
    }

    pushFxToAudio();
    updateLatencyEstimate();
}

void RealAudioEngine::updateLatencyEstimate() {
    const float sr = static_cast<float>(std::max(8000, state_.driver.sampleRateHz));
    const float ioMs = (static_cast<float>(state_.driver.bufferSizeSamples) / sr) * 1000.0f * 2.0f;
    state_.driver.estimatedLatencyMs = ioMs;
}

void RealAudioEngine::drainAudioCommands() noexcept {
    AudioCmd cmd;
    while (audioCmds_.pop(cmd)) {
        switch (cmd.type) {
            case AudioCmdType::SetFx:
                rtFx_ = cmd.fx;
                break;
            case AudioCmdType::SetVoiceChanger:
                rtVoiceChanger_ = cmd.boolVal;
                break;
            case AudioCmdType::SetMicMuted:
                rtMicMuted_ = cmd.boolVal;
                break;
            case AudioCmdType::SetHearMyself:
                rtHearMyself_ = cmd.boolVal;
                break;
            case AudioCmdType::SetMonitorVolume:
                rtMonitorVol_ = clamp01(cmd.floatVal / 100.0f);
                break;
            case AudioCmdType::TriggerClip:
                mixer_.trigger(cmd.clipSlot, cmd.clipPtr, cmd.mode, cmd.floatVal);
                break;
            case AudioCmdType::StopClip:
                mixer_.stopClip(cmd.clipSlot);
                break;
            case AudioCmdType::StopAll:
                mixer_.stopAll();
                rtToneSamplesLeft_ = 0;
                atomToneActive_.store(0, std::memory_order_relaxed);
                break;
            case AudioCmdType::SetClipGain:
                mixer_.setClipGain(cmd.clipSlot, cmd.floatVal);
                break;
            case AudioCmdType::TriggerTestTone:
                if (rtToneSamplesLeft_ > 0) {
                    rtToneSamplesLeft_ = 0;
                    atomToneActive_.store(0, std::memory_order_relaxed);
                } else {
                    rtTonePhase_ = 0.0f;
                    rtToneTotalSamples_ = std::max(1, static_cast<int>(state_.driver.sampleRateHz * 1.2f));
                    rtToneSamplesLeft_ = rtToneTotalSamples_;
                    atomToneActive_.store(1, std::memory_order_relaxed);
                }
                break;
        }
    }
}

void RealAudioEngine::onPrimaryAudio(float* outStereo,
                                     const float* inMonoOrStereo,
                                     uint32_t frameCount,
                                     uint32_t inChannels) {
    if (!outStereo || frameCount == 0) return;

    drainAudioCommands();

    const uint32_t maxChunk = static_cast<uint32_t>(std::min<size_t>(rtMonoIn_.size(), 2048));
    const float sr = static_cast<float>(std::max(8000, state_.driver.sampleRateHz));
    const float rampDenom = std::max(1.0f, sr * 0.005f);  // 5 ms smooth anti-click ramp
    uint32_t offset = 0;
    float micSumSq = 0.0f;
    float micPeak = 0.0f;
    float outSumSq = 0.0f;
    float outPeak = 0.0f;

    auto addTestTone = [&](float* stereoBuf, uint32_t chunkFrames) {
        if (rtToneSamplesLeft_ <= 0) return;
        const float inc = kTwoPi * 440.0f / sr;
        for (uint32_t i = 0; i < chunkFrames; ++i) {
            if (rtToneSamplesLeft_ <= 0) break;
            const float elapsed = static_cast<float>(rtToneTotalSamples_ - rtToneSamplesLeft_);
            const float envIn = std::min(1.0f, elapsed / (sr * 0.04f));
            const float envOut = std::min(1.0f, static_cast<float>(rtToneSamplesLeft_) / (sr * 0.08f));
            const float tone = std::sin(rtTonePhase_) * 0.22f * envIn * envOut * rtMonVolSmooth_;
            rtTonePhase_ += inc;
            if (rtTonePhase_ >= kTwoPi) rtTonePhase_ -= kTwoPi;
            stereoBuf[i * 2]     += tone;
            stereoBuf[i * 2 + 1] += tone;
            rtToneSamplesLeft_--;
        }
        if (rtToneSamplesLeft_ == 0) atomToneActive_.store(0, std::memory_order_relaxed);
    };

    while (offset < frameCount) {
        const uint32_t chunk = std::min<uint32_t>(maxChunk, frameCount - offset);

        // Downmix input capture to mono float buffer.
        if (inMonoOrStereo && inChannels >= 1) {
            for (uint32_t i = 0; i < chunk; ++i) {
                float s = 0.0f;
                for (uint32_t c = 0; c < inChannels; ++c) {
                    s += inMonoOrStereo[(offset + i) * inChannels + c];
                }
                s /= static_cast<float>(inChannels);
                rtMonoIn_[i] = s;
                const float a = std::fabs(s);
                micSumSq += s * s;
                if (a > micPeak) micPeak = a;
            }
        } else {
            std::memset(rtMonoIn_.data(), 0, chunk * sizeof(float));
        }

        // 5-stage DSP voice chain into dedicated voice stereo buffer.
        dsp_.process(rtMonoIn_.data(), rtVoiceBuf_.data(), static_cast<int>(chunk),
                     rtFx_, rtVoiceChanger_, rtMicMuted_);

        // Mix polyphonic soundboard clips into dedicated clips stereo buffer (zero allocations).
        std::memset(rtClipBuf_.data(), 0, chunk * 2 * sizeof(float));
        mixer_.mixAdd(rtClipBuf_.data(), static_cast<int>(chunk));

        // Smooth Hear Myself & Monitor Volume transitions to avoid clicks/pops.
        const float targetHear = rtHearMyself_ ? 1.0f : 0.0f;
        const float targetMonVol = rtMonitorVol_;
        const float alpha = std::min(1.0f, static_cast<float>(chunk) / rampDenom);
        const float hearEnd = (std::fabs(targetHear - rtHearSmooth_) < 0.001f)
            ? targetHear
            : (rtHearSmooth_ + (targetHear - rtHearSmooth_) * alpha);
        const float monVolEnd = (std::fabs(targetMonVol - rtMonVolSmooth_) < 0.001f)
            ? targetMonVol
            : (rtMonVolSmooth_ + (targetMonVol - rtMonVolSmooth_) * alpha);

        routing::RouteParams rp;
        rp.usingSameDeviceForMonitor = usingSameDeviceForMonitor_;
        rp.separateMonitor = separateMonitor_;
        rp.hearGainStart = rtHearSmooth_;
        rp.hearGainEnd = hearEnd;
        rp.monVolStart = rtMonVolSmooth_;
        rp.monVolEnd = monVolEnd;

        float* dst = outStereo + offset * 2;
        routing::mixVoiceAndClips(rtVoiceBuf_.data(),
                                  rtClipBuf_.data(),
                                  dst,
                                  separateMonitor_ ? rtMonBuf_.data() : nullptr,
                                  chunk,
                                  rp);
        rtHearSmooth_ = hearEnd;
        rtMonVolSmooth_ = monVolEnd;

        // Transparent soft-knee limiter at -0.5 dBFS.
        DspChain::applySoftLimiter(dst, static_cast<int>(chunk));
        if (separateMonitor_) {
            DspChain::applySoftLimiter(rtMonBuf_.data(), static_cast<int>(chunk));
        }

        // Route Test Tone strictly to Monitor Output (never leaks into Virtual Cable / Discord when separateMonitor_ is true).
        if (separateMonitor_) {
            addTestTone(rtMonBuf_.data(), chunk);
            monitorRing_.writeStereo(rtMonBuf_.data(), chunk);
        } else if (usingSameDeviceForMonitor_) {
            addTestTone(dst, chunk);
        }

        // Measure actual primary output RMS / peak.
        for (uint32_t i = 0; i < chunk * 2; ++i) {
            const float v = dst[i];
            outSumSq += v * v;
            const float av = std::fabs(v);
            if (av > outPeak) outPeak = av;
        }

        offset += chunk;
    }

    const float denom = static_cast<float>(std::max<uint32_t>(1, frameCount));
    atomMicRms_.store(clamp01(std::sqrt(micSumSq / denom) * 2.2f), std::memory_order_relaxed);
    atomMicPeak_.store(clamp01(micPeak * 1.4f), std::memory_order_relaxed);
    atomOutRms_.store(clamp01(std::sqrt(outSumSq / (denom * 2.0f)) * 2.2f), std::memory_order_relaxed);
    atomOutPeak_.store(clamp01(outPeak), std::memory_order_relaxed);
    atomGateOpen_.store(dsp_.gateOpen() ? 1 : 0, std::memory_order_relaxed);
}

void RealAudioEngine::onMonitorAudio(float* outStereo, uint32_t frameCount) {
    if (!outStereo || frameCount == 0) return;
    // Pure single-consumer read from drift-safe monitor ring buffer (zero shared mutable state with Thread 1).
    monitorRing_.readStereoDriftSafe(outStereo, frameCount, 1024);
}

void RealAudioEngine::pushFxToAudio() {
    if (const auto* active = findVoice(state_.selectedVoiceId)) {
        AudioCmd ac;
        ac.type = AudioCmdType::SetFx;
        ac.fx = state_.abSlotB ? active->fxSlotB : active->fx;
        audioCmds_.push(ac);
    }
    AudioCmd vc; vc.type = AudioCmdType::SetVoiceChanger; vc.boolVal = state_.voiceChangerEnabled; audioCmds_.push(vc);
    AudioCmd mu; mu.type = AudioCmdType::SetMicMuted; mu.boolVal = state_.micMuted; audioCmds_.push(mu);
    AudioCmd hm; hm.type = AudioCmdType::SetHearMyself; hm.boolVal = state_.hearMyself; audioCmds_.push(hm);
    AudioCmd mv; mv.type = AudioCmdType::SetMonitorVolume; mv.floatVal = state_.monitorVolume; audioCmds_.push(mv);
}

int RealAudioEngine::allocateClipSlot(const std::string& clipId) {
    auto it = clipSlots_.find(clipId);
    if (it != clipSlots_.end() && it->second.slot >= 0) return it->second.slot;
    const int slot = (nextSlot_++) % static_cast<int>(SoundboardMixer::kMaxTrackedClips);
    clipSlots_[clipId].slot = slot;
    return slot;
}

void RealAudioEngine::retireDecodedClip(std::shared_ptr<const DecodedClip> clip) {
    if (!clip) return;
    retiredClips_.push_back(RetiredClip{std::move(clip), 0.7f});
}

void RealAudioEngine::queueAllClipsForDecode() {
    for (auto& c : state_.clips) {
        allocateClipSlot(c.id);
        loader_.enqueue(c.id, c.filePath, static_cast<uint32_t>(state_.driver.sampleRateHz));
    }
}

void RealAudioEngine::importClipFiles(const std::vector<std::string>& paths) {
    int imported = 0;
    for (const auto& path : paths) {
        if (path.empty()) continue;
        SoundClip c;
        c.id = "clip_" + std::to_string(nextClipSeq_++) + "_" + std::to_string(path.size());
        c.boardId = state_.activeBoardId;
        c.name = clipTitleFromPath(path);
        c.filePath = path;
        c.icon = static_cast<ClipIcon>((nextClipSeq_) % 12);
        c.mode = ClipPlayMode::Overlap;
        c.volume = 82.0f;
        c.durationSec = 1.0f;
        state_.clips.push_back(c);
        state_.selectedClipId = c.id;
        allocateClipSlot(c.id);
        loader_.enqueue(c.id, c.filePath, static_cast<uint32_t>(state_.driver.sampleRateHz));
        imported++;
    }
    if (imported > 0) {
        scheduleSave(true, false, true);
        showToast(imported == 1 ? "Imported clip" : ("Imported " + std::to_string(imported) + " clips"));
    }
}

void RealAudioEngine::tick(float dtSeconds) {
    const float dt = std::clamp(dtSeconds, 0.0f, 0.1f);

    // 1. Poll background decoded clips
    for (auto& res : loader_.pollCompleted()) {
        if (auto* c = findClip(res.clipId)) {
            if (res.ok && res.clip) {
                auto& info = clipSlots_[res.clipId];
                if (info.decoded) retireDecodedClip(std::move(info.decoded));
                info.decoded = res.clip;
                c->durationSec = res.clip->durationSec;
                c->fileMissing = false;
            } else {
                c->fileMissing = true;
            }
        }
    }

    // 2. Garbage-collect retired clip buffers safely after audio thread releases them.
    for (auto it = retiredClips_.begin(); it != retiredClips_.end(); ) {
        it->ttlSec -= dt;
        if (it->ttlSec <= 0.0f) it = retiredClips_.erase(it);
        else ++it;
    }

    // 3. Pull atomic meters & smooth peak-hold decay
    const float micR = atomMicRms_.load(std::memory_order_relaxed);
    const float micP = atomMicPeak_.load(std::memory_order_relaxed);
    const float outR = atomOutRms_.load(std::memory_order_relaxed);
    const float outP = atomOutPeak_.load(std::memory_order_relaxed);

    const float att = 1.0f - std::exp(-dt * 24.0f);
    const float rel = 1.0f - std::exp(-dt * 9.0f);
    state_.meters.micRms += (micR - state_.meters.micRms) * (micR > state_.meters.micRms ? att : rel);
    state_.meters.micPeak += (micP - state_.meters.micPeak) * (micP > state_.meters.micPeak ? att : rel);
    state_.meters.outRms += (outR - state_.meters.outRms) * (outR > state_.meters.outRms ? att : rel);
    state_.meters.outPeak += (outP - state_.meters.outPeak) * (outP > state_.meters.outPeak ? att : rel);
    state_.meters.gateOpen = atomGateOpen_.load(std::memory_order_relaxed) != 0;

    if (state_.meters.micPeak >= state_.meters.micPeakHold) {
        state_.meters.micPeakHold = state_.meters.micPeak;
        micPeakHoldTimer_ = 0.85f;
    } else if (micPeakHoldTimer_ > 0.0f) micPeakHoldTimer_ -= dt;
    else state_.meters.micPeakHold = std::max(state_.meters.micPeak, state_.meters.micPeakHold - dt * 0.4f);

    if (state_.meters.outPeak >= state_.meters.outPeakHold) {
        state_.meters.outPeakHold = state_.meters.outPeak;
        outPeakHoldTimer_ = 0.85f;
    } else if (outPeakHoldTimer_ > 0.0f) outPeakHoldTimer_ -= dt;
    else state_.meters.outPeakHold = std::max(state_.meters.outPeak, state_.meters.outPeakHold - dt * 0.4f);

    state_.testToneActive = atomToneActive_.load(std::memory_order_relaxed) != 0;

    // 4. Update clip playback progress from mixer atomics
    for (auto& c : state_.clips) {
        auto it = clipSlots_.find(c.id);
        if (it != clipSlots_.end() && it->second.slot >= 0) {
            c.isPlaying = mixer_.isClipPlaying(it->second.slot);
            c.playProgress = c.isPlaying ? mixer_.clipProgress(it->second.slot) : 0.0f;
        }
    }

    // 5. Handle device unplug/stop notifications
    if (atomStreamError_.exchange(0, std::memory_order_relaxed) != 0) {
        state_.driver.audioError = true;
        state_.driver.errorMessage = "Audio device disconnected. Click Verify to reconnect.";
        showToast("Audio device disconnected");
    }

    // 6. Toast & driver verify countdown
    if (state_.toastTimer > 0.0f) {
        state_.toastTimer = std::max(0.0f, state_.toastTimer - dt);
        if (state_.toastTimer == 0.0f) state_.toastMessage.clear();
    }
    if (state_.driver.verifyTimer > 0.0f) {
        state_.driver.verifyTimer = std::max(0.0f, state_.driver.verifyTimer - dt);
    }

    // 7. Debounced auto-save (~500 ms after last edit)
    if (saveDebounceTimer_ > 0.0f) {
        saveDebounceTimer_ -= dt;
        if (saveDebounceTimer_ <= 0.0f) flushDirtySaves();
    }
}

void RealAudioEngine::scheduleSave(bool config, bool presets, bool boards) {
    dirtyConfig_ |= config;
    dirtyPresets_ |= presets;
    dirtyBoards_ |= boards;
    saveDebounceTimer_ = 0.5f;
}

void RealAudioEngine::flushDirtySaves() {
    if (dirtyConfig_) { store_.saveConfig(state_); dirtyConfig_ = false; }
    if (dirtyPresets_) { store_.saveAllVoicePresets(state_.voices); dirtyPresets_ = false; }
    if (dirtyBoards_) { store_.saveAllBoards(state_.boards, state_.clips); dirtyBoards_ = false; }
    saveDebounceTimer_ = 0.0f;
}

void RealAudioEngine::showToast(const std::string& msg, float durationSec) {
    state_.toastMessage = msg;
    state_.toastTimer = durationSec;
}

VoicePreset* RealAudioEngine::findVoice(const std::string& id) {
    for (auto& v : state_.voices) if (v.id == id) return &v;
    return nullptr;
}

SoundClip* RealAudioEngine::findClip(const std::string& id) {
    for (auto& c : state_.clips) if (c.id == id) return &c;
    return nullptr;
}

HotkeyEntry* RealAudioEngine::findHotkeyById(const std::string& id) {
    for (auto& h : state_.hotkeys) if (h.id == id) return &h;
    return nullptr;
}

void RealAudioEngine::recomputeConflicts() {
    std::unordered_map<std::string, std::vector<size_t>> byKey;
    for (size_t i = 0; i < state_.hotkeys.size(); ++i) {
        state_.hotkeys[i].hasConflict = false;
        state_.hotkeys[i].conflictWith.clear();
        if (!state_.hotkeys[i].shortcut.empty()) {
            byKey[toLowerCopy(state_.hotkeys[i].shortcut)].push_back(i);
        }
    }
    int conflicts = 0;
    for (const auto& kv : byKey) {
        if (kv.second.size() > 1) {
            for (size_t idx : kv.second) {
                state_.hotkeys[idx].hasConflict = true;
                for (size_t o : kv.second) {
                    if (o != idx) {
                        if (!state_.hotkeys[idx].conflictWith.empty()) state_.hotkeys[idx].conflictWith += ", ";
                        state_.hotkeys[idx].conflictWith += state_.hotkeys[o].action;
                    }
                }
                conflicts++;
            }
        }
    }
    state_.conflictCount = conflicts;
}

void RealAudioEngine::syncHotkeyStrings() {
    for (auto& v : state_.voices) v.hotkey.clear();
    for (auto& c : state_.clips) c.hotkey.clear();
    for (const auto& hk : state_.hotkeys) {
        if (hk.category == HotkeyCategory::Voice) {
            if (auto* v = findVoice(hk.targetId)) v->hotkey = hk.shortcut;
        } else if (hk.category == HotkeyCategory::Soundboard) {
            if (auto* c = findClip(hk.targetId)) c->hotkey = hk.shortcut;
        }
    }
}

void RealAudioEngine::upsertTargetHotkey(const std::string& targetId,
                                         const std::string& action,
                                         HotkeyCategory cat,
                                         HotkeyMode mode,
                                         const std::string& shortcut) {
    for (auto& hk : state_.hotkeys) {
        if (hk.targetId == targetId) {
            hk.shortcut = shortcut;
            if (!action.empty()) hk.action = action;
            recomputeConflicts();
            syncHotkeyStrings();
            return;
        }
    }
    if (!shortcut.empty()) {
        HotkeyEntry hk{"hk_dyn_" + std::to_string(nextHotkeySeq_++), action, targetId, cat, shortcut, mode, false, ""};
        state_.hotkeys.push_back(hk);
        recomputeConflicts();
        syncHotkeyStrings();
    }
}

void RealAudioEngine::dispatch(const Command& cmd) {
    switch (cmd.type) {
        case CommandType::SetNav:
            state_.activeNav = static_cast<NavSection>(cmd.intVal);
            break;

        case CommandType::SelectVoice:
            if (auto* v = findVoice(cmd.id)) {
                state_.selectedVoiceId = v->id;
                v->recentOrder = nextRecentOrder_++;
                state_.abSlotB = false;
                pushFxToAudio();
                scheduleSave(true, false, false);
            }
            break;

        case CommandType::RandomizeVoice: {
            if (state_.voices.empty()) break;
            size_t cur = 0;
            for (size_t i = 0; i < state_.voices.size(); ++i) {
                if (state_.voices[i].id == state_.selectedVoiceId) { cur = i; break; }
            }
            const size_t next = (cur + 1 + (nextRecentOrder_ % std::max<size_t>(1, state_.voices.size() - 1))) % state_.voices.size();
            state_.selectedVoiceId = state_.voices[next].id;
            state_.voices[next].recentOrder = nextRecentOrder_++;
            state_.abSlotB = false;
            pushFxToAudio();
            showToast("Switched to " + state_.voices[next].name);
            scheduleSave(true, false, false);
            break;
        }

        case CommandType::ToggleFavoriteVoice:
            if (auto* v = findVoice(cmd.id)) {
                v->favorite = !v->favorite;
                scheduleSave(false, true, false);
            }
            break;

        case CommandType::UpdateVoiceFx:
            if (auto* v = findVoice(cmd.id)) {
                if (state_.abSlotB) v->fxSlotB = cmd.fx;
                else v->fx = cmd.fx;
                if (v->id == state_.selectedVoiceId) {
                    AudioCmd ac; ac.type = AudioCmdType::SetFx; ac.fx = cmd.fx;
                    audioCmds_.push(ac);
                }
                scheduleSave(false, true, false);
            }
            break;

        case CommandType::ResetVoiceFx:
            if (auto* v = findVoice(cmd.id)) {
                if (state_.abSlotB) v->fxSlotB = v->defaults;
                else v->fx = v->defaults;
                pushFxToAudio();
                showToast("Reset " + v->name);
                scheduleSave(false, true, false);
            }
            break;

        case CommandType::DuplicateVoice:
            if (auto* src = findVoice(cmd.id)) {
                VoicePreset copy = *src;
                copy.id = src->id + "_copy_" + std::to_string(nextVoiceSeq_++);
                copy.name = src->name + " Copy";
                copy.hotkey.clear();
                copy.recentOrder = nextRecentOrder_++;
                state_.voices.push_back(copy);
                state_.selectedVoiceId = copy.id;
                pushFxToAudio();
                scheduleSave(true, true, false);
                showToast("Duplicated " + src->name);
            }
            break;

        case CommandType::ToggleAbSlot:
            state_.abSlotB = cmd.boolVal;
            pushFxToAudio();
            showToast(state_.abSlotB ? "Slot B" : "Slot A", 1.4f);
            scheduleSave(true, false, false);
            break;

        case CommandType::SelectBoard:
            state_.activeBoardId = cmd.id;
            for (const auto& c : state_.clips) {
                if (c.boardId == cmd.id) { state_.selectedClipId = c.id; break; }
            }
            scheduleSave(true, false, false);
            break;

        case CommandType::AddBoard: {
            SoundBoard b{"board_" + std::to_string(nextBoardSeq_++),
                         cmd.text.empty() ? ("Board " + std::to_string(state_.boards.size() + 1)) : cmd.text};
            state_.boards.push_back(b);
            state_.activeBoardId = b.id;
            scheduleSave(true, false, true);
            showToast("Created " + b.name);
            break;
        }

        case CommandType::SelectClip:
            if (findClip(cmd.id)) state_.selectedClipId = cmd.id;
            break;

        case CommandType::TriggerClip:
            if (auto* c = findClip(cmd.id)) {
                state_.selectedClipId = c->id;
                if (c->fileMissing) {
                    showToast("File missing: " + c->name);
                    break;
                }
                auto it = clipSlots_.find(c->id);
                if (it != clipSlots_.end() && it->second.decoded) {
                    AudioCmd ac;
                    ac.type = AudioCmdType::TriggerClip;
                    ac.clipSlot = it->second.slot;
                    ac.clipPtr = it->second.decoded.get();
                    ac.mode = c->mode;
                    ac.floatVal = c->volume / 100.0f;
                    audioCmds_.push(ac);
                } else {
                    loader_.enqueue(c->id, c->filePath, static_cast<uint32_t>(state_.driver.sampleRateHz));
                    showToast("Loading " + c->name + "...");
                }
            }
            break;

        case CommandType::StopClip: {
            auto it = clipSlots_.find(cmd.id);
            if (it != clipSlots_.end()) {
                AudioCmd ac; ac.type = AudioCmdType::StopClip; ac.clipSlot = it->second.slot;
                audioCmds_.push(ac);
            }
            break;
        }

        case CommandType::UpdateClipMode:
            if (auto* c = findClip(cmd.id)) {
                c->mode = static_cast<ClipPlayMode>(cmd.intVal);
                scheduleSave(false, false, true);
            }
            break;

        case CommandType::UpdateClipVolume:
            if (auto* c = findClip(cmd.id)) {
                c->volume = std::clamp(cmd.floatVal, 0.0f, 120.0f);
                auto it = clipSlots_.find(c->id);
                if (it != clipSlots_.end()) {
                    AudioCmd ac; ac.type = AudioCmdType::SetClipGain; ac.clipSlot = it->second.slot;
                    ac.floatVal = c->volume / 100.0f;
                    audioCmds_.push(ac);
                }
                scheduleSave(false, false, true);
            }
            break;

        case CommandType::DuplicateClip:
            if (auto* s = findClip(cmd.id)) {
                SoundClip copy = *s;
                copy.id = s->id + "_c" + std::to_string(nextClipSeq_++);
                copy.name = s->name + " 2";
                copy.hotkey.clear();
                copy.isPlaying = false;
                copy.playProgress = 0.0f;
                state_.clips.push_back(copy);
                state_.selectedClipId = copy.id;
                const int slot = allocateClipSlot(copy.id);
                auto srcIt = clipSlots_.find(s->id);
                if (srcIt != clipSlots_.end() && srcIt->second.decoded) {
                    clipSlots_[copy.id].slot = slot;
                    clipSlots_[copy.id].decoded = srcIt->second.decoded;
                }
                scheduleSave(true, false, true);
                showToast("Duplicated " + s->name);
            }
            break;

        case CommandType::DeleteClip: {
            auto slotIt = clipSlots_.find(cmd.id);
            if (slotIt != clipSlots_.end()) {
                AudioCmd ac; ac.type = AudioCmdType::StopClip; ac.clipSlot = slotIt->second.slot;
                audioCmds_.push(ac);
                retireDecodedClip(std::move(slotIt->second.decoded));
                clipSlots_.erase(slotIt);
            }
            state_.clips.erase(std::remove_if(state_.clips.begin(), state_.clips.end(),
                                              [&](const SoundClip& c) { return c.id == cmd.id; }),
                               state_.clips.end());
            state_.hotkeys.erase(std::remove_if(state_.hotkeys.begin(), state_.hotkeys.end(),
                                                [&](const HotkeyEntry& h) { return h.targetId == cmd.id; }),
                                 state_.hotkeys.end());
            recomputeConflicts();
            syncHotkeyStrings();
            state_.selectedClipId.clear();
            for (const auto& c : state_.clips) {
                if (c.boardId == state_.activeBoardId) { state_.selectedClipId = c.id; break; }
            }
            scheduleSave(true, false, true);
            showToast("Clip removed");
            break;
        }

        case CommandType::AddSampleClip:
        case CommandType::ImportClipFile:
            if (!cmd.text.empty()) importClipFiles({cmd.text});
            break;

        case CommandType::SetHotkey:
            if (!cmd.id.empty() && cmd.id.rfind("hk_", 0) == 0) {
                if (auto* hk = findHotkeyById(cmd.id)) {
                    hk->shortcut = cmd.text;
                    recomputeConflicts();
                    syncHotkeyStrings();
                }
            } else {
                const auto cat = static_cast<HotkeyCategory>(cmd.intVal);
                std::string lbl = cmd.id;
                if (cat == HotkeyCategory::Voice) {
                    if (auto* v = findVoice(cmd.id)) lbl = v->name;
                } else if (cat == HotkeyCategory::Soundboard) {
                    if (auto* c = findClip(cmd.id)) lbl = c->name;
                }
                upsertTargetHotkey(cmd.id, lbl, cat,
                                   cat == HotkeyCategory::Soundboard ? HotkeyMode::Trigger : HotkeyMode::Toggle,
                                   cmd.text);
            }
            scheduleSave(true, true, true);
            showToast(cmd.text.empty() ? "Hotkey cleared" : ("Bound " + cmd.text));
            break;

        case CommandType::ClearHotkey:
            if (auto* hk = findHotkeyById(cmd.id)) {
                hk->shortcut.clear();
                recomputeConflicts();
                syncHotkeyStrings();
            } else {
                upsertTargetHotkey(cmd.id, "", HotkeyCategory::Voice, HotkeyMode::Toggle, "");
            }
            scheduleSave(true, true, true);
            showToast("Hotkey cleared");
            break;

        case CommandType::SetHotkeyMode:
            if (auto* hk = findHotkeyById(cmd.id)) {
                hk->mode = static_cast<HotkeyMode>(cmd.intVal);
                scheduleSave(true, false, false);
            }
            break;

        case CommandType::SetHotkeyCaptureActive:
            hotkeyCaptureActive_ = cmd.boolVal;
            break;

        case CommandType::SetHearMyself: {
            state_.hearMyself = cmd.boolVal;
            AudioCmd ac; ac.type = AudioCmdType::SetHearMyself; ac.boolVal = cmd.boolVal;
            audioCmds_.push(ac);
            scheduleSave(true, false, false);
            break;
        }

        case CommandType::SetVoiceChanger: {
            state_.voiceChangerEnabled = cmd.boolVal;
            AudioCmd ac; ac.type = AudioCmdType::SetVoiceChanger; ac.boolVal = cmd.boolVal;
            audioCmds_.push(ac);
            scheduleSave(true, false, false);
            break;
        }

        case CommandType::SetHotkeysEnabled:
            state_.hotkeysEnabled = cmd.boolVal;
            scheduleSave(true, false, false);
            break;

        case CommandType::SetMicMuted: {
            state_.micMuted = cmd.boolVal;
            AudioCmd ac; ac.type = AudioCmdType::SetMicMuted; ac.boolVal = cmd.boolVal;
            audioCmds_.push(ac);
            scheduleSave(true, false, false);
            break;
        }

        case CommandType::SetMonitorVolume: {
            state_.monitorVolume = std::clamp(cmd.floatVal, 0.0f, 100.0f);
            AudioCmd ac; ac.type = AudioCmdType::SetMonitorVolume; ac.floatVal = state_.monitorVolume;
            audioCmds_.push(ac);
            scheduleSave(true, false, false);
            break;
        }

        case CommandType::StopAll: {
            AudioCmd ac; ac.type = AudioCmdType::StopAll;
            audioCmds_.push(ac);
            showToast("Stopped all audio", 1.8f);
            break;
        }

        case CommandType::SetInputDevice:
            state_.driver.selectedInputIdx = cmd.intVal;
            restartStreams();
            scheduleSave(true, false, false);
            break;

        case CommandType::SetMonitorDevice:
            state_.driver.selectedMonitorIdx = cmd.intVal;
            restartStreams();
            scheduleSave(true, false, false);
            break;

        case CommandType::SetFallbackDevice:
            state_.driver.selectedFallbackIdx = cmd.intVal;
            restartStreams();
            scheduleSave(true, false, false);
            break;

        case CommandType::SetSampleRate:
            state_.driver.sampleRateHz = cmd.intVal;
            queueAllClipsForDecode();
            restartStreams();
            scheduleSave(true, false, false);
            break;

        case CommandType::SetBufferSize:
            state_.driver.bufferSizeSamples = cmd.intVal;
            restartStreams();
            scheduleSave(true, false, false);
            break;

        case CommandType::RefreshDevices:
            enumerateDevices();
            restartStreams();
            showToast("Audio devices rescanned");
            break;

        case CommandType::SetDriverAction:
            if (cmd.id == "verify") {
                state_.driver.verifyTimer = 0.8f;
                std::string helperStatus;
                bool dummyModal = false;
                if (driverActionCb_) {
                    driverActionCb_("status", helperStatus, dummyModal);
                }
                enumerateDevices();
                restartStreams();
                if (state_.driver.state == DriverState::Ready) {
                    showToast("tonebus Virtual Audio ready");
                } else if (state_.driver.compatibleCableDetected) {
                    showToast("Using " + state_.driver.compatibleCableLabel);
                } else {
                    showToast("Driver not installed - fallback active");
                }
            } else {
                std::string msg;
                bool openModal = false;
                const bool ok = driverActionCb_ && driverActionCb_(cmd.id, msg, openModal);
                if (ok) {
                    enumerateDevices();
                    restartStreams();
                    showToast(msg.empty() ? "Driver action completed" : msg);
                } else if (openModal) {
                    state_.showDriverModal = true;
                    state_.driverModalMessage = msg.empty()
                        ? "Download tonebus-driver-x64-testsigned.zip from GitHub Actions into driver\\ next to tonebus.exe, or select a signed virtual cable under Fallback Output."
                        : msg;
                } else if (!msg.empty()) {
                    showToast(msg);
                }
            }
            break;

        case CommandType::DismissDriverModal:
            state_.showDriverModal = false;
            break;

        case CommandType::SetTrayOption:
            if (cmd.id == "tray") {
                state_.driver.startMinimizedToTray = cmd.boolVal;
            } else if (cmd.id == "portable") {
                state_.driver.portableMode = cmd.boolVal;
                store_.setPortableMode(cmd.boolVal);
                store_.saveAll(state_);
                showToast(cmd.boolVal ? "Portable mode enabled" : "Using AppData config");
            } else if (cmd.id == "autostart") {
                state_.driver.autoStartWithOs = cmd.boolVal;
                if (startupCb_) startupCb_(cmd.boolVal);
            }
            scheduleSave(true, false, false);
            break;

        case CommandType::TriggerTestTone: {
            AudioCmd ac; ac.type = AudioCmdType::TriggerTestTone;
            audioCmds_.push(ac);
            break;
        }

        case CommandType::DismissToast:
            state_.toastMessage.clear();
            state_.toastTimer = 0.0f;
            break;
    }
}

}  // namespace tonebus
