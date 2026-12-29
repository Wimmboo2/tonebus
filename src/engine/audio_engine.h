#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../core/config_store.h"
#include "../core/contracts.h"
#include "../core/spsc_queue.h"
#include "clip_loader.h"
#include "dsp_chain.h"
#include "soundboard_mixer.h"

namespace tonebus {

// Production real-time audio engine backed by miniaudio (WASAPI on Windows),
// Signalsmith pitch/formant shifting, 5-stage DSP chain, 16-voice soundboard mixer,
// lock-free SPSC queues, drift-safe monitor ring buffer, and atomic JSON ConfigStore.
class RealAudioEngine final : public IEngine {
public:
    using DriverActionCallback = std::function<bool(const std::string& action, std::string& outMessage, bool& outOpenModal)>;
    using StartupCallback = std::function<void(bool enabled)>;

    explicit RealAudioEngine(std::string explicitConfigDir = {},
                             DriverActionCallback driverActionCb = {},
                             StartupCallback startupCb = {});
    ~RealAudioEngine() override;

    RealAudioEngine(const RealAudioEngine&) = delete;
    RealAudioEngine& operator=(const RealAudioEngine&) = delete;

    void tick(float dtSeconds) override;
    const UiSnapshot& snapshot() const override { return state_; }
    void dispatch(const Command& cmd) override;

    // Import one or more audio files (.wav / .mp3 / .flac) into the active board.
    void importClipFiles(const std::vector<std::string>& paths);

    // Exposes hotkey capture pause state to Win32 host.
    bool isHotkeyCaptureActive() const { return hotkeyCaptureActive_; }

    // Stops audio streams & context cleanly before exit or zero-trace uninstall.
    void shutdownForExit(bool skipSave = false);

    // Current resolved config directory (%APPDATA%\tonebus or portable data folder).
    const std::string& configBaseDir() const { return store_.baseDir(); }

private:
    enum class AudioCmdType : uint8_t {
        SetFx = 0,
        SetVoiceChanger,
        SetMicMuted,
        SetHearMyself,
        SetMonitorVolume,
        TriggerClip,
        StopClip,
        StopAll,
        SetClipGain,
        TriggerTestTone
    };

    struct AudioCmd {
        AudioCmdType type = AudioCmdType::SetFx;
        int clipSlot = -1;
        ClipPlayMode mode = ClipPlayMode::Overlap;
        float floatVal = 0.0f;
        bool boolVal = false;
        const DecodedClip* clipPtr = nullptr;
        FxParams fx{};
    };

    struct DeviceEntry {
        std::string name;
        bool isVirtualTonebus = false;
        bool isVbCable = false;
        bool isDefault = false;
        // Raw miniaudio device ID bytes (opaque, avoids leaking miniaudio.h into header).
        alignas(8) unsigned char rawId[256]{};
    };

    struct ClipSlotInfo {
        int slot = -1;
        std::shared_ptr<const DecodedClip> decoded;
    };

    struct RetiredClip {
        std::shared_ptr<const DecodedClip> decoded;
        float ttlSec = 0.6f;
    };

    void initAudioContext();
    void shutdownAudioContext();
    void enumerateDevices(bool applyDefaults = false);
    void restartStreams();
    void stopStreams();
    void recomputeConflicts();
    void syncHotkeyStrings();
    void queueAllClipsForDecode();
    void showToast(const std::string& msg, float durationSec = 2.4f);
    void scheduleSave(bool config = true, bool presets = false, bool boards = false);
    void flushDirtySaves();
    void pushFxToAudio();
    int allocateClipSlot(const std::string& clipId);
    void retireDecodedClip(std::shared_ptr<const DecodedClip> clip);
    void updateLatencyEstimate();

    VoicePreset* findVoice(const std::string& id);
    SoundClip* findClip(const std::string& id);
    HotkeyEntry* findHotkeyById(const std::string& id);
    void upsertTargetHotkey(const std::string& targetId,
                            const std::string& action,
                            HotkeyCategory cat,
                            HotkeyMode mode,
                            const std::string& shortcut);

    // Real-time callbacks (invoked on miniaudio threads — ZERO alloc, ZERO lock, ZERO I/O)
    void onPrimaryAudio(float* outStereo, const float* inMonoOrStereo, uint32_t frameCount, uint32_t inChannels);
    void onMonitorAudio(float* outStereo, uint32_t frameCount);
    void drainAudioCommands() noexcept;

    struct MaImpl;
    std::unique_ptr<MaImpl> ma_;

    UiSnapshot state_{};
    ConfigStore store_;
    ClipLoader loader_;
    DspChain dsp_;
    SoundboardMixer mixer_;
    DriverActionCallback driverActionCb_;
    StartupCallback startupCb_;

    std::vector<DeviceEntry> captureDevs_;
    std::vector<DeviceEntry> playbackDevs_;
    bool separateMonitor_ = false;
    bool usingSameDeviceForMonitor_ = false;

    // Audio thread state (only mutated inside primary callback after draining audioCmds_)
    FxParams rtFx_{};
    bool rtVoiceChanger_ = true;
    bool rtMicMuted_ = false;
    bool rtHearMyself_ = false;
    float rtMonitorVol_ = 0.78f;
    float rtHearSmooth_ = 0.0f;
    float rtMonVolSmooth_ = 0.78f;
    float rtTonePhase_ = 0.0f;
    int rtToneSamplesLeft_ = 0;
    int rtToneTotalSamples_ = 0;
    std::vector<float> rtMonoIn_;
    std::vector<float> rtVoiceBuf_;
    std::vector<float> rtClipBuf_;
    std::vector<float> rtMonBuf_;

    // Lock-free queues & atomic meters
    SpscQueue<AudioCmd, 256> audioCmds_;
    AudioRingBuffer<32768> monitorRing_;
    std::atomic<float> atomMicRms_{0.0f};
    std::atomic<float> atomMicPeak_{0.0f};
    std::atomic<float> atomOutRms_{0.0f};
    std::atomic<float> atomOutPeak_{0.0f};
    std::atomic<uint8_t> atomGateOpen_{1};
    std::atomic<uint8_t> atomToneActive_{0};
    std::atomic<uint8_t> atomStreamError_{0};

    // Control-thread clip buffer ownership + graveyard
    std::unordered_map<std::string, ClipSlotInfo> clipSlots_;
    std::vector<RetiredClip> retiredClips_;
    int nextSlot_ = 0;

    // Debounced persistence
    bool dirtyConfig_ = false;
    bool dirtyPresets_ = false;
    bool dirtyBoards_ = false;
    float saveDebounceTimer_ = 0.0f;

    float micPeakHoldTimer_ = 0.0f;
    float outPeakHoldTimer_ = 0.0f;
    bool hotkeyCaptureActive_ = false;
    int nextRecentOrder_ = 20;
    int nextVoiceSeq_ = 1;
    int nextClipSeq_ = 1;
    int nextBoardSeq_ = 1;
    int nextHotkeySeq_ = 1;
};

}  // namespace tonebus
