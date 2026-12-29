#include "app_ui.h"

#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "icons.h"
#include "widgets.h"

namespace tonebus {

using colors::withAlpha;

namespace {

bool containsInsensitive(const std::string& haystack, const char* needle) {
    if (!needle || needle[0] == '\0') return true;
    auto lower = [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
    };
    std::string h;
    h.reserve(haystack.size());
    for (unsigned char c : haystack) h.push_back(lower(c));
    std::string n;
    for (const char* p = needle; *p; ++p) n.push_back(lower(static_cast<unsigned char>(*p)));
    return h.find(n) != std::string::npos;
}

bool equalsInsensitive(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        const char la = (ca >= 'A' && ca <= 'Z') ? static_cast<char>(ca - 'A' + 'a') : static_cast<char>(ca);
        const char lb = (cb >= 'A' && cb <= 'Z') ? static_cast<char>(cb - 'A' + 'a') : static_cast<char>(cb);
        if (la != lb) return false;
    }
    return true;
}

std::string upperExtensionLabel(const std::string& path) {
    const auto dot = path.find_last_of('.');
    const auto sep = path.find_last_of("/\\");
    if (dot == std::string::npos || (sep != std::string::npos && dot < sep) || dot + 1 >= path.size()) {
        return "AUDIO";
    }
    std::string ext = path.substr(dot + 1);
    if (ext.size() > 6) ext.resize(6);
    for (char& c : ext) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return ext.empty() ? "AUDIO" : ext;
}

const char* categoryLabel(HotkeyCategory cat) {
    switch (cat) {
        case HotkeyCategory::Global:     return "Global";
        case HotkeyCategory::Voice:      return "Voice";
        case HotkeyCategory::Soundboard: return "Soundboard";
    }
    return "Global";
}

const char* hotkeyModeLabel(HotkeyMode m) {
    switch (m) {
        case HotkeyMode::Toggle:  return "Toggle";
        case HotkeyMode::Hold:    return "Hold";
        case HotkeyMode::Trigger: return "Trigger";
    }
    return "Toggle";
}

void drawHairlineH(ImDrawList* dl, float x0, float x1, float y, ImU32 col = colors::kHairline) {
    dl->AddLine(ImVec2(x0, std::floor(y) + 0.5f), ImVec2(x1, std::floor(y) + 0.5f), col, 1.0f);
}

void drawHairlineV(ImDrawList* dl, float x, float y0, float y1, ImU32 col = colors::kHairline) {
    dl->AddLine(ImVec2(std::floor(x) + 0.5f, y0), ImVec2(std::floor(x) + 0.5f, y1), col, 1.0f);
}

void drawSectionRule(ImDrawList* dl,
                     const ThemeFonts& fonts,
                     ImVec2 pos,
                     float width,
                     const char* text,
                     const char* rightText = nullptr,
                     ImU32 rightColor = colors::kTextMuted,
                     bool rightMono = false) {
    const ImVec2 sz = widgets::measureText(fonts.uiLabel, 11.0f, text);
    widgets::drawTextLeft(dl, fonts.uiLabel, 11.0f, pos, colors::kTextMuted, text);
    if (rightText && rightText[0]) {
        widgets::drawTextRight(dl,
                               rightMono ? fonts.monoSmall : fonts.uiSmall,
                               11.0f,
                               ImVec2(pos.x + width, pos.y + sz.y * 0.5f),
                               rightColor,
                               rightText);
    }
    drawHairlineH(dl, pos.x, pos.x + width, pos.y + sz.y + 8.0f, colors::kHairline);
}

}  // namespace

AppUI::AppUI(IAudioEngine& engine, const ThemeFonts& fonts)
    : engine_(engine), fonts_(fonts) {}

const VoicePreset* AppUI::findVoice(const UiSnapshot& snap, const std::string& id) const {
    for (const auto& v : snap.voices) {
        if (v.id == id) return &v;
    }
    return snap.voices.empty() ? nullptr : &snap.voices.front();
}

const SoundClip* AppUI::findClip(const UiSnapshot& snap, const std::string& id) const {
    for (const auto& c : snap.clips) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

void AppUI::openHotkeyModal(const std::string& targetOrHotkeyId,
                            const std::string& label,
                            HotkeyCategory category,
                            const std::string& currentShortcut,
                            bool isExistingHotkeyId) {
    hkModalId_ = targetOrHotkeyId;
    hkModalLabel_ = label;
    hkModalCat_ = category;
    hkModalCaptured_ = currentShortcut;
    hkModalIsEntryId_ = isExistingHotkeyId;
    showHotkeyModal_ = true;
}

std::string AppUI::capturePressedCombo() const {
    const ImGuiIO& io = ImGui::GetIO();
    auto keyNameFor = [](ImGuiKey key) -> const char* {
        if (key >= ImGuiKey_A && key <= ImGuiKey_Z) {
            static const char* letters[] = {
                "A","B","C","D","E","F","G","H","I","J","K","L","M",
                "N","O","P","Q","R","S","T","U","V","W","X","Y","Z"
            };
            return letters[key - ImGuiKey_A];
        }
        if (key >= ImGuiKey_0 && key <= ImGuiKey_9) {
            static const char* digits[] = {"0","1","2","3","4","5","6","7","8","9"};
            return digits[key - ImGuiKey_0];
        }
        if (key >= ImGuiKey_F1 && key <= ImGuiKey_F12) {
            static const char* fkeys[] = {"F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12"};
            return fkeys[key - ImGuiKey_F1];
        }
        if (key == ImGuiKey_Space) return "Space";
        return nullptr;
    };

    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
        const auto key = static_cast<ImGuiKey>(k);
        if (key == ImGuiKey_LeftCtrl || key == ImGuiKey_RightCtrl ||
            key == ImGuiKey_LeftShift || key == ImGuiKey_RightShift ||
            key == ImGuiKey_LeftAlt || key == ImGuiKey_RightAlt ||
            key == ImGuiKey_LeftSuper || key == ImGuiKey_RightSuper ||
            key == ImGuiKey_Escape || key == ImGuiKey_Enter ||
            key == ImGuiKey_Backspace || key == ImGuiKey_Tab) {
            continue;
        }
        if (ImGui::IsKeyPressed(key, false)) {
            if (const char* name = keyNameFor(key)) {
                std::string combo;
                if (io.KeyCtrl) combo += "Ctrl+";
                if (io.KeyShift) combo += "Shift+";
                if (io.KeyAlt) combo += "Alt+";
                combo += name;
                return combo;
            }
        }
    }
    return {};
}

void AppUI::render() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float winW = vp->WorkSize.x;
    const float winH = vp->WorkSize.y;

    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    constexpr ImGuiWindowFlags kRootFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::Begin("##tonebus_root", nullptr, kRootFlags);
    const UiSnapshot& snap = engine_.snapshot();

    const float targetRailW = railExpanded_ ? metrics::kRailExpandedW : metrics::kRailCollapsedW;
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
    railWidthAnim_ += (targetRailW - railWidthAnim_) * (1.0f - std::exp(-dt * 20.0f));
    if (std::fabs(railWidthAnim_ - targetRailW) < 0.5f) {
        railWidthAnim_ = targetRailW;
    }

    const float bodyH = std::max(200.0f, winH - metrics::kTopBarH - metrics::kBottomBarH);
    const float bodyW = std::max(300.0f, winW - railWidthAnim_);

    renderTopBar(snap, winW);

    ImGui::SetCursorPos(ImVec2(0.0f, metrics::kTopBarH));
    renderNavRail(snap, bodyH);

    ImGui::SetCursorPos(ImVec2(railWidthAnim_, metrics::kTopBarH));
    ImGui::BeginChild("##workspace", ImVec2(bodyW, bodyH), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    switch (snap.activeNav) {
        case NavSection::Voicebox:   renderVoiceboxView(snap, bodyW, bodyH); break;
        case NavSection::Soundboard: renderSoundboardView(snap, bodyW, bodyH); break;
        case NavSection::FxRack:     renderFxRackView(snap, bodyW, bodyH); break;
        case NavSection::Hotkeys:    renderHotkeysView(snap, bodyW, bodyH); break;
        case NavSection::AudioSetup: renderAudioSetupView(snap, bodyW, bodyH); break;
    }
    ImGui::EndChild();

    ImGui::SetCursorPos(ImVec2(0.0f, winH - metrics::kBottomBarH));
    renderBottomBar(snap, winW);

    renderModals(snap);
    renderToast(snap, winW, winH);

    ImDrawList* fg = ImGui::GetForegroundDrawList();
    fg->AddRect(vp->WorkPos, ImVec2(vp->WorkPos.x + winW, vp->WorkPos.y + winH), colors::kHairline, 0.0f, 0, 1.0f);

    ImGui::End();
}

void AppUI::renderTopBar(const UiSnapshot& snap, float w) {
    ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("##topbar", ImVec2(w, metrics::kTopBarH), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + metrics::kTopBarH), colors::kTopBarBg);
    drawHairlineH(dl, p.x, p.x + w, p.y + metrics::kTopBarH - 1.0f, colors::kHairline);

    // Left: minimal geometric bus mark + lowercase tonebus wordmark (no mock badge)
    icons::drawUiIcon(dl, icons::UiIcon::TonebusMark, ImVec2(p.x + 27.0f, p.y + metrics::kTopBarH * 0.5f), 17.0f, colors::kCyan, 1.7f);
    const ImVec2 wmSz = widgets::measureText(fonts_.uiTitle, 14.0f, "tonebus");
    widgets::drawTextLeft(dl, fonts_.uiTitle, 14.0f,
                          ImVec2(p.x + 42.0f, p.y + (metrics::kTopBarH - wmSz.y) * 0.5f - 0.5f),
                          colors::kTextPrimary, "tonebus");

    // Center: subtle minimalist waveform emblem (no active preset pill)
    icons::drawUiIcon(dl, icons::UiIcon::WaveformEmblem,
                      ImVec2(p.x + w * 0.5f, p.y + metrics::kTopBarH * 0.5f),
                      18.0f, IM_COL32(0x52, 0x52, 0x52, 0xff), 1.6f);

    // Right: window controls + minimal plain-text driver status (NO pill, NO border)
    float rx = w - 6.0f;
    rx -= 30.0f;
    ImGui::SetCursorPos(ImVec2(rx, 4.0f));
    if (widgets::iconButton("##win_close", ImVec2(28.0f, 28.0f), icons::UiIcon::Close, colors::kTextMuted, false, "Close")) {
        if (windowCbs_.onClose) windowCbs_.onClose();
    }
    rx -= 30.0f;
    ImGui::SetCursorPos(ImVec2(rx, 4.0f));
    if (widgets::iconButton("##win_max", ImVec2(28.0f, 28.0f), icons::UiIcon::Maximize, colors::kTextMuted, false, "Maximize")) {
        if (windowCbs_.onToggleMaximize) windowCbs_.onToggleMaximize();
    }
    rx -= 30.0f;
    ImGui::SetCursorPos(ImVec2(rx, 4.0f));
    if (widgets::iconButton("##win_min", ImVec2(28.0f, 28.0f), icons::UiIcon::Minimize, colors::kTextMuted, false, "Minimize")) {
        if (windowCbs_.onMinimize) windowCbs_.onMinimize();
    }

    // Plain-text clickable driver status with tiny flat 5px dot
    const char* drvLabel = "Driver ready";
    ImU32 dotCol = colors::kCyan;
    if (snap.driver.audioError) {
        drvLabel = "Audio error";
        dotCol = colors::kCrimson;
    } else if (snap.driver.state == DriverState::NotInstalled && snap.driver.usingFallback) {
        drvLabel = "Fallback active";
        dotCol = colors::kTextSecondary;
    } else if (snap.driver.state == DriverState::NotInstalled) {
        drvLabel = "Driver missing";
        dotCol = colors::kCrimson;
    } else if (snap.driver.state == DriverState::NeedsRepair) {
        drvLabel = "Needs repair";
        dotCol = colors::kCrimson;
    } else if (snap.driver.verifyTimer > 0.0f) {
        drvLabel = "Verifying";
        dotCol = colors::kTextSecondary;
    }
    const ImVec2 dsz = widgets::measureText(fonts_.uiSmall, 11.5f, drvLabel);
    const float drvW = 10.0f + 8.0f + dsz.x + 8.0f;
    rx -= (drvW + 10.0f);
    ImGui::SetCursorPos(ImVec2(rx, 4.0f));
    const ImVec2 dp = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##drv_link", ImVec2(drvW, 28.0f))) {
        Command cmd; cmd.type = CommandType::SetNav; cmd.intVal = static_cast<int>(NavSection::AudioSetup);
        engine_.dispatch(cmd);
    }
    const bool drvHov = ImGui::IsItemHovered();
    dl->AddCircleFilled(ImVec2(dp.x + 7.0f, dp.y + 14.0f), 2.5f, dotCol, 10);
    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f,
                          ImVec2(dp.x + 16.0f, dp.y + (28.0f - dsz.y) * 0.5f),
                          drvHov ? IM_COL32(0xcc, 0xcc, 0xcc, 0xff) : IM_COL32(0x88, 0x88, 0x88, 0xff),
                          drvLabel);

    if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered()) {
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            if (windowCbs_.onToggleMaximize) windowCbs_.onToggleMaximize();
        } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (windowCbs_.onBeginDrag) windowCbs_.onBeginDrag();
        }
    }

    ImGui::EndChild();
}

