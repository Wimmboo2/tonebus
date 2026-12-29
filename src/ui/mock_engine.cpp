#include "mock_engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace tonebus {

namespace {

std::string toLowerCopy(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return s;
}

float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

VoicePreset makePreset(const std::string& id,
                       const std::string& name,
                       const std::string& category,
                       PresetIcon icon,
                       AccentTint tint,
                       bool favorite,
                       int recentOrder,
                       const std::string& hotkey,
                       const FxParams& fx) {
    VoicePreset p;
    p.id = id;
    p.name = name;
    p.category = category;
    p.icon = icon;
    p.tint = tint;
    p.favorite = favorite;
    p.recentOrder = recentOrder;
    p.hotkey = hotkey;
    p.fx = fx;
    p.defaults = fx;

    // Provide a sensible alternate B-slot snapshot for immediate A/B compare feel.
    p.fxSlotB = fx;
    p.fxSlotB.eqLowDb = std::clamp(fx.eqLowDb + 2.5f, -12.0f, 12.0f);
    p.fxSlotB.eqHighDb = std::clamp(fx.eqHighDb - 2.0f, -12.0f, 12.0f);
    p.fxSlotB.drive = std::clamp(fx.drive + 18.0f, 0.0f, 100.0f);
    p.fxSlotB.reverbMix = std::clamp(fx.reverbMix + 14.0f, 0.0f, 100.0f);
    p.fxSlotB.modEnabled = true;
    return p;
}

}  // namespace

MockEngine::MockEngine() {
    seedVoices();
    seedBoardsAndClips();
    seedHotkeys();
    seedDevices();

    state_.activeNav = NavSection::Voicebox;
    state_.selectedVoiceId = "radio_cop";
    state_.activeBoardId = "main_board";
    state_.selectedClipId = "clip_airhorn";
    state_.hearMyself = false;
    state_.voiceChangerEnabled = true;
    state_.hotkeysEnabled = true;
    state_.micMuted = false;
    state_.monitorVolume = 78.0f;
    state_.abSlotB = false;

    recomputeConflicts();
    syncHotkeyStrings();
}

