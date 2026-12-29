#pragma once

#ifdef _WIN32

#include <windows.h>
#include <string>
#include <vector>
#include "../core/contracts.h"

namespace tonebus {

// Manages real Win32 RegisterHotKey / UnregisterHotKey bindings synchronized with UiSnapshot.
class Win32Hotkeys {
public:
    Win32Hotkeys() = default;
    ~Win32Hotkeys();

    void attachWindow(HWND hwnd) { hwnd_ = hwnd; }

    // Call once per frame with latest snapshot and capture-modal pause flag.
    void sync(const UiSnapshot& snap, bool capturePaused);

    // Unregisters every hotkey immediately (e.g. during modal capture or shutdown).
    void clear();

    // Dispatches WM_HOTKEY messages to IEngine.
    bool handleWmHotkey(WPARAM hotkeyId, IEngine& engine);

    static bool parseShortcut(const std::string& shortcut, UINT& outMods, UINT& outVk);

private:
    struct ActiveBind {
        int id = 0;
        std::string shortcut;
        HotkeyCategory category = HotkeyCategory::Global;
        std::string targetId;
    };

    HWND hwnd_ = nullptr;
    std::vector<ActiveBind> active_;
    std::string lastSignature_;
    bool lastPaused_ = false;
};

}  // namespace tonebus

#endif
