#pragma once

#include "../core/contracts.h"

namespace tonebus {

class MockEngine final : public IAudioEngine {
public:
    MockEngine();
    ~MockEngine() override = default;

    void tick(float dtSeconds) override;
    const UiSnapshot& snapshot() const override { return state_; }
    void dispatch(const Command& cmd) override;

private:
    void seedVoices();
    void seedBoardsAndClips();
    void seedHotkeys();
    void seedDevices();
    void recomputeConflicts();
    void syncHotkeyStrings();
    void showToast(const std::string& msg, float durationSec = 2.6f);
    VoicePreset* findVoice(const std::string& id);
    SoundClip* findClip(const std::string& id);
    HotkeyEntry* findHotkeyById(const std::string& id);
    void upsertTargetHotkey(const std::string& targetId,
                            const std::string& action,
                            HotkeyCategory cat,
                            HotkeyMode mode,
                            const std::string& shortcut);

    UiSnapshot state_{};
    float simTime_ = 0.0f;
    float micPeakHoldTimer_ = 0.0f;
    float outPeakHoldTimer_ = 0.0f;
    float testToneTimer_ = 0.0f;
    int nextRecentOrder_ = 20;
    int nextVoiceSeq_ = 1;
    int nextClipSeq_ = 1;
    int nextBoardSeq_ = 1;
    int nextHotkeySeq_ = 1;
};

}  // namespace tonebus