void MockEngine::seedVoices() {
    state_.voices.clear();

    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -46.0f; fx.gateReleaseMs = 80.0f;
        fx.pitchEnabled = false; fx.eqEnabled = true; fx.eqLowDb = 1.5f; fx.eqMidDb = 0.0f; fx.eqHighDb = 2.0f;
        fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 82.0f;
        state_.voices.push_back(makePreset("clean", "Clean", "Studio", PresetIcon::CleanMic, AccentTint::Teal, true, 16, "Ctrl+Shift+1", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -38.0f; fx.gateReleaseMs = 70.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -1.5f; fx.formantShift = -14.0f; fx.pitchMix = 92.0f;
        fx.eqEnabled = true; fx.eqLowDb = -6.0f; fx.eqMidDb = 7.5f; fx.eqHighDb = -4.0f;
        fx.modEnabled = true; fx.drive = 46.0f; fx.robotCarrierHz = 0.0f; fx.radioBandpass = 72.0f; fx.bitcrush = 18.0f;
        fx.reverbEnabled = true; fx.reverbSize = 22.0f; fx.reverbDamp = 65.0f; fx.reverbMix = 14.0f;
        fx.masterDryWet = 96.0f; fx.voiceVolume = 86.0f;
        state_.voices.push_back(makePreset("radio_cop", "Radio Cop", "Comms", PresetIcon::RadioBadge, AccentTint::Steel, true, 15, "Ctrl+Shift+2", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -44.0f; fx.gateReleaseMs = 120.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -4.5f; fx.formantShift = -26.0f; fx.pitchMix = 100.0f;
        fx.eqEnabled = true; fx.eqLowDb = 5.5f; fx.eqMidDb = -1.5f; fx.eqHighDb = 1.0f;
        fx.modEnabled = false; fx.drive = 12.0f;
        fx.reverbEnabled = true; fx.reverbSize = 18.0f; fx.reverbDamp = 58.0f; fx.reverbMix = 10.0f;
        fx.voiceVolume = 88.0f;
        state_.voices.push_back(makePreset("deep_warm", "Deep Warm", "Character", PresetIcon::BassWave, AccentTint::Amber, true, 14, "Ctrl+Shift+9", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -40.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = 0.0f; fx.formantShift = -18.0f; fx.pitchMix = 88.0f;
        fx.eqEnabled = true; fx.eqLowDb = -2.0f; fx.eqMidDb = 4.5f; fx.eqHighDb = 2.5f;
        fx.modEnabled = true; fx.drive = 30.0f; fx.robotCarrierHz = 84.0f; fx.radioBandpass = 35.0f; fx.bitcrush = 28.0f;
        fx.reverbEnabled = true; fx.reverbSize = 20.0f; fx.reverbDamp = 42.0f; fx.reverbMix = 16.0f;
        fx.voiceVolume = 84.0f;
        state_.voices.push_back(makePreset("robot", "Robot", "Synth", PresetIcon::RobotHead, AccentTint::Cyan, true, 13, "Ctrl+Shift+3", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -48.0f; fx.gateReleaseMs = 150.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -1.0f; fx.formantShift = -10.0f;
        fx.eqEnabled = true; fx.eqLowDb = 3.0f; fx.eqMidDb = -2.0f; fx.eqHighDb = -3.5f;
        fx.modEnabled = false;
        fx.reverbEnabled = true; fx.reverbSize = 86.0f; fx.reverbDamp = 34.0f; fx.reverbMix = 62.0f;
        fx.voiceVolume = 78.0f;
        state_.voices.push_back(makePreset("cave", "Cave", "Space", PresetIcon::CaveArch, AccentTint::Sage, false, 10, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.pitchEnabled = true; fx.pitchSemitones = 7.5f; fx.formantShift = 48.0f;
        fx.eqEnabled = true; fx.eqLowDb = -5.0f; fx.eqMidDb = 2.0f; fx.eqHighDb = 4.5f;
        fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 76.0f;
        state_.voices.push_back(makePreset("chipmunk", "Chipmunk", "Playful", PresetIcon::Chipmunk, AccentTint::Terracotta, false, 9, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -39.0f;
        fx.pitchEnabled = false;
        fx.eqEnabled = true; fx.eqLowDb = -9.5f; fx.eqMidDb = 8.0f; fx.eqHighDb = -8.0f;
        fx.modEnabled = true; fx.drive = 22.0f; fx.radioBandpass = 85.0f; fx.bitcrush = 8.0f;
        fx.reverbEnabled = false; fx.voiceVolume = 82.0f;
        state_.voices.push_back(makePreset("phone_line", "Phone Line", "Comms", PresetIcon::PhoneHandset, AccentTint::Steel, false, 11, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -50.0f;
        fx.pitchEnabled = false;
        fx.eqEnabled = true; fx.eqLowDb = 2.0f; fx.eqMidDb = 0.5f; fx.eqHighDb = 3.0f;
        fx.modEnabled = false;
        fx.reverbEnabled = true; fx.reverbSize = 95.0f; fx.reverbDamp = 22.0f; fx.reverbMix = 74.0f;
        fx.voiceVolume = 74.0f;
        state_.voices.push_back(makePreset("cathedral", "Cathedral", "Space", PresetIcon::Cathedral, AccentTint::Sage, false, 7, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true;
        fx.pitchEnabled = true; fx.pitchSemitones = 2.0f; fx.formantShift = 10.0f;
        fx.eqEnabled = true; fx.eqLowDb = -3.0f; fx.eqMidDb = 3.5f; fx.eqHighDb = 4.0f;
        fx.modEnabled = true; fx.drive = 38.0f; fx.robotCarrierHz = 42.0f; fx.bitcrush = 78.0f;
        fx.reverbEnabled = false; fx.voiceVolume = 75.0f;
        state_.voices.push_back(makePreset("eight_bit", "8-Bit", "Synth", PresetIcon::PixelBit, AccentTint::Cyan, false, 8, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -56.0f; fx.gateReleaseMs = 140.0f;
        fx.pitchEnabled = false;
        fx.eqEnabled = true; fx.eqLowDb = -10.0f; fx.eqMidDb = 1.5f; fx.eqHighDb = 7.5f;
        fx.modEnabled = false; fx.drive = 6.0f;
        fx.reverbEnabled = true; fx.reverbSize = 36.0f; fx.reverbDamp = 52.0f; fx.reverbMix = 24.0f;
        fx.voiceVolume = 92.0f;
        state_.voices.push_back(makePreset("whisper", "Whisper", "Studio", PresetIcon::WhisperLines, AccentTint::Teal, false, 5, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -35.0f;
        fx.pitchEnabled = false;
        fx.eqEnabled = true; fx.eqLowDb = -8.5f; fx.eqMidDb = 9.5f; fx.eqHighDb = 1.5f;
        fx.modEnabled = true; fx.drive = 68.0f; fx.radioBandpass = 78.0f; fx.bitcrush = 12.0f;
        fx.reverbEnabled = true; fx.reverbSize = 44.0f; fx.reverbDamp = 55.0f; fx.reverbMix = 20.0f;
        fx.voiceVolume = 74.0f;
        state_.voices.push_back(makePreset("megaphone", "Megaphone", "Comms", PresetIcon::Megaphone, AccentTint::Amber, false, 6, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true;
        fx.pitchEnabled = true; fx.pitchSemitones = 10.5f; fx.formantShift = 68.0f;
        fx.eqEnabled = true; fx.eqLowDb = -6.0f; fx.eqMidDb = 1.0f; fx.eqHighDb = 5.5f;
        fx.modEnabled = false; fx.reverbEnabled = false; fx.voiceVolume = 74.0f;
        state_.voices.push_back(makePreset("helium", "Helium", "Playful", PresetIcon::HeliumBalloon, AccentTint::Terracotta, false, 4, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -44.0f; fx.gateReleaseMs = 95.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -1.2f; fx.formantShift = -8.0f; fx.pitchMix = 75.0f;
        fx.eqEnabled = true; fx.eqLowDb = 4.5f; fx.eqMidDb = -1.0f; fx.eqHighDb = 3.8f;
        fx.modEnabled = true; fx.drive = 14.0f; fx.radioBandpass = 0.0f;
        fx.reverbEnabled = true; fx.reverbSize = 12.0f; fx.reverbDamp = 70.0f; fx.reverbMix = 6.0f;
        fx.voiceVolume = 88.0f;
        state_.voices.push_back(makePreset("broadcast", "Broadcast", "Studio", PresetIcon::BroadcastTower, AccentTint::Teal, true, 12, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -36.0f;
        fx.pitchEnabled = false;
        fx.eqEnabled = true; fx.eqLowDb = -11.0f; fx.eqMidDb = 8.5f; fx.eqHighDb = -6.5f;
        fx.modEnabled = true; fx.drive = 54.0f; fx.radioBandpass = 92.0f; fx.bitcrush = 22.0f;
        fx.reverbEnabled = false; fx.voiceVolume = 80.0f;
        state_.voices.push_back(makePreset("walkie", "Walkie", "Comms", PresetIcon::Walkie, AccentTint::Steel, false, 3, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -42.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -8.0f; fx.formantShift = -44.0f;
        fx.eqEnabled = true; fx.eqLowDb = 8.0f; fx.eqMidDb = -3.0f; fx.eqHighDb = -2.0f;
        fx.modEnabled = true; fx.drive = 20.0f;
        fx.reverbEnabled = true; fx.reverbSize = 35.0f; fx.reverbDamp = 60.0f; fx.reverbMix = 18.0f;
        fx.voiceVolume = 84.0f;
        state_.voices.push_back(makePreset("sub_bass", "Sub Bass", "Character", PresetIcon::SubCone, AccentTint::Amber, false, 2, "", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -45.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -0.5f; fx.formantShift = -6.0f;
        fx.eqEnabled = true; fx.eqLowDb = 1.0f; fx.eqMidDb = 3.0f; fx.eqHighDb = -5.5f;
        fx.modEnabled = true; fx.drive = 26.0f; fx.bitcrush = 16.0f;
        fx.reverbEnabled = true; fx.reverbSize = 28.0f; fx.reverbDamp = 74.0f; fx.reverbMix = 15.0f;
        fx.voiceVolume = 82.0f;
        state_.voices.push_back(makePreset("tape_lofi", "Tape Lo-Fi", "Synth", PresetIcon::TapeReel, AccentTint::Sage, false, 1, "", fx));
    }
}

void MockEngine::seedBoardsAndClips() {
    state_.boards = {
        {"main_board", "Main Board"},
        {"gaming", "Gaming"}
    };

    state_.clips = {
        // Main Board (8 clips)
        {"clip_airhorn", "main_board", "Airhorn", "C:/Audio/tonebus/airhorn.wav", ClipIcon::Horn, AccentTint::Amber, ClipPlayMode::Restart, 85.0f, 3.6f, "Ctrl+Shift+3", false, 0.0f, 0},
        {"clip_rimshot", "main_board", "Rimshot", "C:/Audio/tonebus/rimshot.wav", ClipIcon::DrumStick, AccentTint::Teal, ClipPlayMode::Overlap, 80.0f, 2.8f, "Ctrl+Shift+4", false, 0.0f, 0},
        {"clip_applause", "main_board", "Applause", "C:/Audio/tonebus/applause.wav", ClipIcon::HandsClap, AccentTint::Sage, ClipPlayMode::Toggle, 74.0f, 5.2f, "Ctrl+Shift+5", false, 0.0f, 0},
        {"clip_bleep", "main_board", "Censor Bleep", "C:/Audio/tonebus/bleep_1khz.wav", ClipIcon::BleepBar, AccentTint::Terracotta, ClipPlayMode::Restart, 70.0f, 1.8f, "Ctrl+Shift+6", false, 0.0f, 0},
        {"clip_bell", "main_board", "Desk Bell", "C:/Audio/tonebus/desk_bell.wav", ClipIcon::Bell, AccentTint::Cyan, ClipPlayMode::Overlap, 78.0f, 2.2f, "", false, 0.0f, 0},
        {"clip_whoosh", "main_board", "Whoosh", "C:/Audio/tonebus/whoosh_swish.wav", ClipIcon::Whoosh, AccentTint::Steel, ClipPlayMode::Overlap, 76.0f, 1.9f, "", false, 0.0f, 0},
        {"clip_drumroll", "main_board", "Drumroll", "C:/Audio/tonebus/drumroll_long.wav", ClipIcon::Snare, AccentTint::Amber, ClipPlayMode::Toggle, 82.0f, 4.8f, "Ctrl+Shift+7", false, 0.0f, 0},
        {"clip_chime", "main_board", "Alert Chime", "C:/Audio/tonebus/chime_soft.wav", ClipIcon::Chime, AccentTint::Teal, ClipPlayMode::Overlap, 72.0f, 2.4f, "", false, 0.0f, 0},

        // Gaming Board (4 clips)
        {"clip_victory", "gaming", "Victory Fanfare", "C:/Audio/gaming/victory.wav", ClipIcon::Trophy, AccentTint::Amber, ClipPlayMode::Restart, 88.0f, 4.2f, "Alt+1", false, 0.0f, 0},
        {"clip_fail", "gaming", "Mission Fail", "C:/Audio/gaming/mission_fail.wav", ClipIcon::FailCross, AccentTint::Terracotta, ClipPlayMode::Restart, 84.0f, 3.6f, "Alt+2", false, 0.0f, 0},
        {"clip_laser", "gaming", "Laser Zap", "C:/Audio/gaming/laser_zap.wav", ClipIcon::Zap, AccentTint::Cyan, ClipPlayMode::Overlap, 76.0f, 1.6f, "Alt+3", false, 0.0f, 0},
        {"clip_laugh", "gaming", "Squad Laugh", "C:/Audio/gaming/squad_laugh.wav", ClipIcon::LaughWave, AccentTint::Sage, ClipPlayMode::Toggle, 80.0f, 4.0f, "Alt+4", false, 0.0f, 0},
    };
}

void MockEngine::seedHotkeys() {
    state_.hotkeys = {
        {"hk_vc", "Toggle Voice Changer", "global_vc", HotkeyCategory::Global, "Ctrl+Shift+V", HotkeyMode::Toggle, false, ""},
        {"hk_hm", "Toggle Hear Myself", "global_hm", HotkeyCategory::Global, "Ctrl+Shift+H", HotkeyMode::Toggle, false, ""},
        {"hk_mute", "Mute Microphone", "global_mute", HotkeyCategory::Global, "Ctrl+Shift+M", HotkeyMode::Toggle, false, ""},
        {"hk_stop", "Stop All Sounds", "global_stop", HotkeyCategory::Global, "Ctrl+Shift+X", HotkeyMode::Trigger, false, ""},

        {"hk_v_clean", "Clean", "clean", HotkeyCategory::Voice, "Ctrl+Shift+1", HotkeyMode::Toggle, false, ""},
        {"hk_v_radio", "Radio Cop", "radio_cop", HotkeyCategory::Voice, "Ctrl+Shift+2", HotkeyMode::Toggle, false, ""},
        {"hk_v_robot", "Robot", "robot", HotkeyCategory::Voice, "Ctrl+Shift+3", HotkeyMode::Toggle, false, ""},
        {"hk_v_deep", "Deep Warm", "deep_warm", HotkeyCategory::Voice, "Ctrl+Shift+9", HotkeyMode::Toggle, false, ""},

        // Intentional conflict: Airhorn shares Ctrl+Shift+3 with Robot.
        {"hk_c_horn", "Airhorn", "clip_airhorn", HotkeyCategory::Soundboard, "Ctrl+Shift+3", HotkeyMode::Trigger, false, ""},
        {"hk_c_rim", "Rimshot", "clip_rimshot", HotkeyCategory::Soundboard, "Ctrl+Shift+4", HotkeyMode::Trigger, false, ""},
        {"hk_c_app", "Applause", "clip_applause", HotkeyCategory::Soundboard, "Ctrl+Shift+5", HotkeyMode::Toggle, false, ""},
        {"hk_c_bleep", "Censor Bleep", "clip_bleep", HotkeyCategory::Soundboard, "Ctrl+Shift+6", HotkeyMode::Hold, false, ""},
        {"hk_c_drum", "Drumroll", "clip_drumroll", HotkeyCategory::Soundboard, "Ctrl+Shift+7", HotkeyMode::Toggle, false, ""},
        {"hk_c_vic", "Victory Fanfare", "clip_victory", HotkeyCategory::Soundboard, "Alt+1", HotkeyMode::Trigger, false, ""},
        {"hk_c_fail", "Mission Fail", "clip_fail", HotkeyCategory::Soundboard, "Alt+2", HotkeyMode::Trigger, false, ""},
        {"hk_c_laser", "Laser Zap", "clip_laser", HotkeyCategory::Soundboard, "Alt+3", HotkeyMode::Trigger, false, ""},
        {"hk_c_laugh", "Squad Laugh", "clip_laugh", HotkeyCategory::Soundboard, "Alt+4", HotkeyMode::Toggle, false, ""},
    };
}

void MockEngine::seedDevices() {
    state_.driver.state = DriverState::Ready;
    state_.driver.driverName = "tonebus Virtual Audio Cable";
    state_.driver.version = "v0.4.2";
    state_.driver.virtualDeviceName = "Microphone (tonebus Virtual Audio)";
    state_.driver.inputDevices = {
        "Shure MV7 (USB Audio)",
        "Elgato Wave:3 (Condenser)",
        "Realtek Front Panel Mic",
        "Focusrite Scarlett Solo In 1"
    };
    state_.driver.monitorDevices = {
        "Sennheiser HD 560S (DAC)",
        "Sony WH-1000XM5 (Stereo)",
        "Studio Monitors (Line Out)",
        "Realtek Rear Headphones"
    };
    state_.driver.fallbackDevices = {
        "System Default Output",
        "VB-Cable Input (Fallback)",
        "Realtek Digital Output",
        "Null Sink (Silent Monitor)"
    };
    state_.driver.selectedInputIdx = 0;
    state_.driver.selectedMonitorIdx = 0;
    state_.driver.selectedFallbackIdx = 1;
    state_.driver.sampleRateHz = 48000;
    state_.driver.bufferSizeSamples = 128;
    state_.driver.startMinimizedToTray = true;
    state_.driver.portableMode = false;
    state_.driver.autoStartWithOs = true;
}

void MockEngine::recomputeConflicts() {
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
                for (size_t other : kv.second) {
                    if (other != idx) {
                        if (!state_.hotkeys[idx].conflictWith.empty()) {
                            state_.hotkeys[idx].conflictWith += ", ";
                        }
                        state_.hotkeys[idx].conflictWith += state_.hotkeys[other].action;
                    }
                }
                conflicts++;
            }
        }
    }
    state_.conflictCount = conflicts;
}

void MockEngine::syncHotkeyStrings() {
    for (auto& v : state_.voices) {
        v.hotkey.clear();
    }
    for (auto& c : state_.clips) {
        c.hotkey.clear();
    }
    for (const auto& hk : state_.hotkeys) {
        if (hk.category == HotkeyCategory::Voice) {
            if (auto* v = findVoice(hk.targetId)) {
                v->hotkey = hk.shortcut;
            }
        } else if (hk.category == HotkeyCategory::Soundboard) {
            if (auto* c = findClip(hk.targetId)) {
                c->hotkey = hk.shortcut;
            }
        }
    }
}

void MockEngine::showToast(const std::string& msg, float durationSec) {
    state_.toastMessage = msg;
    state_.toastTimer = durationSec;
}

VoicePreset* MockEngine::findVoice(const std::string& id) {
    for (auto& v : state_.voices) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

SoundClip* MockEngine::findClip(const std::string& id) {
    for (auto& c : state_.clips) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

HotkeyEntry* MockEngine::findHotkeyById(const std::string& id) {
    for (auto& hk : state_.hotkeys) {
        if (hk.id == id) return &hk;
    }
    return nullptr;
}

void MockEngine::upsertTargetHotkey(const std::string& targetId,
                                    const std::string& action,
                                    HotkeyCategory cat,
                                    HotkeyMode mode,
                                    const std::string& shortcut) {
    for (auto& hk : state_.hotkeys) {
        if (hk.targetId == targetId) {
            hk.shortcut = shortcut;
            hk.action = action;
            recomputeConflicts();
            syncHotkeyStrings();
            return;
        }
    }
    if (!shortcut.empty()) {
        HotkeyEntry hk;
        hk.id = "hk_dyn_" + std::to_string(nextHotkeySeq_++);
        hk.targetId = targetId;
        hk.action = action;
        hk.category = cat;
        hk.mode = mode;
        hk.shortcut = shortcut;
        state_.hotkeys.push_back(hk);
        recomputeConflicts();
        syncHotkeyStrings();
    }
}

void MockEngine::tick(float dtSeconds) {
    const float dt = std::clamp(dtSeconds, 0.0f, 0.1f);
    simTime_ += dt;

    if (state_.toastTimer > 0.0f) {
        state_.toastTimer = std::max(0.0f, state_.toastTimer - dt);
        if (state_.toastTimer == 0.0f) {
            state_.toastMessage.clear();
        }
    }

    if (state_.driver.verifyTimer > 0.0f) {
        state_.driver.verifyTimer = std::max(0.0f, state_.driver.verifyTimer - dt);
        if (state_.driver.verifyTimer == 0.0f) {
            state_.driver.state = DriverState::Ready;
            showToast("Virtual driver verified and ready");
        }
    }

    if (testToneTimer_ > 0.0f) {
        testToneTimer_ = std::max(0.0f, testToneTimer_ - dt);
    }
    state_.testToneActive = (testToneTimer_ > 0.0f);

    // Advance playing soundboard clips.
    float clipEnergy = 0.0f;
    for (auto& c : state_.clips) {
        if (!c.isPlaying) continue;
        const float dur = std::max(0.5f, c.durationSec);
        c.playProgress += dt / dur;
        if (c.playProgress >= 1.0f) {
            if (c.mode == ClipPlayMode::Toggle) {
                c.playProgress = 0.0f;
                c.isPlaying = false;
                c.overlapVoices = 0;
            } else {
                c.playProgress = 0.0f;
                c.isPlaying = false;
                c.overlapVoices = 0;
            }
        } else {
            const float env = std::sin(c.playProgress * 3.14159265f);
            const float pulse = 0.72f + 0.28f * std::sin(simTime_ * 14.0f + static_cast<float>(c.name.size()));
            const float level = (c.volume / 100.0f) * (0.45f + 0.55f * env) * pulse;
            clipEnergy = std::max(clipEnergy, level * 0.85f);
        }
    }

    // Organic speech-like envelope for live mic metering.
    float micTargetRms = 0.0f;
    float micTargetPeak = 0.0f;
    if (!state_.micMuted) {
        const float cadence = 0.5f + 0.5f * std::sin(simTime_ * 2.1f);
        const float syllable = 0.5f + 0.5f * std::sin(simTime_ * 9.3f + 0.7f * std::sin(simTime_ * 3.7f));
        const float micro = 0.5f + 0.5f * std::sin(simTime_ * 23.0f);
        const float talkGate = cadence > 0.18f ? 1.0f : 0.16f;
        micTargetRms = clamp01((0.12f + 0.36f * syllable * (0.75f + 0.25f * micro)) * talkGate);
        micTargetPeak = clamp01(micTargetRms * (1.28f + 0.22f * micro));
    }

    // Smooth response toward mic levels.
    const float attack = 1.0f - std::exp(-dt * 18.0f);
    const float release = 1.0f - std::exp(-dt * 6.5f);
    state_.meters.micRms += (micTargetRms - state_.meters.micRms) * (micTargetRms > state_.meters.micRms ? attack : release);
    state_.meters.micPeak += (micTargetPeak - state_.meters.micPeak) * (micTargetPeak > state_.meters.micPeak ? attack : release);

    if (state_.meters.micPeak >= state_.meters.micPeakHold) {
        state_.meters.micPeakHold = state_.meters.micPeak;
        micPeakHoldTimer_ = 0.9f;
    } else if (micPeakHoldTimer_ > 0.0f) {
        micPeakHoldTimer_ -= dt;
    } else {
        state_.meters.micPeakHold = std::max(state_.meters.micPeak, state_.meters.micPeakHold - dt * 0.35f);
    }

    // Compute simulated virtual output level reacting to voice changer, drive, volume, clips, and test tone.
    float voiceGain = 1.0f;
    float driveBoost = 0.0f;
    if (const auto* active = findVoice(state_.selectedVoiceId)) {
        const auto& fx = state_.abSlotB ? active->fxSlotB : active->fx;
        voiceGain = fx.voiceVolume / 85.0f;
        driveBoost = (fx.modEnabled ? fx.drive / 100.0f : 0.0f) * 0.18f;
        const float gateDb = fx.gateEnabled ? fx.gateThresholdDb : -72.0f;
        const float micDb = -60.0f + state_.meters.micRms * 58.0f;
        state_.meters.gateOpen = !state_.micMuted && (micDb > gateDb);
    }

    float outTargetRms = 0.0f;
    float outTargetPeak = 0.0f;
    if (state_.voiceChangerEnabled && !state_.micMuted) {
        outTargetRms = state_.meters.micRms * voiceGain * (1.0f + driveBoost);
        outTargetPeak = state_.meters.micPeak * voiceGain * (1.05f + driveBoost);
    } else if (!state_.micMuted) {
        outTargetRms = state_.meters.micRms * 0.92f;
        outTargetPeak = state_.meters.micPeak * 0.92f;
    }

    if (clipEnergy > 0.0f) {
        outTargetRms = std::max(outTargetRms, clipEnergy * 0.85f);
        outTargetPeak = std::max(outTargetPeak, clipEnergy * 1.12f);
    }

    if (state_.testToneActive) {
        const float tone = 0.56f + 0.08f * std::sin(simTime_ * 8.0f);
        outTargetRms = std::max(outTargetRms, tone);
        outTargetPeak = std::max(outTargetPeak, tone * 1.18f);
    }

    outTargetRms = clamp01(outTargetRms);
    outTargetPeak = clamp01(outTargetPeak);

    state_.meters.outRms += (outTargetRms - state_.meters.outRms) * (outTargetRms > state_.meters.outRms ? attack : release);
    state_.meters.outPeak += (outTargetPeak - state_.meters.outPeak) * (outTargetPeak > state_.meters.outPeak ? attack : release);

    if (state_.meters.outPeak >= state_.meters.outPeakHold) {
        state_.meters.outPeakHold = state_.meters.outPeak;
        outPeakHoldTimer_ = 0.9f;
    } else if (outPeakHoldTimer_ > 0.0f) {
        outPeakHoldTimer_ -= dt;
    } else {
        state_.meters.outPeakHold = std::max(state_.meters.outPeak, state_.meters.outPeakHold - dt * 0.35f);
    }
}

void MockEngine::dispatch(const Command& cmd) {
    switch (cmd.type) {
        case CommandType::SetNav:
            state_.activeNav = static_cast<NavSection>(cmd.intVal);
            break;

        case CommandType::SelectVoice:
            if (auto* v = findVoice(cmd.id)) {
                state_.selectedVoiceId = v->id;
                v->recentOrder = nextRecentOrder_++;
                state_.abSlotB = false;
            }
            break;

        case CommandType::RandomizeVoice: {
            if (state_.voices.empty()) break;
            size_t currentIdx = 0;
            for (size_t i = 0; i < state_.voices.size(); ++i) {
                if (state_.voices[i].id == state_.selectedVoiceId) {
                    currentIdx = i;
                    break;
                }
            }
            const size_t step = 3 + (static_cast<size_t>(simTime_ * 17.0f) % std::max<size_t>(1, state_.voices.size() - 1));
            const size_t nextIdx = (currentIdx + step) % state_.voices.size();
            if (nextIdx == currentIdx && state_.voices.size() > 1) {
                state_.selectedVoiceId = state_.voices[(nextIdx + 1) % state_.voices.size()].id;
            } else {
                state_.selectedVoiceId = state_.voices[nextIdx].id;
            }
            if (auto* v = findVoice(state_.selectedVoiceId)) {
                v->recentOrder = nextRecentOrder_++;
                showToast("Switched to " + v->name);
            }
            break;
        }

        case CommandType::ToggleFavoriteVoice:
            if (auto* v = findVoice(cmd.id)) {
                v->favorite = !v->favorite;
            }
            break;

        case CommandType::UpdateVoiceFx:
            if (auto* v = findVoice(cmd.id)) {
                if (state_.abSlotB) {
                    v->fxSlotB = cmd.fx;
                } else {
                    v->fx = cmd.fx;
                }
            }
            break;

        case CommandType::ResetVoiceFx:
            if (auto* v = findVoice(cmd.id)) {
                if (state_.abSlotB) {
                    v->fxSlotB = v->defaults;
                } else {
                    v->fx = v->defaults;
                }
                showToast("Reset " + v->name + " parameters");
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
                showToast("Duplicated " + src->name);
            }
            break;

        case CommandType::ToggleAbSlot:
            state_.abSlotB = cmd.boolVal;
            showToast(state_.abSlotB ? "Comparing FX Slot B" : "Returned to FX Slot A", 1.8f);
            break;

        case CommandType::SelectBoard:
            state_.activeBoardId = cmd.id;
            for (const auto& c : state_.clips) {
                if (c.boardId == cmd.id) {
                    state_.selectedClipId = c.id;
                    break;
                }
            }
            break;

        case CommandType::AddBoard: {
            SoundBoard b;
            b.id = "board_" + std::to_string(nextBoardSeq_++);
            b.name = cmd.text.empty() ? ("Board " + std::to_string(state_.boards.size() + 1)) : cmd.text;
            state_.boards.push_back(b);
            state_.activeBoardId = b.id;
            showToast("Created board " + b.name);
            break;
        }

        case CommandType::SelectClip:
            if (findClip(cmd.id)) {
                state_.selectedClipId = cmd.id;
            }
            break;

        case CommandType::TriggerClip:
            if (auto* c = findClip(cmd.id)) {
                state_.selectedClipId = c->id;
                if (c->mode == ClipPlayMode::Toggle && c->isPlaying) {
                    c->isPlaying = false;
                    c->playProgress = 0.0f;
                    c->overlapVoices = 0;
                } else if (c->mode == ClipPlayMode::Restart) {
                    c->isPlaying = true;
                    c->playProgress = 0.02f;
                    c->overlapVoices = 1;
                } else {
                    c->isPlaying = true;
                    if (c->playProgress >= 0.95f || c->playProgress == 0.0f) {
                        c->playProgress = 0.02f;
                    }
                    c->overlapVoices = std::min(4, c->overlapVoices + 1);
                }
            }
            break;

        case CommandType::StopClip:
            if (auto* c = findClip(cmd.id)) {
                c->isPlaying = false;
                c->playProgress = 0.0f;
                c->overlapVoices = 0;
            }
            break;

        case CommandType::UpdateClipMode:
            if (auto* c = findClip(cmd.id)) {
                c->mode = static_cast<ClipPlayMode>(cmd.intVal);
            }
            break;

        case CommandType::UpdateClipVolume:
            if (auto* c = findClip(cmd.id)) {
                c->volume = std::clamp(cmd.floatVal, 0.0f, 120.0f);
            }
            break;

        case CommandType::DuplicateClip:
            if (auto* src = findClip(cmd.id)) {
                SoundClip copy = *src;
                copy.id = src->id + "_copy_" + std::to_string(nextClipSeq_++);
                copy.name = src->name + " 2";
                copy.hotkey.clear();
                copy.isPlaying = false;
                copy.playProgress = 0.0f;
                state_.clips.push_back(copy);
                state_.selectedClipId = copy.id;
                showToast("Duplicated " + src->name);
            }
            break;

        case CommandType::DeleteClip: {
            auto it = std::remove_if(state_.clips.begin(), state_.clips.end(),
                                     [&](const SoundClip& c) { return c.id == cmd.id; });
            if (it != state_.clips.end()) {
                state_.clips.erase(it, state_.clips.end());
                state_.hotkeys.erase(
                    std::remove_if(state_.hotkeys.begin(), state_.hotkeys.end(),
                                   [&](const HotkeyEntry& h) { return h.targetId == cmd.id; }),
                    state_.hotkeys.end());
                recomputeConflicts();
                syncHotkeyStrings();
                state_.selectedClipId.clear();
                for (const auto& c : state_.clips) {
                    if (c.boardId == state_.activeBoardId) {
                        state_.selectedClipId = c.id;
                        break;
                    }
                }
                showToast("Clip removed");
            }
            break;
        }

        case CommandType::AddSampleClip: {
            SoundClip c;
            c.id = "clip_new_" + std::to_string(nextClipSeq_++);
            c.boardId = state_.activeBoardId;
            c.name = cmd.text.empty() ? ("New Clip " + std::to_string(nextClipSeq_ - 1)) : cmd.text;
            c.filePath = "C:/Audio/tonebus/sample_" + std::to_string(nextClipSeq_ - 1) + ".wav";
            c.icon = static_cast<ClipIcon>((nextClipSeq_) % 12);
            c.tint = static_cast<AccentTint>((nextClipSeq_) % 6);
            c.mode = ClipPlayMode::Overlap;
            c.volume = 80.0f;
            c.durationSec = 2.6f;
            state_.clips.push_back(c);
            state_.selectedClipId = c.id;
            showToast("Added " + c.name + " (mock clip)");
            break;
        }

        case CommandType::SetHotkey: {
            if (!cmd.id.empty() && cmd.id.rfind("hk_", 0) == 0) {
                if (auto* hk = findHotkeyById(cmd.id)) {
                    hk->shortcut = cmd.text;
                    recomputeConflicts();
                    syncHotkeyStrings();
                }
            } else {
                const auto cat = static_cast<HotkeyCategory>(cmd.intVal);
                std::string label = cmd.id;
                if (cat == HotkeyCategory::Voice) {
                    if (auto* v = findVoice(cmd.id)) label = v->name;
                } else if (cat == HotkeyCategory::Soundboard) {
                    if (auto* c = findClip(cmd.id)) label = c->name;
                }
                upsertTargetHotkey(cmd.id, label, cat,
                                   cat == HotkeyCategory::Soundboard ? HotkeyMode::Trigger : HotkeyMode::Toggle,
                                   cmd.text);
            }
            showToast(cmd.text.empty() ? "Hotkey cleared" : ("Bound " + cmd.text));
            break;
        }

        case CommandType::ClearHotkey:
            if (auto* hk = findHotkeyById(cmd.id)) {
                hk->shortcut.clear();
                recomputeConflicts();
                syncHotkeyStrings();
            } else {
                upsertTargetHotkey(cmd.id, "", HotkeyCategory::Voice, HotkeyMode::Toggle, "");
            }
            showToast("Hotkey cleared");
            break;

        case CommandType::SetHotkeyMode:
            if (auto* hk = findHotkeyById(cmd.id)) {
                hk->mode = static_cast<HotkeyMode>(cmd.intVal);
            }
            break;

        case CommandType::SetHearMyself:
            state_.hearMyself = cmd.boolVal;
            break;

        case CommandType::SetVoiceChanger:
            state_.voiceChangerEnabled = cmd.boolVal;
            break;

        case CommandType::SetHotkeysEnabled:
            state_.hotkeysEnabled = cmd.boolVal;
            break;

        case CommandType::SetMicMuted:
            state_.micMuted = cmd.boolVal;
            break;

        case CommandType::SetMonitorVolume:
            state_.monitorVolume = std::clamp(cmd.floatVal, 0.0f, 100.0f);
            break;

        case CommandType::StopAll:
            for (auto& c : state_.clips) {
                c.isPlaying = false;
                c.playProgress = 0.0f;
                c.overlapVoices = 0;
            }
            testToneTimer_ = 0.0f;
            showToast("Stopped all active audio", 2.0f);
            break;

        case CommandType::SetInputDevice:
            state_.driver.selectedInputIdx = std::clamp(cmd.intVal, 0, std::max(0, static_cast<int>(state_.driver.inputDevices.size()) - 1));
            break;

        case CommandType::SetMonitorDevice:
            state_.driver.selectedMonitorIdx = std::clamp(cmd.intVal, 0, std::max(0, static_cast<int>(state_.driver.monitorDevices.size()) - 1));
            break;

        case CommandType::SetFallbackDevice:
            state_.driver.selectedFallbackIdx = std::clamp(cmd.intVal, 0, std::max(0, static_cast<int>(state_.driver.fallbackDevices.size()) - 1));
            break;

        case CommandType::SetSampleRate:
            state_.driver.sampleRateHz = cmd.intVal;
            break;

        case CommandType::SetBufferSize:
            state_.driver.bufferSizeSamples = cmd.intVal;
            break;

        case CommandType::SetDriverAction:
            if (cmd.id == "install" || cmd.id == "repair") {
                state_.driver.state = DriverState::Ready;
                state_.driver.verifyTimer = 1.0f;
                showToast(cmd.id == "install" ? "Installing virtual driver..." : "Repairing virtual driver...");
            } else if (cmd.id == "verify") {
                state_.driver.verifyTimer = 0.9f;
                showToast("Checking driver audio endpoint...");
            }
            break;

        case CommandType::SetTrayOption:
            if (cmd.id == "tray") state_.driver.startMinimizedToTray = cmd.boolVal;
            else if (cmd.id == "portable") state_.driver.portableMode = cmd.boolVal;
            else if (cmd.id == "autostart") state_.driver.autoStartWithOs = cmd.boolVal;
            break;

        case CommandType::TriggerTestTone:
            testToneTimer_ = 1.6f;
            showToast("Playing 440 Hz monitor test tone", 1.8f);
            break;

        case CommandType::DismissToast:
            state_.toastMessage.clear();
            state_.toastTimer = 0.0f;
            break;

        case CommandType::ImportClipFile:
            showToast("Imported clip (mock)");
            break;

        case CommandType::SetHotkeyCaptureActive:
            break;

        case CommandType::RefreshDevices:
            showToast("Audio devices refreshed");
            break;

        case CommandType::DismissDriverModal:
            state_.showDriverModal = false;
            break;
    }
}

}  // namespace tonebus