void AppUI::renderNavRail(const UiSnapshot& snap, float h) {
    ImGui::BeginChild("##nav_rail", ImVec2(railWidthAnim_, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p, ImVec2(p.x + railWidthAnim_, p.y + h), colors::kChrome);
    drawHairlineV(dl, p.x + railWidthAnim_ - 1.0f, p.y, p.y + h, colors::kHairline);

    struct NavItem {
        NavSection section;
        icons::UiIcon icon;
        const char* label;
    };
    const NavItem items[] = {
        {NavSection::Voicebox,   icons::UiIcon::Mic,           "Voicebox"},
        {NavSection::Soundboard, icons::UiIcon::SoundboardPad, "Soundboard"},
        {NavSection::FxRack,     icons::UiIcon::Sliders,       "FX Rack"},
        {NavSection::Hotkeys,    icons::UiIcon::Keyboard,      "Hotkeys"},
        {NavSection::AudioSetup, icons::UiIcon::Gear,          "Audio & Setup"},
    };

    const bool showLabels = (railWidthAnim_ > 110.0f);
    float y = 10.0f;
    for (int i = 0; i < 5; ++i) {
        const auto& it = items[i];
        const bool active = (snap.activeNav == it.section);
        const float itemH = 42.0f;
        const float padX = 6.0f;
        const ImVec2 ip(p.x + padX, p.y + y);
        const float iw = railWidthAnim_ - padX * 2.0f;

        ImGui::SetCursorPos(ImVec2(padX, y));
        ImGui::PushID(i);
        const bool clicked = ImGui::InvisibleButton("##nav", ImVec2(iw, itemH));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();

        if (clicked) {
            Command cmd; cmd.type = CommandType::SetNav; cmd.intVal = static_cast<int>(it.section);
            engine_.dispatch(cmd);
        }

        // NO tinted pill background — ONLY crisp 2px cyan left bar + cyan icon on active, neutral #232323 on hover.
        if (hovered && !active) {
            dl->AddRectFilled(ip, ImVec2(ip.x + iw, ip.y + itemH), colors::kControl, 5.0f);
        }
        if (active) {
            dl->AddRectFilled(ImVec2(p.x, ip.y + 10.0f), ImVec2(p.x + 2.0f, ip.y + itemH - 10.0f), colors::kCyan, 0.0f);
        }

        const ImU32 icCol = active ? colors::kCyan : (hovered ? colors::kTextPrimary : IM_COL32(0x7c, 0x7c, 0x7c, 0xff));
        const ImVec2 icCenter(showLabels ? (ip.x + 20.0f) : (ip.x + iw * 0.5f), ip.y + itemH * 0.5f);
        icons::drawUiIcon(dl, it.icon, icCenter, 18.0f, icCol, 1.75f);

        if (it.section == NavSection::Hotkeys && snap.conflictCount > 0) {
            const ImVec2 dotP = showLabels ? ImVec2(ip.x + iw - 12.0f, ip.y + itemH * 0.5f)
                                           : ImVec2(icCenter.x + 10.0f, icCenter.y - 8.0f);
            dl->AddCircleFilled(dotP, 2.5f, colors::kCrimson, 10);
        }

        if (showLabels) {
            const ImVec2 lsz = widgets::measureText(fonts_.uiMedium, 13.0f, it.label);
            widgets::drawTextLeft(dl, active ? fonts_.uiMedium : fonts_.uiRegular, 13.0f,
                                  ImVec2(ip.x + 38.0f, ip.y + (itemH - lsz.y) * 0.5f),
                                  active ? colors::kTextPrimary : (hovered ? colors::kTextPrimary : colors::kTextSecondary),
                                  it.label);
        } else if (hovered) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(it.label);
            ImGui::EndTooltip();
        }

        y += itemH + 4.0f;
    }

    // Bottom expand/collapse rail button
    const float expY = h - 42.0f;
    const float padX = 6.0f;
    const float ew = railWidthAnim_ - padX * 2.0f;
    ImGui::SetCursorPos(ImVec2(padX, expY));
    const bool expClicked = ImGui::InvisibleButton("##rail_toggle", ImVec2(ew, 32.0f));
    const bool expHov = ImGui::IsItemHovered();
    if (expClicked) railExpanded_ = !railExpanded_;

    const ImVec2 ep(p.x + padX, p.y + expY);
    if (expHov) {
        dl->AddRectFilled(ep, ImVec2(ep.x + ew, ep.y + 32.0f), colors::kControl, 5.0f);
    }
    icons::drawUiIcon(dl,
                      railExpanded_ ? icons::UiIcon::ChevronDoubleLeft : icons::UiIcon::ChevronDoubleRight,
                      ImVec2(showLabels ? (ep.x + 20.0f) : (ep.x + ew * 0.5f), ep.y + 16.0f),
                      14.0f, expHov ? colors::kTextPrimary : colors::kTextMuted, 1.7f);
    if (showLabels) {
        const ImVec2 tsz = widgets::measureText(fonts_.uiSmall, 12.0f, "Collapse");
        widgets::drawTextLeft(dl, fonts_.uiSmall, 12.0f, ImVec2(ep.x + 38.0f, ep.y + (32.0f - tsz.y) * 0.5f),
                              expHov ? colors::kTextPrimary : colors::kTextMuted, "Collapse");
    }

    ImGui::EndChild();
}

