#pragma once

#include <algorithm>
#include <vector>
#include "contracts.h"

namespace tonebus::factory {

inline VoicePreset makePreset(const std::string& id,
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

    p.fxSlotB = fx;
    p.fxSlotB.eqLowDb = std::clamp(fx.eqLowDb + 2.5f, -12.0f, 12.0f);
    p.fxSlotB.eqHighDb = std::clamp(fx.eqHighDb - 2.0f, -12.0f, 12.0f);
    p.fxSlotB.drive = std::clamp(fx.drive + 18.0f, 0.0f, 100.0f);
    p.fxSlotB.reverbMix = std::clamp(fx.reverbMix + 14.0f, 0.0f, 100.0f);
    p.fxSlotB.modEnabled = true;
    return p;
}

inline std::vector<VoicePreset> createFactoryVoices() {
    std::vector<VoicePreset> v;
    v.reserve(16);
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -46.0f; fx.gateReleaseMs = 80.0f;
        fx.eqLowDb = 1.5f; fx.eqMidDb = 0.0f; fx.eqHighDb = 2.0f; fx.voiceVolume = 82.0f;
        v.push_back(makePreset("clean", "Clean", "Studio", PresetIcon::CleanMic, AccentTint::Teal, true, 16, "Ctrl+Shift+1", fx));
    }
    {
        FxParams fx;
        fx.gateEnabled = true; fx.gateThresholdDb = -38.0f; fx.gateReleaseMs = 70.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -1.5f; fx.formantShift = -14.0f; fx.pitchMix = 92.0f;
        fx.eqEnabled = true; fx.eqLowDb = -6.0f; fx.eqMidDb = 7.5f; fx.eqHighDb = -4.0f;
        fx.modEnabled = true; fx.drive = 46.0f; fx.robotCarrierHz = 0.0f; fx.radioBandpass = 72.0f; fx.bitcrush = 18.0f;
        fx.reverbEnabled = true; fx.reverbSize = 22.0f; fx.reverbDamp = 65.0f; fx.reverbMix = 14.0f;
        fx.masterDryWet = 96.0f; fx.voiceVolume = 86.0f;
        v.push_back(makePreset("radio_cop", "Radio Cop", "Comms", PresetIcon::RadioBadge, AccentTint::Steel, true, 15, "Ctrl+Shift+2", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -44.0f; fx.gateReleaseMs = 120.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -4.5f; fx.formantShift = -26.0f;
        fx.eqLowDb = 5.5f; fx.eqMidDb = -1.5f; fx.eqHighDb = 1.0f; fx.drive = 12.0f;
        fx.reverbEnabled = true; fx.reverbSize = 18.0f; fx.reverbDamp = 58.0f; fx.reverbMix = 10.0f; fx.voiceVolume = 88.0f;
        v.push_back(makePreset("deep_warm", "Deep Warm", "Character", PresetIcon::BassWave, AccentTint::Amber, true, 14, "Ctrl+Shift+9", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -40.0f;
        fx.pitchEnabled = true; fx.formantShift = -18.0f; fx.pitchMix = 88.0f;
        fx.eqLowDb = -2.0f; fx.eqMidDb = 4.5f; fx.eqHighDb = 2.5f;
        fx.modEnabled = true; fx.drive = 30.0f; fx.robotCarrierHz = 84.0f; fx.radioBandpass = 35.0f; fx.bitcrush = 28.0f;
        fx.reverbEnabled = true; fx.reverbSize = 20.0f; fx.reverbDamp = 42.0f; fx.reverbMix = 16.0f; fx.voiceVolume = 84.0f;
        v.push_back(makePreset("robot", "Robot", "Synth", PresetIcon::RobotHead, AccentTint::Cyan, true, 13, "Ctrl+Shift+3", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -48.0f; fx.gateReleaseMs = 150.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -1.0f; fx.formantShift = -10.0f;
        fx.eqLowDb = 3.0f; fx.eqMidDb = -2.0f; fx.eqHighDb = -3.5f;
        fx.reverbEnabled = true; fx.reverbSize = 86.0f; fx.reverbDamp = 34.0f; fx.reverbMix = 62.0f; fx.voiceVolume = 78.0f;
        v.push_back(makePreset("cave", "Cave", "Space", PresetIcon::CaveArch, AccentTint::Sage, false, 10, "", fx));
    }
    {
        FxParams fx;
        fx.pitchEnabled = true; fx.pitchSemitones = 7.5f; fx.formantShift = 48.0f;
        fx.eqLowDb = -5.0f; fx.eqMidDb = 2.0f; fx.eqHighDb = 4.5f; fx.voiceVolume = 76.0f;
        v.push_back(makePreset("chipmunk", "Chipmunk", "Playful", PresetIcon::Chipmunk, AccentTint::Terracotta, false, 9, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -39.0f;
        fx.eqLowDb = -9.5f; fx.eqMidDb = 8.0f; fx.eqHighDb = -8.0f;
        fx.modEnabled = true; fx.drive = 22.0f; fx.radioBandpass = 85.0f; fx.bitcrush = 8.0f; fx.voiceVolume = 82.0f;
        v.push_back(makePreset("phone_line", "Phone Line", "Comms", PresetIcon::PhoneHandset, AccentTint::Steel, false, 11, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -50.0f;
        fx.eqLowDb = 2.0f; fx.eqMidDb = 0.5f; fx.eqHighDb = 3.0f;
        fx.reverbEnabled = true; fx.reverbSize = 95.0f; fx.reverbDamp = 22.0f; fx.reverbMix = 74.0f; fx.voiceVolume = 74.0f;
        v.push_back(makePreset("cathedral", "Cathedral", "Space", PresetIcon::Cathedral, AccentTint::Sage, false, 7, "", fx));
    }
    {
        FxParams fx;
        fx.pitchEnabled = true; fx.pitchSemitones = 2.0f; fx.formantShift = 10.0f;
        fx.eqLowDb = -3.0f; fx.eqMidDb = 3.5f; fx.eqHighDb = 4.0f;
        fx.modEnabled = true; fx.drive = 38.0f; fx.robotCarrierHz = 42.0f; fx.bitcrush = 78.0f; fx.voiceVolume = 75.0f;
        v.push_back(makePreset("eight_bit", "8-Bit", "Synth", PresetIcon::PixelBit, AccentTint::Cyan, false, 8, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -56.0f; fx.gateReleaseMs = 140.0f;
        fx.eqLowDb = -10.0f; fx.eqMidDb = 1.5f; fx.eqHighDb = 7.5f; fx.drive = 6.0f;
        fx.reverbEnabled = true; fx.reverbSize = 36.0f; fx.reverbDamp = 52.0f; fx.reverbMix = 24.0f; fx.voiceVolume = 92.0f;
        v.push_back(makePreset("whisper", "Whisper", "Studio", PresetIcon::WhisperLines, AccentTint::Teal, false, 5, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -35.0f;
        fx.eqLowDb = -8.5f; fx.eqMidDb = 9.5f; fx.eqHighDb = 1.5f;
        fx.modEnabled = true; fx.drive = 68.0f; fx.radioBandpass = 78.0f; fx.bitcrush = 12.0f;
        fx.reverbEnabled = true; fx.reverbSize = 44.0f; fx.reverbDamp = 55.0f; fx.reverbMix = 20.0f; fx.voiceVolume = 74.0f;
        v.push_back(makePreset("megaphone", "Megaphone", "Comms", PresetIcon::Megaphone, AccentTint::Amber, false, 6, "", fx));
    }
    {
        FxParams fx;
        fx.pitchEnabled = true; fx.pitchSemitones = 10.5f; fx.formantShift = 68.0f;
        fx.eqLowDb = -6.0f; fx.eqMidDb = 1.0f; fx.eqHighDb = 5.5f; fx.voiceVolume = 74.0f;
        v.push_back(makePreset("helium", "Helium", "Playful", PresetIcon::HeliumBalloon, AccentTint::Terracotta, false, 4, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -44.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -1.2f; fx.formantShift = -8.0f; fx.pitchMix = 75.0f;
        fx.eqLowDb = 4.5f; fx.eqMidDb = -1.0f; fx.eqHighDb = 3.8f;
        fx.modEnabled = true; fx.drive = 14.0f;
        fx.reverbEnabled = true; fx.reverbSize = 12.0f; fx.reverbDamp = 70.0f; fx.reverbMix = 6.0f; fx.voiceVolume = 88.0f;
        v.push_back(makePreset("broadcast", "Broadcast", "Studio", PresetIcon::BroadcastTower, AccentTint::Teal, true, 12, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -36.0f;
        fx.eqLowDb = -11.0f; fx.eqMidDb = 8.5f; fx.eqHighDb = -6.5f;
        fx.modEnabled = true; fx.drive = 54.0f; fx.radioBandpass = 92.0f; fx.bitcrush = 22.0f; fx.voiceVolume = 80.0f;
        v.push_back(makePreset("walkie", "Walkie", "Comms", PresetIcon::Walkie, AccentTint::Steel, false, 3, "", fx));
    }
    {
        FxParams fx;
        fx.pitchEnabled = true; fx.pitchSemitones = -8.0f; fx.formantShift = -44.0f;
        fx.eqLowDb = 8.0f; fx.eqMidDb = -3.0f; fx.eqHighDb = -2.0f;
        fx.modEnabled = true; fx.drive = 20.0f;
        fx.reverbEnabled = true; fx.reverbSize = 35.0f; fx.reverbDamp = 60.0f; fx.reverbMix = 18.0f; fx.voiceVolume = 84.0f;
        v.push_back(makePreset("sub_bass", "Sub Bass", "Character", PresetIcon::SubCone, AccentTint::Amber, false, 2, "", fx));
    }
    {
        FxParams fx;
        fx.gateThresholdDb = -45.0f;
        fx.pitchEnabled = true; fx.pitchSemitones = -0.5f; fx.formantShift = -6.0f;
        fx.eqLowDb = 1.0f; fx.eqMidDb = 3.0f; fx.eqHighDb = -5.5f;
        fx.modEnabled = true; fx.drive = 26.0f; fx.bitcrush = 16.0f;
        fx.reverbEnabled = true; fx.reverbSize = 28.0f; fx.reverbDamp = 74.0f; fx.reverbMix = 15.0f; fx.voiceVolume = 82.0f;
        v.push_back(makePreset("tape_lofi", "Tape Lo-Fi", "Synth", PresetIcon::TapeReel, AccentTint::Sage, false, 1, "", fx));
    }
    return v;
}

inline std::vector<SoundBoard> createFactoryBoards() {
    return {
        {"main_board", "Main Board"},
        {"gaming", "Gaming"}
    };
}

inline std::vector<HotkeyEntry> createFactoryGlobalHotkeys() {
    return {
        {"hk_vc", "Toggle Voice Changer", "global_vc", HotkeyCategory::Global, "Ctrl+Shift+V", HotkeyMode::Toggle, false, ""},
        {"hk_hm", "Toggle Hear Myself", "global_hm", HotkeyCategory::Global, "Ctrl+Shift+H", HotkeyMode::Toggle, false, ""},
        {"hk_mute", "Mute Microphone", "global_mute", HotkeyCategory::Global, "Ctrl+Shift+M", HotkeyMode::Toggle, false, ""},
        {"hk_stop", "Stop All Sounds", "global_stop", HotkeyCategory::Global, "Ctrl+Shift+X", HotkeyMode::Trigger, false, ""},
    };
}

}  // namespace tonebus::factory
