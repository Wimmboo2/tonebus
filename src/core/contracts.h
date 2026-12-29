#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tonebus {

enum class NavSection : uint8_t {
    Voicebox = 0,
    Soundboard,
    FxRack,
    Hotkeys,
    AudioSetup
};

enum class VoiceFilter : uint8_t {
    All = 0,
    Favorites
};

enum class VoiceSort : uint8_t {
    NameAZ = 0,
    Recent
};

enum class ClipPlayMode : uint8_t {
    Overlap = 0,
    Restart,
    Toggle
};

enum class HotkeyMode : uint8_t {
    Toggle = 0,
    Hold,
    Trigger
};

enum class HotkeyCategory : uint8_t {
    Global = 0,
    Voice,
    Soundboard
};

enum class DriverState : uint8_t {
    Ready = 0,
    NotInstalled,
    NeedsRepair
};

enum class AccentTint : uint8_t {
    Teal = 0,
    Steel,
    Amber,
    Sage,
    Cyan,
    Terracotta
};

enum class PresetIcon : uint8_t {
    CleanMic = 0,
    RadioBadge,
    BassWave,
    RobotHead,
    CaveArch,
    Chipmunk,
    PhoneHandset,
    Cathedral,
    PixelBit,
    WhisperLines,
    Megaphone,
    HeliumBalloon,
    BroadcastTower,
    Walkie,
    SubCone,
    TapeReel
};

enum class ClipIcon : uint8_t {
    Horn = 0,
    DrumStick,
    HandsClap,
    BleepBar,
    Bell,
    Whoosh,
    Snare,
    Chime,
    Trophy,
    FailCross,
    Zap,
    LaughWave
};

struct FxParams {
    // 1. Noise Gate
    bool gateEnabled = true;
    float gateThresholdDb = -42.0f;  // -72 to -12 dB
    float gateReleaseMs = 95.0f;     // 20 to 400 ms
    float gateReductionDb = -28.0f;  // -60 to 0 dB

    // 2. Pitch & Formant
    bool pitchEnabled = false;
    float pitchSemitones = 0.0f;     // -12 to +12 st
    float formantShift = 0.0f;       // -100 to +100 %
    float pitchMix = 100.0f;         // 0 to 100 %

    // 3. 3-Band EQ
    bool eqEnabled = true;
    float eqLowDb = 0.0f;            // -12 to +12 dB
    float eqMidDb = 0.0f;            // -12 to +12 dB
    float eqHighDb = 0.0f;           // -12 to +12 dB

    // 4. Robot / Radio Modulation
    bool modEnabled = false;
    float drive = 0.0f;              // 0 to 100 %
    float robotCarrierHz = 0.0f;     // 0 to 240 Hz (0 = off)
    float radioBandpass = 0.0f;      // 0 to 100 %
    float bitcrush = 0.0f;           // 0 to 100 %

    // 5. Reverb
    bool reverbEnabled = false;
    float reverbSize = 25.0f;        // 0 to 100 %
    float reverbDamp = 45.0f;        // 0 to 100 %
    float reverbMix = 0.0f;          // 0 to 100 %

    // Master Mix
    float masterDryWet = 100.0f;     // 0 to 100 %
    float voiceVolume = 80.0f;       // 0 to 120 %
};

struct VoicePreset {
    std::string id;
    std::string name;
    std::string category;
    PresetIcon icon = PresetIcon::CleanMic;
    AccentTint tint = AccentTint::Teal;
    bool favorite = false;
    int recentOrder = 0;
    std::string hotkey;
    FxParams fx;
    FxParams fxSlotB;
    FxParams defaults;
};

struct SoundBoard {
    std::string id;
    std::string name;
};

struct SoundClip {
    std::string id;
    std::string boardId;
    std::string name;
    std::string filePath;
    ClipIcon icon = ClipIcon::Horn;
    AccentTint tint = AccentTint::Teal;
    ClipPlayMode mode = ClipPlayMode::Overlap;
    float volume = 82.0f;
    float durationSec = 2.5f;
    std::string hotkey;
    bool isPlaying = false;
    float playProgress = 0.0f;  // 0.0 to 1.0
    int overlapVoices = 0;
    bool fileMissing = false;
};