void AppUI::renderBottomBar(const UiSnapshot& snap, float w) {
    ImGui::BeginChild("##bottom_bar", ImVec2(w, metrics::kBottomBarH), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + metrics::kBottomBarH), colors::kChrome);
    drawHairlineH(dl, p.x, p.x + w, p.y + 0.5f, colors::kHairline);

    // Left: bare inline switches separated by 1px vertical pipes (NO pill boxes!)
    const float sy = 8.0f;
    float lx = 16.0f;

    bool hm = snap.hearMyself;
    ImGui::SetCursorPos(ImVec2(lx, sy));
    if (widgets::inlineSwitch("##hm_sw", fonts_, "Hear myself", &hm, colors::kCyan)) {
        Command cmd; cmd.type = CommandType::SetHearMyself; cmd.boolVal = hm;
        engine_.dispatch(cmd);
    }
    lx += ImGui::GetItemRectSize().x + 14.0f;
    drawHairlineV(dl, p.x + lx, p.y + 13.0f, p.y + 29.0f, IM_COL32(0x30, 0x30, 0x30, 0xff));
    lx += 14.0f;

    bool vc = snap.voiceChangerEnabled;
    ImGui::SetCursorPos(ImVec2(lx, sy));
    if (widgets::inlineSwitch("##vc_sw", fonts_, "Voice changer", &vc, colors::kCyan)) {
        Command cmd; cmd.type = CommandType::SetVoiceChanger; cmd.boolVal = vc;
        engine_.dispatch(cmd);
    }
    lx += ImGui::GetItemRectSize().x + 14.0f;
    drawHairlineV(dl, p.x + lx, p.y + 13.0f, p.y + 29.0f, IM_COL32(0x30, 0x30, 0x30, 0xff));
    lx += 14.0f;

    bool hk = snap.hotkeysEnabled;
    ImGui::SetCursorPos(ImVec2(lx, sy));
    if (widgets::inlineSwitch("##hk_sw", fonts_, "Hotkeys", &hk, colors::kCyan)) {
        Command cmd; cmd.type = CommandType::SetHotkeysEnabled; cmd.boolVal = hk;
        engine_.dispatch(cmd);
    }

    // Right: compact flat meters | bare mic & speaker icons | compact flat Stop all button
    float rx = w - 14.0f;
    const float stopW = 76.0f;
    rx -= stopW;
    ImGui::SetCursorPos(ImVec2(rx, 8.0f));
    if (widgets::actionButton("##stop_all", fonts_, "Stop all", ImVec2(stopW, 26.0f),
                              widgets::ButtonStyle::DangerFlat)) {
        Command cmd; cmd.type = CommandType::StopAll;
        engine_.dispatch(cmd);
    }

    rx -= 34.0f;
    ImGui::SetCursorPos(ImVec2(rx, 7.0f));
    if (widgets::iconButton("##mon_vol_btn", ImVec2(28.0f, 28.0f),
                            snap.monitorVolume <= 0.5f ? icons::UiIcon::VolumeMuted : icons::UiIcon::Volume,
                            snap.hearMyself ? colors::kTextPrimary : colors::kTextSecondary,
                            false, "Monitor volume")) {
        ImGui::OpenPopup("##mon_vol_pop");
    }
    ImGui::SetNextWindowPos(ImVec2(p.x + rx - 150.0f, p.y - 64.0f));
    ImGui::SetNextWindowSize(ImVec2(198.0f, 56.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    if (ImGui::BeginPopup("##mon_vol_pop")) {
        float vol = snap.monitorVolume;
        if (widgets::labeledSlider("##mon_vol_sl", fonts_, "Monitor", &vol, 0.0f, 100.0f, 78.0f, "%.0f%%", 174.0f)) {
            Command cmd; cmd.type = CommandType::SetMonitorVolume; cmd.floatVal = vol;
            engine_.dispatch(cmd);
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();

    rx -= 32.0f;
    ImGui::SetCursorPos(ImVec2(rx, 7.0f));
    if (widgets::iconButton("##mic_mute_btn", ImVec2(28.0f, 28.0f),
                            snap.micMuted ? icons::UiIcon::MicOff : icons::UiIcon::Mic,
                            snap.micMuted ? colors::kCrimson : colors::kTextSecondary,
                            false, snap.micMuted ? "Unmute mic" : "Mute mic")) {
        Command cmd; cmd.type = CommandType::SetMicMuted; cmd.boolVal = !snap.micMuted;
        engine_.dispatch(cmd);
    }

    rx -= 12.0f;
    drawHairlineV(dl, p.x + rx, p.y + 13.0f, p.y + 29.0f, IM_COL32(0x30, 0x30, 0x30, 0xff));

    const float meterW = (w < 1020.0f) ? 116.0f : 148.0f;
    rx -= (meterW + 14.0f);
    ImGui::SetCursorPos(ImVec2(rx, 12.0f));
    widgets::dualLevelMeter(fonts_, snap.meters, snap.micMuted, meterW);

    ImGui::EndChild();
}

void AppUI::renderVoiceboxView(const UiSnapshot& snap, float w, float h) {
    const float inspW = (w < 780.0f) ? 248.0f : metrics::kInspectorW;
    const float gridAreaW = w - inspW;

    ImGui::BeginChild("##voicebox_main", ImVec2(gridAreaW, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(base, ImVec2(base.x + gridAreaW, base.y + h), colors::kCanvas);

    const float pad = metrics::kPad;
    const float innerW = gridAreaW - pad * 2.0f;
    const float searchW = std::min(260.0f, std::max(150.0f, innerW - 280.0f));

    // Top controls row: flat #1e1e1e search + flat dropdowns + dice button
    ImGui::SetCursorPos(ImVec2(pad, pad));
    widgets::searchInput("##voice_search", fonts_, voiceSearch_, sizeof(voiceSearch_), "Search voices...", searchW, 32.0f);

    float tx = pad + searchW + 8.0f;
    const char* filterItems[] = {"All", "Favorites"};
    ImGui::SetCursorPos(ImVec2(tx, pad));
    widgets::dropdownSelect("##voice_filter", fonts_, filterItems, 2, &voiceFilterIdx_, 110.0f, 32.0f);
    tx += 118.0f;

    const char* sortItems[] = {"A-Z", "Recent"};
    ImGui::SetCursorPos(ImVec2(tx, pad));
    widgets::dropdownSelect("##voice_sort", fonts_, sortItems, 2, &voiceSortIdx_, 100.0f, 32.0f);

    ImGui::SetCursorPos(ImVec2(gridAreaW - pad - 32.0f, pad));
    if (widgets::iconButton("##rand_voice", ImVec2(32.0f, 32.0f), icons::UiIcon::Dice, colors::kTextSecondary, true, "Random voice")) {
        Command cmd; cmd.type = CommandType::RandomizeVoice;
        engine_.dispatch(cmd);
    }

    // Filter + sort presets
    std::vector<const VoicePreset*> visible;
    visible.reserve(snap.voices.size());
    for (const auto& v : snap.voices) {
        if (voiceFilterIdx_ == 1 && !v.favorite) continue;
        if (!containsInsensitive(v.name, voiceSearch_) && !containsInsensitive(v.category, voiceSearch_)) continue;
        visible.push_back(&v);
    }
    if (voiceSortIdx_ == 0) {
        std::sort(visible.begin(), visible.end(), [](const VoicePreset* a, const VoicePreset* b) {
            return a->name < b->name;
        });
    } else {
        std::sort(visible.begin(), visible.end(), [](const VoicePreset* a, const VoicePreset* b) {
            return a->recentOrder > b->recentOrder;
        });
    }

    // Subtle section label + full-width 1px hairline rule
    drawSectionRule(dl, fonts_, ImVec2(base.x + pad, base.y + pad + 52.0f), innerW,
                    voiceFilterIdx_ == 1 ? "FAVORITE VOICES" : "ALL VOICES");

    // Borderless 6-column floating icon grid directly on #121212
    const float gridTop = pad + 82.0f;
    ImGui::SetCursorPos(ImVec2(pad, gridTop));
    ImGui::BeginChild("##voice_grid", ImVec2(innerW, h - gridTop - 8.0f), false);

    if (visible.empty()) {
        ImVec2 ep = ImGui::GetCursorScreenPos();
        widgets::drawTextCentered(ImGui::GetWindowDrawList(), fonts_.uiRegular, 13.5f,
                                  ImVec2(ep.x + innerW * 0.5f, ep.y + 80.0f),
                                  colors::kTextMuted, "No voices match your filter.");
    } else {
        const float gapX = 12.0f;
        const float gapY = 20.0f;
        const int cols = (innerW >= 740.0f) ? 6 : (innerW >= 580.0f ? 5 : (innerW >= 420.0f ? 4 : 3));
        const float tileW = std::floor((innerW - gapX * static_cast<float>(cols - 1)) / static_cast<float>(cols));
        const float tileH = 124.0f;

        for (size_t i = 0; i < visible.size(); ++i) {
            const VoicePreset* vp = visible[i];
            const int col = static_cast<int>(i % static_cast<size_t>(cols));
            const int row = static_cast<int>(i / static_cast<size_t>(cols));
            ImGui::SetCursorPos(ImVec2(static_cast<float>(col) * (tileW + gapX),
                                       static_cast<float>(row) * (tileH + gapY)));

            const auto res = widgets::voiceTile(vp->id.c_str(), fonts_, *vp,
                                                vp->id == snap.selectedVoiceId,
                                                ImVec2(tileW, tileH));
            if (res.clicked) {
                Command cmd; cmd.type = CommandType::SelectVoice; cmd.id = vp->id;
                engine_.dispatch(cmd);
            } else if (res.keybindClicked) {
                openHotkeyModal(vp->id, vp->name, HotkeyCategory::Voice, vp->hotkey, false);
            }
        }
        const int totalRows = static_cast<int>((visible.size() + static_cast<size_t>(cols) - 1) / static_cast<size_t>(cols));
        ImGui::SetCursorPos(ImVec2(0.0f, static_cast<float>(totalRows) * (tileH + gapY)));
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
    }

    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::SetCursorPos(ImVec2(gridAreaW, 0.0f));
    renderVoiceInspector(snap, inspW, h);
}

void AppUI::renderVoiceInspector(const UiSnapshot& snap, float w, float h) {
    ImGui::BeginChild("##voice_inspector", ImVec2(w, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(base, ImVec2(base.x + w, base.y + h), colors::kChrome);
    drawHairlineV(dl, base.x + 0.5f, base.y, base.y + h, colors::kHairline);

    const VoicePreset* voice = findVoice(snap, snap.selectedVoiceId);
    if (!voice) {
        ImGui::EndChild();
        return;
    }

    const float pad = 18.0f;
    const float innerW = w - pad * 2.0f;

    // Subtle top-right favorite toggle
    ImGui::SetCursorPos(ImVec2(w - pad - 24.0f, 12.0f));
    if (widgets::iconButton("##insp_fav", ImVec2(26.0f, 26.0f),
                            voice->favorite ? icons::UiIcon::StarFilled : icons::UiIcon::Star,
                            voice->favorite ? colors::kTextPrimary : colors::kTextSubtle,
                            false, voice->favorite ? "Remove favorite" : "Favorite")) {
        Command cmd; cmd.type = CommandType::ToggleFavoriteVoice; cmd.id = voice->id;
        engine_.dispatch(cmd);
    }

    // Centered bold icon (NO circle!) + centered title
    const ImVec2 icPos(base.x + w * 0.5f, base.y + 38.0f);
    icons::drawPresetIcon(dl, voice->icon, icPos, 44.0f, colors::kTextPrimary, colors::kChrome, colors::kCyan);
    widgets::drawTextCentered(dl, fonts_.uiHeading, 16.0f, ImVec2(base.x + w * 0.5f, base.y + 76.0f),
                              colors::kTextPrimary, voice->name.c_str());

    // Flat #232323 preset dropdown
    ImGui::SetCursorPos(ImVec2(pad, 96.0f));
    std::vector<const char*> names;
    int curIdx = 0;
    for (size_t i = 0; i < snap.voices.size(); ++i) {
        names.push_back(snap.voices[i].name.c_str());
        if (snap.voices[i].id == voice->id) curIdx = static_cast<int>(i);
    }
    if (widgets::dropdownSelect("##insp_preset_dd", fonts_, names.data(), static_cast<int>(names.size()),
                                &curIdx, innerW, 30.0f, nullptr, colors::kControl)) {
        Command cmd; cmd.type = CommandType::SelectVoice; cmd.id = snap.voices[curIdx].id;
        engine_.dispatch(cmd);
    }

    drawHairlineH(dl, base.x + pad, base.x + w - pad, base.y + 138.0f, colors::kHairline);

    const float footerH = 60.0f;
    const float bodyTop = 148.0f;
    ImGui::SetCursorPos(ImVec2(pad, bodyTop));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 5.0f));
    ImGui::BeginChild("##insp_body", ImVec2(innerW, h - bodyTop - footerH), false);

    FxParams fx = snap.abSlotB ? voice->fxSlotB : voice->fx;
    bool fxChanged = false;

    auto moduleRow = [&](const char* label, const char* id, bool* enabled) {
        const ImVec2 rp = ImGui::GetCursorScreenPos();
        ImDrawList* rdl = ImGui::GetWindowDrawList();
        const ImVec2 lsz = widgets::measureText(fonts_.uiRegular, 12.5f, label);
        widgets::drawTextLeft(rdl, fonts_.uiRegular, 12.5f, ImVec2(rp.x, rp.y + (17.0f - lsz.y) * 0.5f),
                              *enabled ? colors::kTextPrimary : colors::kTextSecondary, label);
        ImGui::SetCursorPosX(innerW - 32.0f);
        if (widgets::pillToggle(id, enabled, colors::kCyan, 1.0f)) {
            fxChanged = true;
        }
    };

    moduleRow("Noise Gate", "##tg_gate", &fx.gateEnabled);
    moduleRow("Pitch & Formant", "##tg_pitch", &fx.pitchEnabled);
    moduleRow("Robot / Radio", "##tg_mod", &fx.modEnabled);
    moduleRow("Reverb", "##tg_rev", &fx.reverbEnabled);

    ImGui::Dummy(ImVec2(1.0f, 3.0f));
    const ImVec2 divP = ImGui::GetCursorScreenPos();
    drawHairlineH(ImGui::GetWindowDrawList(), divP.x, divP.x + innerW, divP.y, colors::kHairline);
    ImGui::Dummy(ImVec2(1.0f, 5.0f));

    fxChanged |= widgets::labeledSlider("##sl_pitch", fonts_, "Pitch", &fx.pitchSemitones, -12.0f, 12.0f, voice->defaults.pitchSemitones, "%+.1f", innerW, !fx.pitchEnabled);
    fxChanged |= widgets::labeledSlider("##sl_formant", fonts_, "Formant", &fx.formantShift, -100.0f, 100.0f, voice->defaults.formantShift, "%+.0f%%", innerW, !fx.pitchEnabled);
    fxChanged |= widgets::labeledSlider("##sl_drive", fonts_, "Drive", &fx.drive, 0.0f, 100.0f, voice->defaults.drive, "%.0f%%", innerW, !fx.modEnabled);
    fxChanged |= widgets::labeledSlider("##sl_reverb", fonts_, "Reverb", &fx.reverbMix, 0.0f, 100.0f, voice->defaults.reverbMix, "%.0f%%", innerW, !fx.reverbEnabled);
    fxChanged |= widgets::labeledSlider("##sl_mix", fonts_, "Mix", &fx.masterDryWet, 0.0f, 100.0f, voice->defaults.masterDryWet, "%.0f%%", innerW, false);
    fxChanged |= widgets::labeledSlider("##sl_vol", fonts_, "Voice Volume", &fx.voiceVolume, 0.0f, 120.0f, voice->defaults.voiceVolume, "%.0f%%", innerW, false);

    if (fxChanged) {
        Command cmd; cmd.type = CommandType::UpdateVoiceFx; cmd.id = voice->id; cmd.fx = fx;
        engine_.dispatch(cmd);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();

    // Footer: flat Add keybind button + two flat 32x32 square icon buttons (Duplicate, Reset)
    const float fy = h - footerH + 14.0f;
    drawHairlineH(dl, base.x + pad, base.x + w - pad, base.y + h - footerH, colors::kHairline);

    const float kbW = innerW - 76.0f;
    const std::string kbLabel = voice->hotkey.empty() ? "Add keybind" : voice->hotkey;
    ImGui::SetCursorPos(ImVec2(pad, fy));
    if (widgets::actionButton("##insp_kb", fonts_, kbLabel.c_str(), ImVec2(kbW, 32.0f),
                              widgets::ButtonStyle::Neutral, false, icons::UiIcon::Keycap, !voice->hotkey.empty())) {
        openHotkeyModal(voice->id, voice->name, HotkeyCategory::Voice, voice->hotkey, false);
    }
    ImGui::SetCursorPos(ImVec2(pad + kbW + 6.0f, fy));
    if (widgets::iconButton("##insp_dup", ImVec2(32.0f, 32.0f), icons::UiIcon::Duplicate, colors::kTextSecondary, true, "Duplicate")) {
        Command cmd; cmd.type = CommandType::DuplicateVoice; cmd.id = voice->id;
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(pad + kbW + 44.0f, fy));
    if (widgets::iconButton("##insp_rst", ImVec2(32.0f, 32.0f), icons::UiIcon::Reset, colors::kTextSecondary, true, "Reset")) {
        Command cmd; cmd.type = CommandType::ResetVoiceFx; cmd.id = voice->id;
        engine_.dispatch(cmd);
    }

    ImGui::EndChild();
}

void AppUI::renderSoundboardView(const UiSnapshot& snap, float w, float h) {
    const float inspW = (w < 780.0f) ? 248.0f : metrics::kInspectorW;
    const float gridAreaW = w - inspW;

    ImGui::BeginChild("##sb_main", ImVec2(gridAreaW, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(base, ImVec2(base.x + gridAreaW, base.y + h), colors::kCanvas);

    const float pad = metrics::kPad;
    const float innerW = gridAreaW - pad * 2.0f;

    // Flat underlined text tabs directly on #121212
    const float tabLineY = base.y + pad + 32.0f;
    drawHairlineH(dl, base.x + pad, base.x + pad + innerW, tabLineY, colors::kHairline);

    float bx = pad;
    for (const auto& b : snap.boards) {
        const bool active = (b.id == snap.activeBoardId);
        const ImVec2 tsz = widgets::measureText(fonts_.uiMedium, 13.0f, b.name.c_str());
        const float tw = tsz.x + 6.0f;
        ImGui::SetCursorPos(ImVec2(bx, pad));
        ImGui::PushID(b.id.c_str());
        const ImVec2 tp = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##btab", ImVec2(tw, 32.0f))) {
            Command cmd; cmd.type = CommandType::SelectBoard; cmd.id = b.id;
            engine_.dispatch(cmd);
        }
        const bool hov = ImGui::IsItemHovered();
        widgets::drawTextLeft(dl, active ? fonts_.uiMedium : fonts_.uiRegular, 13.0f,
                              ImVec2(tp.x + 3.0f, tp.y + (30.0f - tsz.y) * 0.5f),
                              active ? colors::kTextPrimary : (hov ? IM_COL32(0xcc, 0xcc, 0xcc, 0xff) : colors::kTextSecondary),
                              b.name.c_str());
        if (active) {
            dl->AddRectFilled(ImVec2(tp.x, tabLineY - 1.5f), ImVec2(tp.x + tw, tabLineY + 0.5f), colors::kCyan, 0.0f);
        }
        ImGui::PopID();
        bx += tw + 22.0f;
    }

    // + New Board plain text button
    const ImVec2 nbSz = widgets::measureText(fonts_.uiRegular, 12.5f, "+ New Board");
    ImGui::SetCursorPos(ImVec2(bx, pad));
    const ImVec2 nbp = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##add_board", ImVec2(nbSz.x + 8.0f, 32.0f))) {
        newBoardName_[0] = '\0';
        showAddBoardModal_ = true;
    }
    const bool nbHov = ImGui::IsItemHovered();
    widgets::drawTextLeft(dl, fonts_.uiRegular, 12.5f,
                          ImVec2(nbp.x + 2.0f, nbp.y + (30.0f - nbSz.y) * 0.5f),
                          nbHov ? colors::kTextPrimary : colors::kTextMuted, "+ New Board");

    // Second row: compact search + restrained #242424 + Add Clip button
    const float row2Y = pad + 46.0f;
    ImGui::SetCursorPos(ImVec2(pad, row2Y));
    widgets::searchInput("##clip_search", fonts_, clipSearch_, sizeof(clipSearch_), "Search clips...", std::min(260.0f, innerW - 120.0f), 32.0f);

    ImGui::SetCursorPos(ImVec2(gridAreaW - pad - 96.0f, row2Y));
    if (widgets::actionButton("##add_clip", fonts_, "Add clip", ImVec2(96.0f, 32.0f),
                              widgets::ButtonStyle::Neutral, true, icons::UiIcon::Plus)) {
        if (windowCbs_.onAddClip) {
            windowCbs_.onAddClip();
        } else {
            Command cmd; cmd.type = CommandType::AddSampleClip;
            engine_.dispatch(cmd);
        }
    }

    std::vector<const SoundClip*> boardClips;
    for (const auto& c : snap.clips) {
        if (c.boardId != snap.activeBoardId) continue;
        if (!containsInsensitive(c.name, clipSearch_)) continue;
        boardClips.push_back(&c);
    }

    // Tight 5-column Stream-Deck style flat pad grid (10px gap)
    const float gridTop = row2Y + 48.0f;
    ImGui::SetCursorPos(ImVec2(pad, gridTop));
    ImGui::BeginChild("##clip_grid", ImVec2(innerW, h - gridTop - 12.0f), false);

    if (boardClips.empty()) {
        ImVec2 ep = ImGui::GetCursorScreenPos();
        widgets::drawTextCentered(ImGui::GetWindowDrawList(), fonts_.uiRegular, 13.5f,
                                  ImVec2(ep.x + innerW * 0.5f, ep.y + 72.0f),
                                  colors::kTextMuted, "No clips on this board yet.");
    } else {
        const float gap = 10.0f;
        const int cols = (innerW >= 620.0f) ? 5 : (innerW >= 480.0f ? 4 : 3);
        const float tileW = std::floor((innerW - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
        const float tileH = 136.0f;

        for (size_t i = 0; i < boardClips.size(); ++i) {
            const SoundClip* sc = boardClips[i];
            const int col = static_cast<int>(i % static_cast<size_t>(cols));
            const int row = static_cast<int>(i / static_cast<size_t>(cols));
            ImGui::SetCursorPos(ImVec2(static_cast<float>(col) * (tileW + gap),
                                       static_cast<float>(row) * (tileH + gap)));

            const auto res = widgets::soundClipTile(sc->id.c_str(), fonts_, *sc,
                                                    sc->id == snap.selectedClipId,
                                                    ImVec2(tileW, tileH));
            if (res.stopClicked) {
                Command cmd; cmd.type = CommandType::StopClip; cmd.id = sc->id;
                engine_.dispatch(cmd);
            } else if (res.keybindClicked) {
                openHotkeyModal(sc->id, sc->name, HotkeyCategory::Soundboard, sc->hotkey, false);
            } else if (res.clicked) {
                Command cmd; cmd.type = CommandType::TriggerClip; cmd.id = sc->id;
                engine_.dispatch(cmd);
            }
        }
    }

    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::SetCursorPos(ImVec2(gridAreaW, 0.0f));
    renderClipInspector(snap, inspW, h);
}

void AppUI::renderClipInspector(const UiSnapshot& snap, float w, float h) {
    ImGui::BeginChild("##clip_inspector", ImVec2(w, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(base, ImVec2(base.x + w, base.y + h), colors::kChrome);
    drawHairlineV(dl, base.x + 0.5f, base.y, base.y + h, colors::kHairline);

    const float pad = 18.0f;
    const float innerW = w - pad * 2.0f;
    const SoundClip* clip = findClip(snap, snap.selectedClipId);
    if (!clip) {
        widgets::drawTextCentered(dl, fonts_.uiRegular, 13.0f, ImVec2(base.x + w * 0.5f, base.y + h * 0.4f),
                                  colors::kTextMuted, "Select a clip");
        ImGui::EndChild();
        return;
    }

    // Centered bold icon (NO box!) + title + mono duration/playing status
    icons::drawClipIcon(dl, clip->icon, ImVec2(base.x + w * 0.5f, base.y + 42.0f), 42.0f,
                        colors::kTextPrimary, colors::kChrome, clip->isPlaying ? colors::kCyan : 0);
    widgets::drawTextCentered(dl, fonts_.uiHeading, 16.0f, ImVec2(base.x + w * 0.5f, base.y + 82.0f),
                              colors::kTextPrimary, clip->name.c_str());

    char timeBuf[48];
    if (clip->fileMissing) {
        std::snprintf(timeBuf, sizeof(timeBuf), "Missing file");
    } else if (clip->isPlaying) {
        std::snprintf(timeBuf, sizeof(timeBuf), "%.1f / %.1fs", clip->playProgress * clip->durationSec, clip->durationSec);
    } else {
        const std::string ext = upperExtensionLabel(clip->filePath);
        std::snprintf(timeBuf, sizeof(timeBuf), "%.1fs %s", clip->durationSec, ext.c_str());
    }
    widgets::drawTextCentered(dl, fonts_.monoSmall, 11.0f, ImVec2(base.x + w * 0.5f, base.y + 102.0f),
                              clip->fileMissing ? colors::kCrimson : (clip->isPlaying ? colors::kCyan : colors::kTextMuted), timeBuf);

    // Primary flat Play / Stop button
    ImGui::SetCursorPos(ImVec2(pad, 122.0f));
    if (clip->isPlaying) {
        if (widgets::actionButton("##clip_play_stop", fonts_, "Stop", ImVec2(innerW, 34.0f),
                                  widgets::ButtonStyle::DangerFlat, true, icons::UiIcon::Stop)) {
            Command cmd; cmd.type = CommandType::StopClip; cmd.id = clip->id;
            engine_.dispatch(cmd);
        }
    } else {
        if (widgets::actionButton("##clip_play_stop", fonts_, "Play", ImVec2(innerW, 34.0f),
                                  widgets::ButtonStyle::Neutral, true, icons::UiIcon::Play)) {
            Command cmd; cmd.type = CommandType::TriggerClip; cmd.id = clip->id;
            engine_.dispatch(cmd);
        }
    }

    // 3px flat playback progress track
    const float progY = base.y + 166.0f;
    dl->AddRectFilled(ImVec2(base.x + pad, progY), ImVec2(base.x + pad + innerW, progY + 3.0f), colors::kValueBox, 0.0f);
    if (clip->isPlaying) {
        dl->AddRectFilled(ImVec2(base.x + pad, progY),
                          ImVec2(base.x + pad + innerW * std::clamp(clip->playProgress, 0.0f, 1.0f), progY + 3.0f),
                          colors::kCyan, 0.0f);
    }

    drawHairlineH(dl, base.x + pad, base.x + w - pad, base.y + 186.0f, colors::kHairline);

    float y = 202.0f;
    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + pad, base.y + y), colors::kTextSecondary, "Mode");
    y += 20.0f;
    const char* modes[] = {"Overlap", "Restart", "Toggle"};
    int modeIdx = static_cast<int>(clip->mode);
    ImGui::SetCursorPos(ImVec2(pad, y));
    if (widgets::segmentedControl("##clip_mode", fonts_, modes, 3, &modeIdx, innerW, 30.0f)) {
        Command cmd; cmd.type = CommandType::UpdateClipMode; cmd.id = clip->id; cmd.intVal = modeIdx;
        engine_.dispatch(cmd);
    }

    y += 48.0f;
    float vol = clip->volume;
    ImGui::SetCursorPos(ImVec2(pad, y));
    if (widgets::labeledSlider("##clip_vol", fonts_, "Clip Volume", &vol, 0.0f, 120.0f, 80.0f, "%.0f%%", innerW)) {
        Command cmd; cmd.type = CommandType::UpdateClipVolume; cmd.id = clip->id; cmd.floatVal = vol;
        engine_.dispatch(cmd);
    }

    y += 50.0f;
    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + pad, base.y + y), colors::kTextSecondary, "File");
    y += 20.0f;
    const ImVec2 fpMin(base.x + pad, base.y + y);
    const ImVec2 fpMax(base.x + pad + innerW, base.y + y + 30.0f);
    dl->AddRectFilled(fpMin, fpMax, IM_COL32(0x14, 0x14, 0x14, 0xff), 4.0f);
    dl->PushClipRect(ImVec2(fpMin.x + 8.0f, fpMin.y), ImVec2(fpMax.x - 8.0f, fpMax.y), true);
    widgets::drawTextLeft(dl, fonts_.monoSmall, 10.5f, ImVec2(fpMin.x + 9.0f, fpMin.y + 9.0f),
                          colors::kTextMuted, clip->filePath.c_str());
    dl->PopClipRect();

    // Footer matching Voicebox exact flat grammar
    const float footerH = 60.0f;
    const float fy = h - footerH + 14.0f;
    drawHairlineH(dl, base.x + pad, base.x + w - pad, base.y + h - footerH, colors::kHairline);

    const float kbW = innerW - 76.0f;
    const std::string kbLabel = clip->hotkey.empty() ? "Add keybind" : clip->hotkey;
    ImGui::SetCursorPos(ImVec2(pad, fy));
    if (widgets::actionButton("##clip_kb", fonts_, kbLabel.c_str(), ImVec2(kbW, 32.0f),
                              widgets::ButtonStyle::Neutral, false, icons::UiIcon::Keycap, !clip->hotkey.empty())) {
        openHotkeyModal(clip->id, clip->name, HotkeyCategory::Soundboard, clip->hotkey, false);
    }
    ImGui::SetCursorPos(ImVec2(pad + kbW + 6.0f, fy));
    if (widgets::iconButton("##clip_dup", ImVec2(32.0f, 32.0f), icons::UiIcon::Duplicate, colors::kTextSecondary, true, "Duplicate")) {
        Command cmd; cmd.type = CommandType::DuplicateClip; cmd.id = clip->id;
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(pad + kbW + 44.0f, fy));
    if (widgets::iconButton("##clip_del", ImVec2(32.0f, 32.0f), icons::UiIcon::Trash, colors::kStopFg, true, "Delete clip", true)) {
        Command cmd; cmd.type = CommandType::DeleteClip; cmd.id = clip->id;
        engine_.dispatch(cmd);
    }

    ImGui::EndChild();
}

void AppUI::renderFxRackView(const UiSnapshot& snap, float w, float h) {
    ImGui::BeginChild("##fx_rack", ImVec2(w, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(base, ImVec2(base.x + w, base.y + h), colors::kCanvas);

    const VoicePreset* voice = findVoice(snap, snap.selectedVoiceId);
    if (!voice) {
        ImGui::EndChild();
        return;
    }

    // Compact header row (no subtitle fluff)
    const float headerH = 56.0f;
    const float pad = 20.0f;
    widgets::drawTextLeft(dl, fonts_.uiHeading, 16.5f, ImVec2(base.x + pad, base.y + 19.0f), colors::kTextPrimary, "FX Rack");
    const ImVec2 tsz = widgets::measureText(fonts_.uiHeading, 16.5f, "FX Rack");
    const std::string sub = "/  " + voice->name;
    widgets::drawTextLeft(dl, fonts_.uiRegular, 13.5f, ImVec2(base.x + pad + tsz.x + 12.0f, base.y + 21.0f),
                          colors::kTextMuted, sub.c_str());

    ImGui::SetCursorPos(ImVec2(w - pad - 270.0f, 13.0f));
    std::vector<const char*> names;
    int curIdx = 0;
    for (size_t i = 0; i < snap.voices.size(); ++i) {
        names.push_back(snap.voices[i].name.c_str());
        if (snap.voices[i].id == voice->id) curIdx = static_cast<int>(i);
    }
    if (widgets::dropdownSelect("##rack_preset", fonts_, names.data(), static_cast<int>(names.size()),
                                &curIdx, 184.0f, 30.0f, nullptr, colors::kInputBg)) {
        Command cmd; cmd.type = CommandType::SelectVoice; cmd.id = snap.voices[curIdx].id;
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(w - pad - 78.0f, 13.0f));
    if (widgets::actionButton("##rack_reset", fonts_, "Reset", ImVec2(78.0f, 30.0f),
                              widgets::ButtonStyle::Neutral, true, icons::UiIcon::Reset)) {
        Command cmd; cmd.type = CommandType::ResetVoiceFx; cmd.id = voice->id;
        engine_.dispatch(cmd);
    }

    // ONE continuous horizontal studio rack (#161616) divided by 1px vertical hairlines
    // ZERO outer card borders, ZERO colored top stripes, ZERO eyebrows, ZERO arrows, ZERO filler boxes!
    const float footerH = 62.0f;
    const float rackTop = headerH;
    const float rackH = std::max(240.0f, h - headerH - footerH);
    const float colW = std::floor(w / 5.0f);

    dl->AddRectFilled(ImVec2(base.x, base.y + rackTop), ImVec2(base.x + w, base.y + rackTop + rackH), colors::kRackSurface);
    drawHairlineH(dl, base.x, base.x + w, base.y + rackTop, colors::kHairline);
    drawHairlineH(dl, base.x, base.x + w, base.y + rackTop + rackH - 1.0f, colors::kHairline);

    FxParams fx = snap.abSlotB ? voice->fxSlotB : voice->fx;
    bool fxChanged = false;

    auto drawColumn = [&](int idx, const char* title, bool* enabled, auto bodyFn) {
        const float cx = static_cast<float>(idx) * colW;
        const float thisW = (idx == 4) ? (w - cx) : colW;

        if (idx > 0) {
            drawHairlineV(dl, base.x + cx, base.y + rackTop, base.y + rackTop + rackH, colors::kHairline);
        }

        const float cPad = 20.0f;
        widgets::drawTextLeft(dl, fonts_.uiMedium, 13.5f,
                              ImVec2(base.x + cx + cPad, base.y + rackTop + 20.0f),
                              *enabled ? colors::kTextPrimary : colors::kTextMuted, title);

        ImGui::SetCursorPos(ImVec2(cx + thisW - cPad - 32.0f, rackTop + 19.0f));
        ImGui::PushID(idx);
        if (widgets::pillToggle("##col_en", enabled, colors::kCyan, 1.0f)) {
            fxChanged = true;
        }
        ImGui::PopID();

        drawHairlineH(dl, base.x + cx + cPad, base.x + cx + thisW - cPad, base.y + rackTop + 50.0f, colors::kHairlineSubtle);

        ImGui::SetCursorPos(ImVec2(cx + cPad, rackTop + 68.0f));
        ImGui::BeginChild(title, ImVec2(thisW - cPad * 2.0f, rackH - 80.0f), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        bodyFn(thisW - cPad * 2.0f);
        ImGui::EndChild();
    };

    drawColumn(0, "Noise Gate", &fx.gateEnabled, [&](float cw) {
        fxChanged |= widgets::labeledSlider("##g_thr", fonts_, "Threshold", &fx.gateThresholdDb, -72.0f, -12.0f, voice->defaults.gateThresholdDb, "%.0fdB", cw, !fx.gateEnabled);
        ImGui::Dummy(ImVec2(1.0f, 14.0f));
        fxChanged |= widgets::labeledSlider("##g_rel", fonts_, "Release", &fx.gateReleaseMs, 20.0f, 400.0f, voice->defaults.gateReleaseMs, "%.0fms", cw, !fx.gateEnabled);
        ImGui::Dummy(ImVec2(1.0f, 14.0f));
        fxChanged |= widgets::labeledSlider("##g_red", fonts_, "Floor Cut", &fx.gateReductionDb, -60.0f, 0.0f, voice->defaults.gateReductionDb, "%.0fdB", cw, !fx.gateEnabled);
    });

    drawColumn(1, "Pitch", &fx.pitchEnabled, [&](float cw) {
        fxChanged |= widgets::labeledSlider("##p_semi", fonts_, "Semitones", &fx.pitchSemitones, -12.0f, 12.0f, voice->defaults.pitchSemitones, "%+.1f", cw, !fx.pitchEnabled);
        ImGui::Dummy(ImVec2(1.0f, 14.0f));
        fxChanged |= widgets::labeledSlider("##p_form", fonts_, "Formant", &fx.formantShift, -100.0f, 100.0f, voice->defaults.formantShift, "%+.0f%%", cw, !fx.pitchEnabled);
        ImGui::Dummy(ImVec2(1.0f, 14.0f));
        fxChanged |= widgets::labeledSlider("##p_mix", fonts_, "Mix", &fx.pitchMix, 0.0f, 100.0f, voice->defaults.pitchMix, "%.0f%%", cw, !fx.pitchEnabled);
    });

    drawColumn(2, "3-Band EQ", &fx.eqEnabled, [&](float cw) {
        const ImVec2 ep = ImGui::GetCursorScreenPos();
        widgets::eqResponseCurve(ImGui::GetWindowDrawList(), ep, ImVec2(cw, 90.0f),
                                 fx.eqLowDb, fx.eqMidDb, fx.eqHighDb, fx.eqEnabled);
        ImGui::Dummy(ImVec2(cw, 108.0f));
        fxChanged |= widgets::labeledSlider("##e_lo", fonts_, "Low (120 Hz)", &fx.eqLowDb, -12.0f, 12.0f, voice->defaults.eqLowDb, "%+.1f", cw, !fx.eqEnabled);
        ImGui::Dummy(ImVec2(1.0f, 10.0f));
        fxChanged |= widgets::labeledSlider("##e_mid", fonts_, "Mid (1.2 kHz)", &fx.eqMidDb, -12.0f, 12.0f, voice->defaults.eqMidDb, "%+.1f", cw, !fx.eqEnabled);
        ImGui::Dummy(ImVec2(1.0f, 10.0f));
        fxChanged |= widgets::labeledSlider("##e_hi", fonts_, "High (6 kHz)", &fx.eqHighDb, -12.0f, 12.0f, voice->defaults.eqHighDb, "%+.1f", cw, !fx.eqEnabled);
    });

    drawColumn(3, "Robot / Radio", &fx.modEnabled, [&](float cw) {
        fxChanged |= widgets::labeledSlider("##m_drv", fonts_, "Drive", &fx.drive, 0.0f, 100.0f, voice->defaults.drive, "%.0f%%", cw, !fx.modEnabled);
        ImGui::Dummy(ImVec2(1.0f, 12.0f));
        fxChanged |= widgets::labeledSlider("##m_car", fonts_, "Carrier", &fx.robotCarrierHz, 0.0f, 240.0f, voice->defaults.robotCarrierHz, "%.0fHz", cw, !fx.modEnabled);
        ImGui::Dummy(ImVec2(1.0f, 12.0f));
        fxChanged |= widgets::labeledSlider("##m_bp", fonts_, "Bandpass", &fx.radioBandpass, 0.0f, 100.0f, voice->defaults.radioBandpass, "%.0f%%", cw, !fx.modEnabled);
        ImGui::Dummy(ImVec2(1.0f, 12.0f));
        fxChanged |= widgets::labeledSlider("##m_bit", fonts_, "Bitcrush", &fx.bitcrush, 0.0f, 100.0f, voice->defaults.bitcrush, "%.0f%%", cw, !fx.modEnabled);
    });

    drawColumn(4, "Reverb", &fx.reverbEnabled, [&](float cw) {
        fxChanged |= widgets::labeledSlider("##r_sz", fonts_, "Room Size", &fx.reverbSize, 0.0f, 100.0f, voice->defaults.reverbSize, "%.0f%%", cw, !fx.reverbEnabled);
        ImGui::Dummy(ImVec2(1.0f, 14.0f));
        fxChanged |= widgets::labeledSlider("##r_dmp", fonts_, "Damping", &fx.reverbDamp, 0.0f, 100.0f, voice->defaults.reverbDamp, "%.0f%%", cw, !fx.reverbEnabled);
        ImGui::Dummy(ImVec2(1.0f, 14.0f));
        fxChanged |= widgets::labeledSlider("##r_mix", fonts_, "Wet Mix", &fx.reverbMix, 0.0f, 100.0f, voice->defaults.reverbMix, "%.0f%%", cw, !fx.reverbEnabled);
    });

    // Integrated flat master footer row (NO rounded card box)
    const float footerY = rackTop + rackH;
    const float slW = std::min(280.0f, (w - 300.0f) * 0.45f);
    ImGui::SetCursorPos(ImVec2(pad, footerY + 15.0f));
    fxChanged |= widgets::labeledSlider("##rack_dw", fonts_, "Dry / Wet", &fx.masterDryWet, 0.0f, 100.0f, 100.0f, "%.0f%%", slW);

    ImGui::SetCursorPos(ImVec2(pad + slW + 36.0f, footerY + 15.0f));
    fxChanged |= widgets::labeledSlider("##rack_gain", fonts_, "Output", &fx.voiceVolume, 0.0f, 120.0f, 82.0f, "%.0f%%", slW);

    const char* abLabels[] = {"Slot A", "Slot B"};
    int abIdx = snap.abSlotB ? 1 : 0;
    const float abW = 148.0f;
    ImGui::SetCursorPos(ImVec2(w - pad - abW, footerY + 16.0f));
    if (widgets::segmentedControl("##ab_compare", fonts_, abLabels, 2, &abIdx, abW, 30.0f)) {
        Command cmd; cmd.type = CommandType::ToggleAbSlot; cmd.boolVal = (abIdx == 1);
        engine_.dispatch(cmd);
    }
    widgets::drawTextRight(dl, fonts_.uiSmall, 11.5f,
                           ImVec2(base.x + w - pad - abW - 14.0f, base.y + footerY + 31.0f),
                           colors::kTextMuted, "A / B");

    if (fxChanged) {
        Command cmd; cmd.type = CommandType::UpdateVoiceFx; cmd.id = voice->id; cmd.fx = fx;
        engine_.dispatch(cmd);
    }

    ImGui::EndChild();
}

void AppUI::renderHotkeysView(const UiSnapshot& snap, float w, float h) {
    ImGui::BeginChild("##hotkeys_view", ImVec2(w, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(base, ImVec2(base.x + w, base.y + h), colors::kCanvas);

    const float pad = metrics::kPad;
    const float innerW = w - pad * 2.0f;

    widgets::drawTextLeft(dl, fonts_.uiHeading, 16.5f, ImVec2(base.x + pad, base.y + 19.0f), colors::kTextPrimary, "Hotkeys");

    ImGui::SetCursorPos(ImVec2(w - pad - 472.0f, 13.0f));
    widgets::searchInput("##hk_search", fonts_, hotkeySearch_, sizeof(hotkeySearch_), "Filter actions or keys...", 220.0f, 32.0f);

    const char* hkCats[] = {"All", "Global", "Voice", "Board"};
    ImGui::SetCursorPos(ImVec2(w - pad - 240.0f, 13.0f));
    widgets::segmentedControl("##hk_cat_seg", fonts_, hkCats, 4, &hotkeyFilterIdx_, 240.0f, 32.0f);

    float tableTop = 58.0f;

    // Slim single-line conflict bar (only shown on actual conflict)
    if (snap.conflictCount > 0) {
        const ImVec2 bMin(base.x, base.y + tableTop);
        const ImVec2 bMax(bMin.x + w, bMin.y + 32.0f);
        dl->AddRectFilled(bMin, bMax, colors::kConflictBanner);
        drawHairlineH(dl, bMin.x, bMax.x, bMin.y, colors::kConflictRule);
        drawHairlineH(dl, bMin.x, bMax.x, bMax.y - 1.0f, colors::kConflictRule);
        icons::drawUiIcon(dl, icons::UiIcon::AlertTriangle, ImVec2(base.x + pad + 7.0f, bMin.y + 16.0f), 13.5f, colors::kCrimson, 1.6f);
        std::vector<std::string> conflictKeys;
        for (const auto& h : snap.hotkeys) {
            if (!h.hasConflict || h.shortcut.empty()) continue;
            bool seen = false;
            for (const auto& k : conflictKeys) {
                if (equalsInsensitive(k, h.shortcut)) { seen = true; break; }
            }
            if (!seen) conflictKeys.push_back(h.shortcut);
        }
        std::string msg;
        if (conflictKeys.size() == 1) {
            msg = std::to_string(snap.conflictCount) + " bindings share " + conflictKeys[0] +
                  ". Click a highlighted shortcut to rebind.";
        } else if (!conflictKeys.empty()) {
            std::string keyList;
            for (size_t i = 0; i < conflictKeys.size() && i < 3; ++i) {
                if (i > 0) keyList += ", ";
                keyList += conflictKeys[i];
            }
            if (conflictKeys.size() > 3) keyList += "...";
            msg = std::to_string(snap.conflictCount) + " conflicting bindings (" + keyList +
                  "). Click a highlighted shortcut to rebind.";
        } else {
            msg = std::to_string(snap.conflictCount) + " conflicting bindings. Click a highlighted shortcut to rebind.";
        }
        widgets::drawTextLeft(dl, fonts_.uiSmall, 12.0f, ImVec2(base.x + pad + 22.0f, bMin.y + 9.0f), colors::kStopFg, msg.c_str());
        tableTop += 32.0f;
    }

    // Full-bleed flat table directly on #121212 (ZERO outer card container)
    const float cAction   = innerW * 0.28f;
    const float cCategory = innerW * 0.14f;
    const float cShortcut = innerW * 0.20f;
    const float cMode     = innerW * 0.15f;
    const float cStatus   = innerW - cAction - cCategory - cShortcut - cMode;

    const float hdrH = 34.0f;
    drawHairlineH(dl, base.x, base.x + w, base.y + tableTop + hdrH, colors::kHairline);

    float hx = base.x + pad;
    widgets::drawTextLeft(dl, fonts_.uiLabel, 11.0f, ImVec2(hx, base.y + tableTop + 11.0f), colors::kTextMuted, "Action"); hx += cAction;
    widgets::drawTextLeft(dl, fonts_.uiLabel, 11.0f, ImVec2(hx, base.y + tableTop + 11.0f), colors::kTextMuted, "Category"); hx += cCategory;
    widgets::drawTextLeft(dl, fonts_.uiLabel, 11.0f, ImVec2(hx, base.y + tableTop + 11.0f), colors::kTextMuted, "Shortcut"); hx += cShortcut;
    widgets::drawTextLeft(dl, fonts_.uiLabel, 11.0f, ImVec2(hx, base.y + tableTop + 11.0f), colors::kTextMuted, "Mode"); hx += cMode;
    widgets::drawTextLeft(dl, fonts_.uiLabel, 11.0f, ImVec2(hx, base.y + tableTop + 11.0f), colors::kTextMuted, "Status");

    ImGui::SetCursorPos(ImVec2(0.0f, tableTop + hdrH + 1.0f));
    ImGui::BeginChild("##hk_rows", ImVec2(w, h - tableTop - hdrH - 1.0f), false);
    ImDrawList* rdl = ImGui::GetWindowDrawList();

    for (const auto& hk : snap.hotkeys) {
        if (hotkeyFilterIdx_ == 1 && hk.category != HotkeyCategory::Global) continue;
        if (hotkeyFilterIdx_ == 2 && hk.category != HotkeyCategory::Voice) continue;
        if (hotkeyFilterIdx_ == 3 && hk.category != HotkeyCategory::Soundboard) continue;
        if (!containsInsensitive(hk.action, hotkeySearch_) && !containsInsensitive(hk.shortcut, hotkeySearch_)) continue;

        const float rowH = 38.0f;
        const ImVec2 rp = ImGui::GetCursorScreenPos();
        const ImVec2 rMax(rp.x + w, rp.y + rowH);

        if (hk.hasConflict) {
            rdl->AddRectFilled(rp, rMax, colors::kConflictBg);
        } else if (ImGui::IsMouseHoveringRect(rp, rMax) && ImGui::IsWindowHovered()) {
            rdl->AddRectFilled(rp, rMax, IM_COL32(0x18, 0x18, 0x18, 0xff));
        }
        drawHairlineH(rdl, rp.x + pad, rMax.x - pad, rMax.y - 1.0f, colors::kHairlineSubtle);

        float rx = rp.x + pad;
        const float cy = rp.y + rowH * 0.5f;
        widgets::drawTextLeft(rdl, fonts_.uiRegular, 13.0f, ImVec2(rx, cy - 7.0f), colors::kTextPrimary, hk.action.c_str());
        rx += cAction;

        // Plain muted text for categories (NO colored category pills)
        widgets::drawTextLeft(rdl, fonts_.uiSmall, 12.0f, ImVec2(rx, cy - 6.5f), IM_COL32(0x88, 0x88, 0x88, 0xff), categoryLabel(hk.category));
        rx += cCategory;

        // Neutral #1f1f1f keycap chip (crimson ONLY on conflict)
        ImGui::PushID(hk.id.c_str());
        ImGui::SetCursorScreenPos(ImVec2(rx, rp.y + 7.0f));
        if (widgets::keycapButton("##hk_btn", fonts_, hk.shortcut.c_str(), ImVec2(116.0f, 24.0f), hk.hasConflict)) {
            openHotkeyModal(hk.id, hk.action, hk.category, hk.shortcut, true);
        }
        rx += cShortcut;

        // Plain clickable mode text (left-aligned with Mode column header)
        ImGui::SetCursorScreenPos(ImVec2(rx, rp.y + 7.0f));
        const char* mLabel = hotkeyModeLabel(hk.mode);
        const ImVec2 mSz = widgets::measureText(fonts_.uiSmall, 12.0f, mLabel);
        if (ImGui::InvisibleButton("##mode_btn", ImVec2(std::max(54.0f, mSz.x + 12.0f), 24.0f))) {
            Command cmd;
            cmd.type = CommandType::SetHotkeyMode;
            cmd.id = hk.id;
            cmd.intVal = (static_cast<int>(hk.mode) + 1) % 3;
            engine_.dispatch(cmd);
        }
        const bool mHov = ImGui::IsItemHovered();
        widgets::drawTextLeft(rdl, fonts_.uiSmall, 12.0f, ImVec2(rx, cy - 6.5f),
                              mHov ? colors::kTextPrimary : colors::kTextSecondary, mLabel);
        rx += cMode;

        if (hk.hasConflict) {
            const std::string ctext = "Conflict: " + hk.conflictWith;
            rdl->PushClipRect(ImVec2(rx, rp.y), ImVec2(rx + cStatus - pad, rMax.y), true);
            widgets::drawTextLeft(rdl, fonts_.uiSmall, 12.0f, ImVec2(rx, cy - 6.5f), colors::kCrimson, ctext.c_str());
            rdl->PopClipRect();
        } else if (hk.shortcut.empty()) {
            widgets::drawTextLeft(rdl, fonts_.uiSmall, 12.0f, ImVec2(rx, cy - 6.5f), colors::kTextSubtle, "Unbound");
        } else {
            widgets::drawTextLeft(rdl, fonts_.uiSmall, 12.0f, ImVec2(rx, cy - 6.5f), colors::kTextMuted, "Active");
        }

        ImGui::PopID();
        ImGui::SetCursorScreenPos(ImVec2(rp.x, rMax.y));
        ImGui::Dummy(ImVec2(1.0f, 0.0f));
    }

    ImGui::EndChild();
    ImGui::EndChild();
}

void AppUI::renderAudioSetupView(const UiSnapshot& snap, float w, float h) {
    ImGui::BeginChild("##setup_view", ImVec2(w, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(base, ImVec2(base.x + w, base.y + h), colors::kCanvas);

    const float pad = 28.0f;
    const float colGap = 48.0f;
    const float innerW = w - pad * 2.0f;
    const float colW = std::floor((innerW - colGap) * 0.5f);
    const float rx = pad + colW + colGap;

    widgets::drawTextLeft(dl, fonts_.uiHeading, 16.5f, ImVec2(base.x + pad, base.y + 20.0f), colors::kTextPrimary, "Audio & Setup");

    // Subtle single vertical hairline dividing the two settings columns
    drawHairlineV(dl, base.x + pad + colW + colGap * 0.5f, base.y + 62.0f, base.y + h - 28.0f, colors::kHairlineSubtle);

    // ─── LEFT COLUMN: Audio Devices + Clock & Latency (NO container cards) ───
    float ly = 66.0f;
    drawSectionRule(dl, fonts_, ImVec2(base.x + pad, base.y + ly), colW, "AUDIO DEVICES");
    ly += 34.0f;

    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + pad, base.y + ly), colors::kTextSecondary, "Input Microphone");
    ly += 20.0f;
    std::vector<const char*> inputs;
    for (const auto& s : snap.driver.inputDevices) inputs.push_back(s.c_str());
    int inIdx = snap.driver.selectedInputIdx;
    ImGui::SetCursorPos(ImVec2(pad, ly));
    if (widgets::dropdownSelect("##in_dev", fonts_, inputs.data(), static_cast<int>(inputs.size()), &inIdx, colW, 32.0f)) {
        Command cmd; cmd.type = CommandType::SetInputDevice; cmd.intVal = inIdx;
        engine_.dispatch(cmd);
    }
    ly += 44.0f;

    ImGui::SetCursorPos(ImVec2(pad, ly));
    widgets::singleMeterBar(fonts_, "INPUT", snap.meters.micRms, snap.meters.micPeak, snap.meters.micPeakHold, colW, snap.micMuted);
    ly += 34.0f;

    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + pad, base.y + ly), colors::kTextSecondary, "Monitor Output");
    ly += 20.0f;
    std::vector<const char*> mons;
    for (const auto& s : snap.driver.monitorDevices) mons.push_back(s.c_str());
    int monIdx = snap.driver.selectedMonitorIdx;
    ImGui::SetCursorPos(ImVec2(pad, ly));
    if (widgets::dropdownSelect("##mon_dev", fonts_, mons.data(), static_cast<int>(mons.size()), &monIdx, colW - 96.0f, 32.0f)) {
        Command cmd; cmd.type = CommandType::SetMonitorDevice; cmd.intVal = monIdx;
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(pad + colW - 88.0f, ly));
    if (widgets::actionButton("##test_tone", fonts_, snap.testToneActive ? "Stop tone" : "Test tone", ImVec2(88.0f, 32.0f),
                              snap.testToneActive ? widgets::ButtonStyle::DangerFlat : widgets::ButtonStyle::Neutral)) {
        Command cmd; cmd.type = CommandType::TriggerTestTone;
        engine_.dispatch(cmd);
    }
    ly += 48.0f;

    // Plain inline Virtual Output row (no nested box)
    drawHairlineH(dl, base.x + pad, base.x + pad + colW, base.y + ly, colors::kHairlineSubtle);
    ly += 12.0f;
    widgets::drawTextLeft(dl, fonts_.uiSmall, 12.0f, ImVec2(base.x + pad, base.y + ly), colors::kTextMuted, "Virtual output");
    widgets::drawTextRight(dl, fonts_.monoSmall, 11.0f, ImVec2(base.x + pad + colW, base.y + ly + 6.0f),
                           colors::kTextSecondary, snap.driver.virtualRenderName.c_str());
    ly += 52.0f;

    // Clock & Latency section
    const float latMs = (snap.driver.estimatedLatencyMs > 0.0f)
        ? snap.driver.estimatedLatencyMs
        : ((static_cast<float>(snap.driver.bufferSizeSamples) / static_cast<float>(snap.driver.sampleRateHz)) * 1000.0f * 2.0f);
    char latBuf[32];
    std::snprintf(latBuf, sizeof(latBuf), "%.1f ms round-trip", latMs);
    drawSectionRule(dl, fonts_, ImVec2(base.x + pad, base.y + ly), colW, "CLOCK & LATENCY", latBuf, colors::kCyan, true);
    ly += 34.0f;

    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + pad, base.y + ly), colors::kTextSecondary, "Sample Rate");
    ly += 20.0f;
    const char* rates[] = {"44.1 kHz", "48 kHz"};
    int rateIdx = (snap.driver.sampleRateHz == 48000) ? 1 : 0;
    ImGui::SetCursorPos(ImVec2(pad, ly));
    if (widgets::segmentedControl("##sr_seg", fonts_, rates, 2, &rateIdx, colW, 32.0f)) {
        Command cmd; cmd.type = CommandType::SetSampleRate; cmd.intVal = rateIdx == 1 ? 48000 : 44100;
        engine_.dispatch(cmd);
    }
    ly += 48.0f;

    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + pad, base.y + ly), colors::kTextSecondary, "Buffer Size (samples)");
    ly += 20.0f;
    const char* bufs[] = {"128", "256", "512", "1024"};
    const int bufVals[] = {128, 256, 512, 1024};
    int bufIdx = 0;
    for (int i = 0; i < 4; ++i) if (snap.driver.bufferSizeSamples == bufVals[i]) bufIdx = i;
    ImGui::SetCursorPos(ImVec2(pad, ly));
    if (widgets::segmentedControl("##buf_seg", fonts_, bufs, 4, &bufIdx, colW, 32.0f)) {
        Command cmd; cmd.type = CommandType::SetBufferSize; cmd.intVal = bufVals[bufIdx];
        engine_.dispatch(cmd);
    }

    // ─── RIGHT COLUMN: Virtual Driver + Application (ZERO nested boxes) ───
    float ry = 66.0f;
    const bool checking = (snap.driver.verifyTimer > 0.0f);
    const char* statusTxt = checking ? "Checking"
        : (snap.driver.state == DriverState::Ready ? "Ready"
        : (snap.driver.compatibleCableDetected ? "Compatible cable"
        : (snap.driver.usingFallback ? "Fallback active" : "Not installed")));
    const ImU32 statusDot = checking ? colors::kTextSecondary
        : (snap.driver.state == DriverState::Ready ? colors::kCyan
        : (snap.driver.compatibleCableDetected ? colors::kCyan
        : (snap.driver.usingFallback ? colors::kTextSecondary : colors::kCrimson)));
    const ImVec2 stSz = widgets::measureText(fonts_.uiSmall, 11.0f, statusTxt);
    drawSectionRule(dl, fonts_, ImVec2(base.x + rx, base.y + ry), colW, "VIRTUAL DRIVER", statusTxt, colors::kTextSecondary, false);
    dl->AddCircleFilled(ImVec2(base.x + rx + colW - stSz.x - 10.0f, base.y + ry + 5.5f), 2.5f, statusDot, 10);
    ry += 28.0f;

    widgets::drawTextLeft(dl, fonts_.uiMedium, 13.5f, ImVec2(base.x + rx, base.y + ry), colors::kTextPrimary, snap.driver.driverName.c_str());
    ry += 18.0f;
    char verBuf[128];
    std::snprintf(verBuf, sizeof(verBuf), "Version %s  |  %d kHz PCM  |  %s",
                  snap.driver.version.c_str(),
                  snap.driver.sampleRateHz / 1000,
                  snap.driver.state == DriverState::Ready ? "Kernel ready"
                  : (snap.driver.compatibleCableDetected && !snap.driver.compatibleCableLabel.empty()
                         ? snap.driver.compatibleCableLabel.c_str()
                         : "Fallback active"));
    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry), colors::kTextMuted, verBuf);
    ry += 18.0f;
    if (snap.driver.audioError && !snap.driver.errorMessage.empty()) {
        widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry), colors::kCrimson, snap.driver.errorMessage.c_str());
        ry += 22.0f;
    } else {
        const std::string routeLine = "App routes to: " + snap.driver.virtualRenderName;
        const std::string discordLine = "Select in Discord: " + snap.driver.virtualCaptureName;
        dl->PushClipRect(ImVec2(base.x + rx, base.y + ry), ImVec2(base.x + rx + colW, base.y + ry + 18.0f), true);
        widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry), colors::kTextSecondary, routeLine.c_str());
        dl->PopClipRect();
        ry += 16.0f;
        dl->PushClipRect(ImVec2(base.x + rx, base.y + ry), ImVec2(base.x + rx + colW, base.y + ry + 18.0f), true);
        widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry), colors::kTextSecondary, discordLine.c_str());
        dl->PopClipRect();
        ry += 24.0f;
    }

    const float bw = std::floor((colW - 24.0f) / 4.0f);
    ImGui::SetCursorPos(ImVec2(rx, ry));
    if (widgets::actionButton("##drv_install", fonts_, "Install", ImVec2(bw, 30.0f), widgets::ButtonStyle::Neutral)) {
        Command cmd; cmd.type = CommandType::SetDriverAction; cmd.id = "install";
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(rx + (bw + 8.0f), ry));
    if (widgets::actionButton("##drv_repair", fonts_, "Repair", ImVec2(bw, 30.0f), widgets::ButtonStyle::Neutral)) {
        Command cmd; cmd.type = CommandType::SetDriverAction; cmd.id = "repair";
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(rx + (bw + 8.0f) * 2.0f, ry));
    if (widgets::actionButton("##drv_verify", fonts_, "Verify", ImVec2(bw, 30.0f), widgets::ButtonStyle::Neutral)) {
        Command cmd; cmd.type = CommandType::SetDriverAction; cmd.id = "verify";
        engine_.dispatch(cmd);
    }
    ImGui::SetCursorPos(ImVec2(rx + (bw + 8.0f) * 3.0f, ry));
    if (widgets::actionButton("##drv_uninstall", fonts_, "Uninstall", ImVec2(colW - (bw + 8.0f) * 3.0f, 30.0f), widgets::ButtonStyle::Neutral)) {
        Command cmd; cmd.type = CommandType::SetDriverAction; cmd.id = "uninstall";
        engine_.dispatch(cmd);
    }
    ry += 44.0f;

    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry), colors::kTextSecondary, "Fallback Output");
    ry += 20.0f;
    std::vector<const char*> fbs;
    for (const auto& s : snap.driver.fallbackDevices) fbs.push_back(s.c_str());
    int fbIdx = snap.driver.selectedFallbackIdx;
    ImGui::SetCursorPos(ImVec2(rx, ry));
    if (widgets::dropdownSelect("##fb_dev", fonts_, fbs.data(), static_cast<int>(fbs.size()), &fbIdx, colW, 32.0f)) {
        Command cmd; cmd.type = CommandType::SetFallbackDevice; cmd.intVal = fbIdx;
        engine_.dispatch(cmd);
    }
    ry += 50.0f;

    // Application section (clean flat rows with 1px hairlines)
    drawSectionRule(dl, fonts_, ImVec2(base.x + rx, base.y + ry), colW, "APPLICATION");
    ry += 26.0f;

    auto prefRow = [&](const char* id, const char* title, const char* desc, bool val, const char* cmdKey, bool drawLine) {
        widgets::drawTextLeft(dl, fonts_.uiRegular, 13.0f, ImVec2(base.x + rx, base.y + ry + 5.0f), colors::kTextPrimary, title);
        widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry + 22.0f), colors::kTextMuted, desc);
        bool b = val;
        ImGui::SetCursorPos(ImVec2(rx + colW - 32.0f, ry + 13.0f));
        if (widgets::pillToggle(id, &b, colors::kCyan, 1.0f)) {
            Command cmd; cmd.type = CommandType::SetTrayOption; cmd.id = cmdKey; cmd.boolVal = b;
            engine_.dispatch(cmd);
        }
        ry += 46.0f;
        if (drawLine) {
            drawHairlineH(dl, base.x + rx, base.x + rx + colW, base.y + ry, IM_COL32(0x1e, 0x1e, 0x1e, 0xff));
            ry += 4.0f;
        }
    };

    prefRow("##pref_tray", "Minimize to system tray", "Keep audio routing active when window closes", snap.driver.startMinimizedToTray, "tray", true);
    prefRow("##pref_port", "Portable mode", "Store presets next to the executable instead of AppData", snap.driver.portableMode, "portable", true);
    prefRow("##pref_auto", "Launch at startup", "Start quietly in tray when signing in", snap.driver.autoStartWithOs, "autostart", false);

    // Subtle 1px divider + restrained zero-trace uninstall row
    drawHairlineH(dl, base.x + rx, base.x + rx + colW, base.y + ry + 4.0f, colors::kHairline);
    ry += 14.0f;
    widgets::drawTextLeft(dl, fonts_.uiRegular, 13.0f, ImVec2(base.x + rx, base.y + ry + 3.0f), colors::kTextPrimary, "Zero-trace removal");
    widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(base.x + rx, base.y + ry + 20.0f), colors::kTextMuted, "Removes driver, presets, startup shortcut & binaries");
    ImGui::SetCursorPos(ImVec2(rx + colW - 128.0f, ry + 5.0f));
    if (widgets::actionButton("##btn_uninstall_all", fonts_, "Uninstall tonebus", ImVec2(128.0f, 30.0f), widgets::ButtonStyle::DangerFlat)) {
        showUninstallModal_ = true;
    }

    ImGui::EndChild();
}

