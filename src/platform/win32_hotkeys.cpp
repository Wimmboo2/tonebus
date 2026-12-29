#ifdef _WIN32

#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include "win32_hotkeys.h"

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

#include <cctype>
#include <sstream>

namespace tonebus {

Win32Hotkeys::~Win32Hotkeys() {
    clear();
}

bool Win32Hotkeys::parseShortcut(const std::string& shortcut, UINT& outMods, UINT& outVk) {
    outMods = MOD_NOREPEAT;
    outVk = 0;
    if (shortcut.empty()) return false;

    std::stringstream ss(shortcut);
    std::string tok;
    while (std::getline(ss, tok, '+')) {
        while (!tok.empty() && tok.front() == ' ') tok.erase(tok.begin());
        while (!tok.empty() && tok.back() == ' ') tok.pop_back();
        if (tok.empty()) continue;

        std::string lo = tok;
        for (char& c : lo) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        if (lo == "ctrl" || lo == "control") outMods |= MOD_CONTROL;
        else if (lo == "shift") outMods |= MOD_SHIFT;
        else if (lo == "alt") outMods |= MOD_ALT;
        else if (lo == "space") outVk = VK_SPACE;
        else if (lo.size() == 1 && lo[0] >= 'a' && lo[0] <= 'z') {
            outVk = static_cast<UINT>(std::toupper(static_cast<unsigned char>(lo[0])));
        } else if (lo.size() == 1 && lo[0] >= '0' && lo[0] <= '9') {
            outVk = static_cast<UINT>(lo[0]);
        } else if (lo.size() >= 2 && lo[0] == 'f') {
            int fnum = std::atoi(lo.c_str() + 1);
            if (fnum >= 1 && fnum <= 12) outVk = static_cast<UINT>(VK_F1 + (fnum - 1));
        }
    }
    return outVk != 0;
}

void Win32Hotkeys::clear() {
    if (hwnd_) {
        for (const auto& b : active_) {
            UnregisterHotKey(hwnd_, b.id);
        }
    }
    active_.clear();
}

void Win32Hotkeys::sync(const UiSnapshot& snap, bool capturePaused) {
    if (!hwnd_) return;

    const bool shouldDisable = (!snap.hotkeysEnabled || capturePaused);
    std::string sig = shouldDisable ? "OFF|" : "ON|";
    if (!shouldDisable) {
        for (const auto& hk : snap.hotkeys) {
            if (hk.shortcut.empty() || hk.hasConflict) continue;
            sig += hk.id + ":" + hk.shortcut + ":" + hk.targetId + ";";
        }
    }

    if (sig == lastSignature_ && shouldDisable == lastPaused_) return;
    lastSignature_ = sig;
    lastPaused_ = shouldDisable;

    clear();
    if (shouldDisable) return;

    int nextId = 1001;
    for (const auto& hk : snap.hotkeys) {
        if (hk.shortcut.empty() || hk.hasConflict) continue;
        UINT mods = 0, vk = 0;
        if (!parseShortcut(hk.shortcut, mods, vk)) continue;
        const int id = nextId++;
        if (RegisterHotKey(hwnd_, id, mods, vk)) {
            active_.push_back(ActiveBind{id, hk.shortcut, hk.category, hk.targetId});
        }
    }
}

bool Win32Hotkeys::handleWmHotkey(WPARAM hotkeyId, IEngine& engine) {
    const int id = static_cast<int>(hotkeyId);
    for (const auto& b : active_) {
        if (b.id != id) continue;
        const UiSnapshot& snap = engine.snapshot();
        if (b.category == HotkeyCategory::Global) {
            if (b.targetId == "global_vc") {
                Command c; c.type = CommandType::SetVoiceChanger; c.boolVal = !snap.voiceChangerEnabled;
                engine.dispatch(c);
            } else if (b.targetId == "global_hm") {
                Command c; c.type = CommandType::SetHearMyself; c.boolVal = !snap.hearMyself;
                engine.dispatch(c);
            } else if (b.targetId == "global_mute") {
                Command c; c.type = CommandType::SetMicMuted; c.boolVal = !snap.micMuted;
                engine.dispatch(c);
            } else if (b.targetId == "global_stop") {
                Command c; c.type = CommandType::StopAll;
                engine.dispatch(c);
            }
        } else if (b.category == HotkeyCategory::Voice) {
            Command c; c.type = CommandType::SelectVoice; c.id = b.targetId;
            engine.dispatch(c);
        } else if (b.category == HotkeyCategory::Soundboard) {
            Command c; c.type = CommandType::TriggerClip; c.id = b.targetId;
            engine.dispatch(c);
        }
        return true;
    }
    return false;
}

}  // namespace tonebus

#endif
