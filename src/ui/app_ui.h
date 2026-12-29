#pragma once

#include <functional>
#include <string>
#include "../core/contracts.h"
#include "theme.h"

namespace tonebus {

struct WindowCallbacks {
    std::function<void()> onMinimize;
    std::function<void()> onToggleMaximize;
    std::function<void()> onClose;
    std::function<void()> onBeginDrag;
    std::function<void()> onAddClip;
    std::function<void(bool)> onHotkeyCaptureChanged;
    std::function<void(bool deleteBinaries)> onRequestFullUninstall;
    bool isMaximized = false;
};

class AppUI {
public:
    AppUI(IAudioEngine& engine, const ThemeFonts& fonts);

    void setWindowCallbacks(WindowCallbacks cbs) { windowCbs_ = std::move(cbs); }
    void openUninstallModal() { showUninstallModal_ = true; }
    void render();

private:
    void renderTopBar(const UiSnapshot& snap, float w);
    void renderNavRail(const UiSnapshot& snap, float h);
    void renderBottomBar(const UiSnapshot& snap, float w);

    void renderVoiceboxView(const UiSnapshot& snap, float w, float h);
    void renderVoiceInspector(const UiSnapshot& snap, float w, float h);

    void renderSoundboardView(const UiSnapshot& snap, float w, float h);
    void renderClipInspector(const UiSnapshot& snap, float w, float h);

    void renderFxRackView(const UiSnapshot& snap, float w, float h);
    void renderHotkeysView(const UiSnapshot& snap, float w, float h);
    void renderAudioSetupView(const UiSnapshot& snap, float w, float h);

    void renderModals(const UiSnapshot& snap);
    void renderToast(const UiSnapshot& snap, float winW, float winH);

    void openHotkeyModal(const std::string& targetOrHotkeyId,
                         const std::string& label,
                         HotkeyCategory category,
                         const std::string& currentShortcut,
                         bool isExistingHotkeyId);

    const VoicePreset* findVoice(const UiSnapshot& snap, const std::string& id) const;
    const SoundClip* findClip(const UiSnapshot& snap, const std::string& id) const;
    std::string capturePressedCombo() const;

    IAudioEngine& engine_;
    ThemeFonts fonts_;
    WindowCallbacks windowCbs_{};

    bool railExpanded_ = false;
    float railWidthAnim_ = metrics::kRailCollapsedW;

    // Voicebox view local UI state
    char voiceSearch_[96]{};
    int voiceFilterIdx_ = 0;  // 0 = All, 1 = Favorites
    int voiceSortIdx_ = 0;    // 0 = A-Z, 1 = Recent

    // Soundboard view local UI state
    char clipSearch_[96]{};

    // Hotkeys view local UI state
    char hotkeySearch_[96]{};
    int hotkeyFilterIdx_ = 0;  // 0 = All, 1 = Global, 2 = Voice, 3 = Soundboard

    // Hotkey capture modal state
    bool showHotkeyModal_ = false;
    std::string hkModalId_;
    std::string hkModalLabel_;
    HotkeyCategory hkModalCat_ = HotkeyCategory::Voice;
    std::string hkModalCaptured_;
    bool hkModalIsEntryId_ = false;
    bool hkModalWasOpen_ = false;

    // Add Board modal state
    bool showAddBoardModal_ = false;
    char newBoardName_[64]{};

    // Full zero-trace uninstall modal state
    bool showUninstallModal_ = false;
    bool uninstallDeleteBinaries_ = true;
};

}  // namespace tonebus