struct HotkeyEntry {
    std::string id;
    std::string action;
    std::string targetId;
    HotkeyCategory category = HotkeyCategory::Global;
    std::string shortcut;
    HotkeyMode mode = HotkeyMode::Toggle;
    bool hasConflict = false;
    std::string conflictWith;
};

struct DriverStatus {
    DriverState state = DriverState::Ready;
    std::string driverName = "tonebus Virtual Audio Cable";
    std::string version = "v0.5.0";
    std::string virtualDeviceName = "Microphone (Tonebus - Voice Changer)";
    std::string virtualRenderName = "Speakers (Tonebus Virtual Out)";
    std::string virtualCaptureName = "Microphone (Tonebus - Voice Changer)";
    bool compatibleCableDetected = false;
    std::string compatibleCableLabel;
    std::vector<std::string> inputDevices;
    std::vector<std::string> monitorDevices;
    std::vector<std::string> fallbackDevices;
    int selectedInputIdx = 0;
    int selectedMonitorIdx = 0;
    int selectedFallbackIdx = 0;
    int sampleRateHz = 48000;
    int bufferSizeSamples = 128;
    float estimatedLatencyMs = 5.3f;
    bool usingFallback = false;
    std::string statusDetail;
    bool audioError = false;
    std::string errorMessage;
    bool startMinimizedToTray = true;
    bool portableMode = false;
    bool autoStartWithOs = false;
    float verifyTimer = 0.0f;
};

struct MeterState {
    float micRms = 0.0f;         // 0.0 to 1.0
    float micPeak = 0.0f;        // 0.0 to 1.0
    float micPeakHold = 0.0f;    // 0.0 to 1.0
    float outRms = 0.0f;         // 0.0 to 1.0
    float outPeak = 0.0f;        // 0.0 to 1.0
    float outPeakHold = 0.0f;    // 0.0 to 1.0
    bool gateOpen = true;
};

struct UiSnapshot {
    NavSection activeNav = NavSection::Voicebox;
    std::string selectedVoiceId;
    std::string activeBoardId;
    std::string selectedClipId;
    std::vector<VoicePreset> voices;
    std::vector<SoundBoard> boards;
    std::vector<SoundClip> clips;
    std::vector<HotkeyEntry> hotkeys;
    DriverStatus driver;
    MeterState meters;
    bool hearMyself = false;
    bool voiceChangerEnabled = true;
    bool hotkeysEnabled = true;
    bool micMuted = false;
    float monitorVolume = 78.0f;
    bool abSlotB = false;
    int conflictCount = 0;
    std::string toastMessage;
    float toastTimer = 0.0f;
    bool testToneActive = false;
    bool showDriverModal = false;
    std::string driverModalMessage;
};

enum class CommandType : uint8_t {
    SetNav = 0,
    SelectVoice,
    RandomizeVoice,
    ToggleFavoriteVoice,
    UpdateVoiceFx,
    ResetVoiceFx,
    DuplicateVoice,
    ToggleAbSlot,

    SelectBoard,
    AddBoard,
    SelectClip,
    TriggerClip,
    StopClip,
    UpdateClipMode,
    UpdateClipVolume,
    DuplicateClip,
    DeleteClip,
    AddSampleClip,
    ImportClipFile,

    SetHotkey,
    ClearHotkey,
    SetHotkeyMode,
    SetHotkeyCaptureActive,

    SetHearMyself,
    SetVoiceChanger,
    SetHotkeysEnabled,
    SetMicMuted,
    SetMonitorVolume,
    StopAll,

    SetInputDevice,
    SetMonitorDevice,
    SetFallbackDevice,
    SetSampleRate,
    SetBufferSize,
    SetDriverAction,
    RefreshDevices,
    DismissDriverModal,
    SetTrayOption,
    TriggerTestTone,
    DismissToast
};

struct Command {
    CommandType type = CommandType::SetNav;
    std::string id;
    std::string text;
    int intVal = 0;
    float floatVal = 0.0f;
    bool boolVal = false;
    FxParams fx{};
};

class IEngine {
public:
    virtual ~IEngine() = default;
    virtual void tick(float dtSeconds) = 0;
    virtual const UiSnapshot& snapshot() const = 0;
    virtual void dispatch(const Command& cmd) = 0;
};

using IAudioEngine = IEngine;

}  // namespace tonebus