void AppUI::renderModals(const UiSnapshot& snap) {
    if (showHotkeyModal_) {
        ImGui::OpenPopup("Assign Keybind");
        showHotkeyModal_ = false;
    }

    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(400.0f, 240.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, colors::kChrome);
    ImGui::PushStyleColor(ImGuiCol_Border, colors::kHairline);

    bool hkModalOpenNow = false;
    if (ImGui::BeginPopupModal("Assign Keybind", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        hkModalOpenNow = true;
        const std::string pressed = capturePressedCombo();
        if (!pressed.empty()) hkModalCaptured_ = pressed;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();

        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float innerW = 360.0f;

        widgets::drawTextLeft(dl, fonts_.uiHeading, 15.5f, p, colors::kTextPrimary, hkModalLabel_.c_str());
        widgets::drawTextLeft(dl, fonts_.uiSmall, 12.0f, ImVec2(p.x, p.y + 22.0f), colors::kTextMuted,
                              "Press any key combination or pick a preset below.");

        const ImVec2 wMin(p.x, p.y + 48.0f);
        const ImVec2 wMax(p.x + innerW, p.y + 98.0f);
        dl->AddRectFilled(wMin, wMax, colors::kValueBox, 5.0f);
        dl->AddRect(wMin, wMax, hkModalCaptured_.empty() ? colors::kHairline : colors::kCyan, 5.0f, 0, 1.0f);
        widgets::drawTextCentered(dl, fonts_.monoLarge, 15.0f,
                                  ImVec2((wMin.x + wMax.x) * 0.5f, (wMin.y + wMax.y) * 0.5f),
                                  hkModalCaptured_.empty() ? colors::kTextMuted : colors::kTextPrimary,
                                  hkModalCaptured_.empty() ? "Listening..." : hkModalCaptured_.c_str());

        std::string conflictName;
        if (!hkModalCaptured_.empty()) {
            for (const auto& h : snap.hotkeys) {
                if (h.id == hkModalId_ || h.targetId == hkModalId_) continue;
                if (equalsInsensitive(h.shortcut, hkModalCaptured_)) { conflictName = h.action; break; }
            }
        }
        if (!conflictName.empty()) {
            std::string warn = "Conflicts with " + conflictName;
            widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(p.x, p.y + 106.0f), colors::kCrimson, warn.c_str());
        }

        const char* quick[] = {"Ctrl+Shift+8", "Ctrl+Shift+0", "Alt+F1", "F9"};
        float qx = 0.0f;
        for (int i = 0; i < 4; ++i) {
            ImGui::SetCursorPos(ImVec2(20.0f + qx, 146.0f));
            ImGui::PushID(i);
            if (widgets::keycapButton("##qhk", fonts_, quick[i], ImVec2(84.0f, 26.0f), false)) {
                hkModalCaptured_ = quick[i];
            }
            ImGui::PopID();
            qx += 92.0f;
        }

        ImGui::SetCursorPos(ImVec2(20.0f, 190.0f));
        if (widgets::actionButton("##hk_clear", fonts_, "Clear", ImVec2(76.0f, 32.0f), widgets::ButtonStyle::DangerFlat)) {
            Command cmd; cmd.type = CommandType::ClearHotkey; cmd.id = hkModalId_;
            engine_.dispatch(cmd);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetCursorPos(ImVec2(214.0f, 190.0f));
        if (widgets::actionButton("##hk_cancel", fonts_, "Cancel", ImVec2(78.0f, 32.0f), widgets::ButtonStyle::Neutral)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetCursorPos(ImVec2(300.0f, 190.0f));
        if (widgets::actionButton("##hk_save", fonts_, "Save", ImVec2(80.0f, 32.0f), widgets::ButtonStyle::AccentSolid)) {
            Command cmd; cmd.type = CommandType::SetHotkey; cmd.id = hkModalId_;
            cmd.intVal = static_cast<int>(hkModalCat_); cmd.text = hkModalCaptured_;
            engine_.dispatch(cmd);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    if (hkModalOpenNow != hkModalWasOpen_) {
        hkModalWasOpen_ = hkModalOpenNow;
        Command cap; cap.type = CommandType::SetHotkeyCaptureActive; cap.boolVal = hkModalOpenNow;
        engine_.dispatch(cap);
        if (windowCbs_.onHotkeyCaptureChanged) windowCbs_.onHotkeyCaptureChanged(hkModalOpenNow);
    }

    if (snap.showDriverModal) {
        ImGui::OpenPopup("Virtual Driver");
        Command clr; clr.type = CommandType::DismissDriverModal;
        engine_.dispatch(clr);
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(480.0f, 0.0f), ImVec2(480.0f, 520.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, colors::kChrome);
    ImGui::PushStyleColor(ImGuiCol_Border, colors::kHairline);
    if (ImGui::BeginPopupModal("Virtual Driver", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        widgets::drawTextLeft(dl, fonts_.uiHeading, 16.0f, p, colors::kTextPrimary, "tonebus Virtual Driver");
        ImGui::Dummy(ImVec2(1.0f, 28.0f));
        ImGui::PushFont(fonts_.uiRegular);
        ImGui::PushStyleColor(ImGuiCol_Text, colors::kTextSecondary);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 440.0f);
        ImGui::TextUnformatted(snap.driverModalMessage.empty()
            ? "Download tonebus-driver-x64-testsigned.zip from GitHub Actions into driver\\ next to tonebus.exe, or select a signed virtual cable (MIT Virtual Audio Driver or VB-Cable) under Fallback Output."
            : snap.driverModalMessage.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(1.0f, 16.0f));
        ImGui::SetCursorPosX(480.0f - 20.0f - 80.0f);
        if (widgets::actionButton("##drv_ok", fonts_, "OK", ImVec2(80.0f, 32.0f), widgets::ButtonStyle::Neutral)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    // Full zero-trace uninstall confirmation modal
    if (showUninstallModal_) {
        ImGui::OpenPopup("Uninstall tonebus");
        showUninstallModal_ = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(436.0f, 246.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, colors::kChrome);
    ImGui::PushStyleColor(ImGuiCol_Border, colors::kHairline);
    if (ImGui::BeginPopupModal("Uninstall tonebus", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float innerW = 396.0f;

        widgets::drawTextLeft(dl, fonts_.uiHeading, 15.5f, p, colors::kTextPrimary, "Uninstall tonebus");
        widgets::drawTextLeft(dl, fonts_.uiSmall, 12.0f, ImVec2(p.x, p.y + 24.0f), colors::kTextSecondary,
                              "This performs a full zero-trace removal of:");

        const char* items[] = {
            "1. Virtual audio driver, Driver Store package & test certificate",
            "2. %APPDATA%\\tonebus\\ presets, soundboards & config.json",
            "3. Launch at startup shortcut & legacy registry entry"
        };
        float iy = p.y + 48.0f;
        for (const char* line : items) {
            widgets::drawTextLeft(dl, fonts_.uiSmall, 11.5f, ImVec2(p.x + 6.0f, iy), colors::kTextMuted, line);
            iy += 19.0f;
        }

        drawHairlineH(dl, p.x, p.x + innerW, iy + 8.0f, colors::kHairlineSubtle);
        const float toggleY = iy + 22.0f;
        widgets::drawTextLeft(dl, fonts_.uiRegular, 12.5f, ImVec2(p.x, toggleY + 1.0f), colors::kTextPrimary,
                              "Also remove tonebus.exe and driver installer");
        ImGui::SetCursorScreenPos(ImVec2(p.x + innerW - 32.0f, toggleY));
        widgets::pillToggle("##uninst_del_bins", &uninstallDeleteBinaries_, colors::kCyan, 1.0f);

        ImGui::SetCursorPos(ImVec2(246.0f, 196.0f));
        if (widgets::actionButton("##uninst_cancel", fonts_, "Cancel", ImVec2(80.0f, 32.0f), widgets::ButtonStyle::Neutral)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetCursorPos(ImVec2(334.0f, 196.0f));
        if (widgets::actionButton("##uninst_confirm", fonts_, "Uninstall", ImVec2(82.0f, 32.0f), widgets::ButtonStyle::DangerFlat)) {
            ImGui::CloseCurrentPopup();
            if (windowCbs_.onRequestFullUninstall) {
                windowCbs_.onRequestFullUninstall(uninstallDeleteBinaries_);
            } else {
                Command toast;
                toast.type = CommandType::DismissDriverModal;
                engine_.dispatch(toast);
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    if (showAddBoardModal_) {
        ImGui::OpenPopup("New Soundboard");
        showAddBoardModal_ = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(340.0f, 152.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, colors::kChrome);
    ImGui::PushStyleColor(ImGuiCol_Border, colors::kHairline);
    if (ImGui::BeginPopupModal("New Soundboard", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
        widgets::drawTextLeft(ImGui::GetWindowDrawList(), fonts_.uiSmall, 12.0f,
                              ImGui::GetCursorScreenPos(), colors::kTextSecondary, "Board name");
        ImGui::Dummy(ImVec2(1.0f, 20.0f));
        ImGui::SetNextItemWidth(300.0f);
        const bool enterSubmit = ImGui::InputTextWithHint("##board_name_in", "e.g. Stream Alerts", newBoardName_, sizeof(newBoardName_),
                                                          ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SetCursorPos(ImVec2(156.0f, 102.0f));
        if (widgets::actionButton("##b_cancel", fonts_, "Cancel", ImVec2(78.0f, 32.0f), widgets::ButtonStyle::Neutral)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetCursorPos(ImVec2(242.0f, 102.0f));
        if (enterSubmit || widgets::actionButton("##b_create", fonts_, "Create", ImVec2(78.0f, 32.0f), widgets::ButtonStyle::AccentSolid)) {
            Command cmd; cmd.type = CommandType::AddBoard; cmd.text = newBoardName_;
            engine_.dispatch(cmd);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

void AppUI::renderToast(const UiSnapshot& snap, float winW, float winH) {
    if (snap.toastMessage.empty() || snap.toastTimer <= 0.0f) return;
    const float alpha = std::clamp(snap.toastTimer * 2.5f, 0.0f, 1.0f);
    const ImVec2 tsz = widgets::measureText(fonts_.uiRegular, 12.0f, snap.toastMessage.c_str());
    const float tw = tsz.x + 26.0f;
    const float th = 30.0f;
    const ImVec2 vp = ImGui::GetMainViewport()->WorkPos;
    const ImVec2 minP(vp.x + (winW - tw) * 0.5f, vp.y + winH - metrics::kBottomBarH - th - 12.0f);
    const ImVec2 maxP(minP.x + tw, minP.y + th);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(minP, maxP, withAlpha(colors::kControl, 0.96f * alpha), 5.0f);
    dl->AddRect(minP, maxP, withAlpha(colors::kBorderFocus, alpha), 5.0f, 0, 1.0f);
    widgets::drawTextCentered(dl, fonts_.uiRegular, 12.0f,
                              ImVec2((minP.x + maxP.x) * 0.5f, (minP.y + maxP.y) * 0.5f),
                              withAlpha(colors::kTextPrimary, alpha), snap.toastMessage.c_str());
}

}  // namespace tonebus
