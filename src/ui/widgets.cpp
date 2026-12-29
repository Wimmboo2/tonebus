#include "widgets.h"

#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

#include "../core/eq_math.h"

namespace tonebus::widgets {

using colors::withAlpha;

namespace {

std::unordered_map<ImGuiID, float>& animMap() {
    static std::unordered_map<ImGuiID, float> m;
    return m;
}

float animateTo(ImGuiID id, float target, float speed = 20.0f) {
    auto& m = animMap();
    auto it = m.find(id);
    if (it == m.end()) {
        m[id] = target;
        return target;
    }
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
    const float k = 1.0f - std::exp(-dt * speed);
    it->second += (target - it->second) * k;
    if (std::fabs(it->second - target) < 0.002f) {
        it->second = target;
    }
    return it->second;
}

float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

void drawFlatMeterTrack(ImDrawList* dl, ImVec2 minP, ImVec2 maxP, float rms, float peak, float peakHold, bool muted) {
    const float h = maxP.y - minP.y;
    const float w = maxP.x - minP.x;
    const float r = h * 0.5f;

    dl->AddRectFilled(minP, maxP, colors::kValueBox, r);
    if (muted) return;

    const float rmsW = clamp01(rms) * w;
    const float peakW = clamp01(peak) * w;

    if (peakW > 1.5f) {
        const ImU32 peakCol = (peak > 0.90f) ? withAlpha(colors::kCrimson, 0.45f)
                                             : withAlpha(colors::kCyan, 0.28f);
        dl->AddRectFilled(minP, ImVec2(minP.x + peakW, maxP.y), peakCol, r);
    }

    if (rmsW > 1.0f) {
        const float safeEnd = std::min(rmsW, w * 0.90f);
        if (safeEnd > 1.0f) {
            dl->AddRectFilled(minP, ImVec2(minP.x + safeEnd, maxP.y), colors::kCyan, r);
        }
        if (rmsW > w * 0.90f) {
            dl->AddRectFilled(ImVec2(minP.x + w * 0.90f, minP.y),
                              ImVec2(minP.x + rmsW, maxP.y), colors::kCrimson, r);
        }
    }

    if (peakHold > 0.03f) {
        const float hx = std::clamp(minP.x + peakHold * w, minP.x + 1.0f, maxP.x - 1.5f);
        const ImU32 holdCol = (peakHold > 0.90f) ? colors::kCrimson : colors::kTextPrimary;
        dl->AddRectFilled(ImVec2(hx, minP.y - 1.0f), ImVec2(hx + 1.5f, maxP.y + 1.0f), holdCol, 0.0f);
    }
}

void drawSwitchVisual(ImDrawList* dl, ImVec2 p, float w, float h, float t, ImU32 activeColor, bool hovered) {
    const ImU32 offBg = hovered ? IM_COL32(0x3a, 0x3a, 0x3a, 0xff) : colors::kSwitchOff;
    const ImU32 bg = colors::lerp(offBg, activeColor, t);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), bg, h * 0.5f);

    const float pad = 2.5f;
    const float r = (h - pad * 2.0f) * 0.5f;
    const float x0 = p.x + pad + r;
    const float x1 = p.x + w - pad - r;
    const float tx = x0 + (x1 - x0) * t;
    const float ty = p.y + h * 0.5f;
    const ImU32 knob = colors::lerp(colors::kSwitchKnobOff, colors::kSwitchKnobOn, t);
    dl->AddCircleFilled(ImVec2(tx, ty), r, knob, 24);
}

float snapToBakedFontSize(ImFont* font, float requestedSize) {
    if (!font) return requestedSize;
    // Draw 1:1 texel-to-pixel whenever requested size is within +-1.5px of baked size.
    if (requestedSize <= 0.0f || std::fabs(requestedSize - font->FontSize) <= 1.5f) {
        return font->FontSize;
    }
    return requestedSize;
}

}  // namespace

ImVec2 measureText(ImFont* font, float size, const char* text) {
    if (!font) font = ImGui::GetFont();
    const float useSize = snapToBakedFontSize(font, size);
    return font->CalcTextSizeA(useSize, 10000.0f, 0.0f, text ? text : "");
}

void drawTextLeft(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* text) {
    if (!text || !text[0]) return;
    if (!font) font = ImGui::GetFont();
    const float useSize = snapToBakedFontSize(font, size);
    dl->AddText(font, useSize, ImVec2(std::round(pos.x), std::round(pos.y)), col, text);
}

void drawTextCentered(ImDrawList* dl, ImFont* font, float size, ImVec2 center, ImU32 col, const char* text) {
    if (!text || !text[0]) return;
    if (!font) font = ImGui::GetFont();
    const float useSize = snapToBakedFontSize(font, size);
    const ImVec2 sz = font->CalcTextSizeA(useSize, 10000.0f, 0.0f, text);
    dl->AddText(font, useSize, ImVec2(std::round(center.x - sz.x * 0.5f), std::round(center.y - sz.y * 0.5f)), col, text);
}

void drawTextRight(ImDrawList* dl, ImFont* font, float size, ImVec2 rightCenter, ImU32 col, const char* text) {
    if (!text || !text[0]) return;
    if (!font) font = ImGui::GetFont();
    const float useSize = snapToBakedFontSize(font, size);
    const ImVec2 sz = font->CalcTextSizeA(useSize, 10000.0f, 0.0f, text);
    dl->AddText(font, useSize, ImVec2(std::round(rightCenter.x - sz.x), std::round(rightCenter.y - sz.y * 0.5f)), col, text);
}

bool pillToggle(const char* id, bool* value, ImU32 activeColor, float scale) {
    const float w = 32.0f * scale;
    const float h = 17.0f * scale;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImGuiID widgetId = ImGui::GetID(id);

    ImGui::InvisibleButton(id, ImVec2(w, h));
    const bool hovered = ImGui::IsItemHovered();
    const bool pressed = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    if (pressed) *value = !(*value);

    const float t = animateTo(widgetId, *value ? 1.0f : 0.0f, 20.0f);
    drawSwitchVisual(ImGui::GetWindowDrawList(), p, w, h, t, activeColor, hovered);
    return pressed;
}

bool inlineSwitch(const char* id,
                  const ThemeFonts& fonts,
                  const char* label,
                  bool* value,
                  ImU32 activeColor) {
    ImGui::PushID(id);
    const float sw = 30.0f;
    const float sh = 16.0f;
    const float gap = 8.0f;
    const ImVec2 tsz = measureText(fonts.uiSmallMed, 12.0f, label);
    const float totalW = sw + gap + tsz.x;
    const float totalH = 26.0f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImGuiID wid = ImGui::GetID("##isw");

    const bool clicked = ImGui::InvisibleButton("##isw", ImVec2(totalW, totalH));
    const bool hovered = ImGui::IsItemHovered();
    if (clicked) *value = !(*value);

    const float t = animateTo(wid, *value ? 1.0f : 0.0f, 20.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    drawSwitchVisual(dl, ImVec2(p.x, p.y + (totalH - sh) * 0.5f), sw, sh, t, activeColor, hovered);

    const ImU32 fg = *value ? colors::kTextPrimary
                            : (hovered ? IM_COL32(0xc4, 0xc4, 0xc4, 0xff) : IM_COL32(0x8a, 0x8a, 0x8a, 0xff));
    drawTextLeft(dl, fonts.uiSmallMed, 12.0f, ImVec2(p.x + sw + gap, p.y + (totalH - tsz.y) * 0.5f), fg, label);

    ImGui::PopID();
    return clicked;
}

bool labeledSlider(const char* id,
                   const ThemeFonts& fonts,
                   const char* label,
                   float* value,
                   float minVal,
                   float maxVal,
                   float defaultVal,
                   const char* fmt,
                   float width,
                   bool disabled,
                   bool showUnitBox) {
    ImGui::PushID(id);
    const float avail = (width > 0.0f) ? width : ImGui::GetContentRegionAvail().x;
    const float totalH = 32.0f;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const float boxW = showUnitBox ? 48.0f : 0.0f;
    const float boxH = 20.0f;
    const float trackH = 3.0f;
    const float trackY = pos.y + 22.0f;
    const float trackX0 = pos.x + 5.0f;
    const float trackX1 = pos.x + avail - (showUnitBox ? (boxW + 10.0f) : 0.0f) - 5.0f;
    const float trackW = std::max(24.0f, trackX1 - trackX0);

    const ImU32 labelCol = disabled ? colors::kTextSubtle : colors::kTextSecondary;
    drawTextLeft(dl, fonts.uiSmall, 11.5f, ImVec2(pos.x, pos.y + 1.0f), labelCol, label);

    ImGui::SetCursorScreenPos(ImVec2(trackX0, pos.y + 12.0f));
    ImGui::InvisibleButton("##slider_hit", ImVec2(trackW, 18.0f));
    const bool hovered = !disabled && ImGui::IsItemHovered();
    const bool active = !disabled && ImGui::IsItemActive();
    bool changed = false;

    if (!disabled && hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        *value = defaultVal;
        changed = true;
    } else if (active) {
        const float mx = ImGui::GetIO().MousePos.x;
        const float t = clamp01((mx - trackX0) / trackW);
        const float next = minVal + t * (maxVal - minVal);
        if (std::fabs(next - *value) > 0.0001f) {
            *value = next;
            changed = true;
        }
    }

    const float norm = (maxVal > minVal) ? clamp01((*value - minVal) / (maxVal - minVal)) : 0.0f;
    const float knobX = trackX0 + norm * trackW;
    const float knobR = active ? 5.6f : (hovered ? 5.2f : 4.8f);

    // Flat 3px track
    dl->AddRectFilled(ImVec2(trackX0, trackY - trackH * 0.5f),
                      ImVec2(trackX1, trackY + trackH * 0.5f),
                      colors::kControlHover, 1.5f);

    const bool bipolar = (minVal < 0.0f && maxVal > 0.0f);
    const ImU32 fillCol = disabled ? IM_COL32(0x3a, 0x3a, 0x3a, 0xff) : colors::kCyan;
    if (bipolar) {
        const float zeroNorm = clamp01((0.0f - minVal) / (maxVal - minVal));
        const float zeroX = trackX0 + zeroNorm * trackW;
        dl->AddLine(ImVec2(zeroX, trackY - 3.5f), ImVec2(zeroX, trackY + 3.5f), IM_COL32(0x4a, 0x4a, 0x4a, 0xff), 1.0f);
        const float fx0 = std::min(zeroX, knobX);
        const float fx1 = std::max(zeroX, knobX);
        if (fx1 - fx0 > 1.0f) {
            dl->AddRectFilled(ImVec2(fx0, trackY - trackH * 0.5f),
                              ImVec2(fx1, trackY + trackH * 0.5f), fillCol, 1.5f);
        }
    } else if (norm > 0.005f) {
        dl->AddRectFilled(ImVec2(trackX0, trackY - trackH * 0.5f),
                          ImVec2(knobX, trackY + trackH * 0.5f), fillCol, 1.5f);
    }

    // Crisp white circular thumb (zero colored halo)
    dl->AddCircleFilled(ImVec2(knobX, trackY), knobR,
                        disabled ? colors::kTextMuted : colors::kTextPrimary, 24);

    // Compact borderless dark #111111 readout box (1px #3a3a3a only while dragging)
    if (showUnitBox) {
        char valBuf[32];
        std::snprintf(valBuf, sizeof(valBuf), fmt, *value);
        const ImVec2 bMin(pos.x + avail - boxW, trackY - boxH * 0.5f);
        const ImVec2 bMax(pos.x + avail, trackY + boxH * 0.5f);
        dl->AddRectFilled(bMin, bMax, colors::kValueBox, 4.0f);
        if (active) {
            dl->AddRect(bMin, bMax, IM_COL32(0x3a, 0x3a, 0x3a, 0xff), 4.0f, 0, 1.0f);
        }
        drawTextCentered(dl, fonts.monoSmall, 11.0f,
                         ImVec2((bMin.x + bMax.x) * 0.5f, (bMin.y + bMax.y) * 0.5f),
                         disabled ? colors::kTextSubtle : IM_COL32(0xcc, 0xcc, 0xcc, 0xff), valBuf);
    }

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + totalH));
    ImGui::Dummy(ImVec2(avail, 0.0f));
    ImGui::PopID();
    return changed;
}

bool searchInput(const char* id,
                 const ThemeFonts& fonts,
                 char* buf,
                 size_t bufSize,
                 const char* placeholder,
                 float width,
                 float height) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const bool hasText = buf && buf[0] != '\0';
    const float clearW = hasText ? 22.0f : 0.0f;

    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), colors::kInputBg, 6.0f);
    icons::drawUiIcon(dl, icons::UiIcon::Search, ImVec2(p.x + 16.0f, p.y + height * 0.5f), 13.0f, colors::kTextMuted, 1.6f);

    ImGui::SetCursorScreenPos(ImVec2(p.x + 29.0f, p.y + (height - 20.0f) * 0.5f - 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, colors::kTextMuted);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 3.0f));
    ImGui::PushFont(fonts.uiRegular);
    ImGui::SetNextItemWidth(std::max(30.0f, width - 36.0f - clearW));
    const bool changed = ImGui::InputTextWithHint("##input", placeholder, buf, bufSize);
    const bool focused = ImGui::IsItemActive();
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(5);

    if (focused) {
        dl->AddRect(p, ImVec2(p.x + width, p.y + height), IM_COL32(0x38, 0x38, 0x38, 0xff), 6.0f, 0, 1.0f);
    }

    bool cleared = false;
    if (hasText) {
        const ImVec2 cMin(p.x + width - clearW - 3.0f, p.y + 4.0f);
        ImGui::SetCursorScreenPos(cMin);
        if (ImGui::InvisibleButton("##clear", ImVec2(clearW, height - 8.0f))) {
            buf[0] = '\0';
            cleared = true;
        }
        const bool chov = ImGui::IsItemHovered();
        icons::drawUiIcon(dl, icons::UiIcon::XSmall, ImVec2(cMin.x + clearW * 0.5f, p.y + height * 0.5f),
                          11.0f, chov ? colors::kTextPrimary : colors::kTextMuted, 1.6f);
    }

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + height));
    ImGui::Dummy(ImVec2(width, 0.0f));
    ImGui::PopID();
    return changed || cleared;
}

bool dropdownSelect(const char* id,
                    const ThemeFonts& fonts,
                    const char* const* items,
                    int itemCount,
                    int* selectedIdx,
                    float width,
                    float height,
                    const char* prefixLabel,
                    ImU32 bgColor) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const char* current = (*selectedIdx >= 0 && *selectedIdx < itemCount) ? items[*selectedIdx] : "Select";
    const bool clicked = ImGui::InvisibleButton("##dd_btn", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool isOpen = ImGui::IsPopupOpen("##dd_popup");
    if (clicked) ImGui::OpenPopup("##dd_popup");

    const ImU32 bg = (hovered || isOpen) ? colors::kControlHover : bgColor;
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), bg, metrics::kControlRadius);

    float tx = p.x + 11.0f;
    if (prefixLabel && prefixLabel[0]) {
        const ImVec2 psz = measureText(fonts.uiSmall, 11.5f, prefixLabel);
        drawTextLeft(dl, fonts.uiSmall, 11.5f, ImVec2(tx, p.y + (height - psz.y) * 0.5f), colors::kTextMuted, prefixLabel);
        tx += psz.x + 6.0f;
    }

    dl->PushClipRect(ImVec2(tx, p.y), ImVec2(p.x + width - 24.0f, p.y + height), true);
    const ImVec2 csz = measureText(fonts.uiMedium, 12.5f, current);
    drawTextLeft(dl, fonts.uiMedium, 12.5f, ImVec2(tx, p.y + (height - csz.y) * 0.5f), colors::kTextPrimary, current);
    dl->PopClipRect();

    icons::drawUiIcon(dl, icons::UiIcon::ChevronDown,
                      ImVec2(p.x + width - 13.0f, p.y + height * 0.5f), 10.0f,
                      isOpen ? colors::kCyan : colors::kTextSecondary, 1.6f);

    bool changed = false;
    ImGui::SetNextWindowPos(ImVec2(p.x, p.y + height + 3.0f));
    ImGui::SetNextWindowSize(ImVec2(std::max(width, 136.0f), 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, colors::kChrome);
    ImGui::PushStyleColor(ImGuiCol_Border, colors::kHairline);

    if (ImGui::BeginPopup("##dd_popup")) {
        for (int i = 0; i < itemCount; ++i) {
            ImGui::PushID(i);
            const bool isSel = (i == *selectedIdx);
            const ImVec2 ip = ImGui::GetCursorScreenPos();
            const float iw = ImGui::GetContentRegionAvail().x;
            const float ih = 28.0f;
            const bool pick = ImGui::InvisibleButton("##opt", ImVec2(iw, ih));
            const bool ihov = ImGui::IsItemHovered();
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            if (isSel || ihov) {
                pdl->AddRectFilled(ip, ImVec2(ip.x + iw, ip.y + ih),
                                   isSel ? colors::kHairline : colors::kControl, 4.0f);
            }
            const ImVec2 tsz = measureText(fonts.uiRegular, 12.5f, items[i]);
            drawTextLeft(pdl, isSel ? fonts.uiMedium : fonts.uiRegular, 12.5f,
                         ImVec2(ip.x + 10.0f, ip.y + (ih - tsz.y) * 0.5f),
                         isSel ? colors::kCyan : colors::kTextPrimary, items[i]);
            if (pick) {
                *selectedIdx = i;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + height));
    ImGui::Dummy(ImVec2(width, 0.0f));
    ImGui::PopID();
    return changed;
}

bool segmentedControl(const char* id,
                      const ThemeFonts& fonts,
                      const char* const* labels,
                      int count,
                      int* selectedIdx,
                      float width,
                      float height) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), IM_COL32(0x14, 0x14, 0x14, 0xff), metrics::kControlRadius);

    const float segW = (width - 4.0f) / static_cast<float>(std::max(1, count));
    bool changed = false;

    for (int i = 0; i < count; ++i) {
        ImGui::PushID(i);
        const ImVec2 sMin(p.x + 2.0f + segW * static_cast<float>(i), p.y + 2.0f);
        const ImVec2 sMax(sMin.x + segW, p.y + height - 2.0f);
        ImGui::SetCursorScreenPos(sMin);
        const bool clicked = ImGui::InvisibleButton("##seg", ImVec2(segW, height - 4.0f));
        const bool hovered = ImGui::IsItemHovered();
        const bool selected = (i == *selectedIdx);

        if (selected) {
            dl->AddRectFilled(sMin, sMax, IM_COL32(0x28, 0x28, 0x28, 0xff), 4.0f);
            dl->AddRectFilled(ImVec2(sMin.x + 10.0f, sMax.y - 2.0f),
                              ImVec2(sMax.x - 10.0f, sMax.y), colors::kCyan, 1.0f);
        } else if (hovered) {
            dl->AddRectFilled(sMin, sMax, colors::kInputBg, 4.0f);
        }

        drawTextCentered(dl, selected ? fonts.uiSmallMed : fonts.uiSmall, 11.5f,
                         ImVec2((sMin.x + sMax.x) * 0.5f, (sMin.y + sMax.y) * 0.5f - (selected ? 0.5f : 0.0f)),
                         selected ? colors::kTextPrimary : (hovered ? colors::kTextIconIdle : colors::kTextSecondary),
                         labels[i]);

        if (clicked && !selected) {
            *selectedIdx = i;
            changed = true;
        }
        ImGui::PopID();
    }

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + height));
    ImGui::Dummy(ImVec2(width, 0.0f));
    ImGui::PopID();
    return changed;
}

bool actionButton(const char* id,
                  const ThemeFonts& fonts,
                  const char* label,
                  ImVec2 size,
                  ButtonStyle style,
                  bool hasIcon,
                  icons::UiIcon icon,
                  bool useMono) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    ImU32 bg = colors::kControl;
    ImU32 fg = colors::kTextPrimary;

    switch (style) {
        case ButtonStyle::Neutral:
            bg = held ? colors::kControlActive : (hovered ? IM_COL32(0x2d, 0x2d, 0x2d, 0xff) : IM_COL32(0x24, 0x24, 0x24, 0xff));
            fg = colors::kTextPrimary;
            break;
        case ButtonStyle::Ghost:
            bg = held ? colors::kControlHover : (hovered ? IM_COL32(0x22, 0x22, 0x22, 0xff) : IM_COL32(0, 0, 0, 0));
            fg = hovered ? colors::kTextPrimary : colors::kTextSecondary;
            break;
        case ButtonStyle::AccentSolid:
            bg = held ? colors::lerp(colors::kCyan, IM_COL32(0, 0, 0, 255), 0.14f)
                      : (hovered ? colors::kCyanHover : colors::kCyan);
            fg = colors::kTextOnAccent;
            break;
        case ButtonStyle::DangerFlat:
            bg = held ? IM_COL32(0x42, 0x24, 0x24, 0xff)
                      : (hovered ? colors::kStopBgHover : colors::kStopBg);
            fg = colors::kStopFg;
            break;
    }

    if ((bg >> 24) > 0) {
        dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), bg, metrics::kControlRadius);
    }

    ImFont* font = useMono ? fonts.monoSmall : fonts.uiMedium;
    const float fontSize = useMono ? 11.0f : 12.5f;
    const ImVec2 tsz = measureText(font, fontSize, label);
    const float iconSize = 12.5f;
    const float iconGap = (hasIcon && label && label[0]) ? 6.0f : 0.0f;
    const float contentW = (hasIcon ? iconSize : 0.0f) + iconGap + tsz.x;
    float cx = p.x + (size.x - contentW) * 0.5f;
    const float cy = p.y + size.y * 0.5f;

    if (hasIcon) {
        icons::drawUiIcon(dl, icon, ImVec2(cx + iconSize * 0.5f, cy), iconSize, fg, 1.7f);
        cx += iconSize + iconGap;
    }
    if (label && label[0]) {
        drawTextLeft(dl, font, fontSize, ImVec2(std::floor(cx), std::floor(cy - tsz.y * 0.5f)), fg, label);
    }
    return clicked;
}

bool iconButton(const char* id,
                ImVec2 size,
                icons::UiIcon icon,
                ImU32 iconColor,
                bool filled,
                const char* tooltip,
                bool danger) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    if (danger) {
        const ImU32 bg = held ? IM_COL32(0x42, 0x24, 0x24, 0xff)
                              : (hovered ? colors::kStopBgHover : colors::kStopBg);
        dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), bg, metrics::kControlRadius);
    } else if (filled) {
        const ImU32 bg = held ? colors::kControlActive
                              : (hovered ? IM_COL32(0x2d, 0x2d, 0x2d, 0xff) : IM_COL32(0x24, 0x24, 0x24, 0xff));
        dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), bg, metrics::kControlRadius);
    } else if (hovered || held) {
        dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y),
                          held ? colors::kControlHover : IM_COL32(0x22, 0x22, 0x22, 0xff), metrics::kControlRadius);
    }

    const ImU32 ic = danger ? colors::kStopFg : (hovered ? colors::kTextPrimary : iconColor);
    const float isz = std::min(size.x, size.y) * 0.46f;
    icons::drawUiIcon(dl, icon, ImVec2(p.x + size.x * 0.5f, p.y + size.y * 0.5f), isz, ic, 1.65f);

    if (hovered && tooltip && tooltip[0]) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(tooltip);
        ImGui::EndTooltip();
    }
    return clicked;
}

VoiceTileResult voiceTile(const char* id,
                          const ThemeFonts& fonts,
                          const VoicePreset& preset,
                          bool selected,
                          ImVec2 size) {
    VoiceTileResult res;
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 pMax(p.x + size.x, p.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const ImVec2 iconCenter(p.x + size.x * 0.5f, p.y + 42.0f);
    const float ringR = 35.0f;
    const ImVec2 nameCenter(p.x + size.x * 0.5f, p.y + 92.0f);
    const ImVec2 kbCenter(p.x + size.x * 0.5f, p.y + 110.0f);

    const ImVec2 kbMin(p.x + 12.0f, p.y + 101.0f);
    const ImVec2 kbMax(pMax.x - 12.0f, p.y + 121.0f);
    const bool kbHover = ImGui::IsMouseHoveringRect(kbMin, kbMax) && ImGui::IsWindowHovered();

    ImGui::SetCursorScreenPos(p);
    const bool pressed = ImGui::InvisibleButton("##vtile", size);
    const bool hovered = ImGui::IsItemHovered();

    if (pressed) {
        if (kbHover) res.keybindClicked = true;
        else res.clicked = true;
    }

    // Borderless floating icon: ONLY hover halo (#1b1b1b circle) or selected 2px #00d4ff ring.
    ImU32 cutout = colors::kCanvas;
    if (selected) {
        dl->AddCircle(iconCenter, ringR, colors::kCyan, 48, 2.0f);
    } else if (hovered) {
        dl->AddCircleFilled(iconCenter, ringR, colors::kPadSurface, 48);
        cutout = colors::kPadSurface;
    }

    const ImU32 fg = selected ? colors::kTextPrimary
                              : (hovered ? IM_COL32(0xe6, 0xe6, 0xe6, 0xff) : colors::kTextIconIdle);
    const ImU32 accent = selected ? colors::kCyan : 0;
    icons::drawPresetIcon(dl, preset.icon, iconCenter, 46.0f, fg, cutout, accent);

    // Preset name
    drawTextCentered(dl, fonts.uiMedium, 12.5f, nameCenter,
                     selected ? colors::kTextPrimary : IM_COL32(0xd0, 0xd0, 0xd0, 0xff),
                     preset.name.c_str());

    // Plain muted hotkey text or Add keybind (NO pill box, NO border)
    const bool hasKey = !preset.hotkey.empty();
    const char* kbText = hasKey ? preset.hotkey.c_str() : "Add keybind";
    ImFont* kbFont = hasKey ? fonts.monoSmall : fonts.uiSmall;
    const float kbSize = hasKey ? 10.5f : 11.0f;
    const ImU32 kbCol = hasKey ? (kbHover ? IM_COL32(0xcc, 0xcc, 0xcc, 0xff) : IM_COL32(0x7a, 0x7a, 0x7a, 0xff))
                               : (kbHover ? colors::kTextSecondary : colors::kTextSubtle);
    drawTextCentered(dl, kbFont, kbSize, kbCenter, kbCol, kbText);

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + size.y));
    ImGui::Dummy(ImVec2(size.x, 0.0f));
    ImGui::PopID();
    return res;
}

ClipTileResult soundClipTile(const char* id,
                             const ThemeFonts& fonts,
                             const SoundClip& clip,
                             bool selected,
                             ImVec2 size) {
    ClipTileResult res;
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 pMax(p.x + size.x, p.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const ImVec2 kbCenter(p.x + size.x * 0.5f, pMax.y - 21.0f);
    const ImVec2 kbMin(p.x + 12.0f, pMax.y - 31.0f);
    const ImVec2 kbMax(pMax.x - 12.0f, pMax.y - 10.0f);
    const ImVec2 stopCenter(pMax.x - 16.0f, p.y + 15.0f);
    const ImVec2 stopMin(stopCenter.x - 10.0f, stopCenter.y - 10.0f);
    const ImVec2 stopMax(stopCenter.x + 10.0f, stopCenter.y + 10.0f);

    const bool kbHover = ImGui::IsMouseHoveringRect(kbMin, kbMax) && ImGui::IsWindowHovered();
    const bool stopHover = clip.isPlaying && ImGui::IsMouseHoveringRect(stopMin, stopMax) && ImGui::IsWindowHovered();

    ImGui::SetCursorScreenPos(p);
    const bool pressed = ImGui::InvisibleButton("##clip", size);
    const bool hovered = ImGui::IsItemHovered();

    if (pressed) {
        if (stopHover) res.stopClicked = true;
        else if (kbHover) res.keybindClicked = true;
        else res.clicked = true;
    }

    const ImU32 bg = clip.isPlaying ? colors::kPadPlaying
                                    : (hovered ? colors::kPadHover : colors::kPadSurface);
    dl->AddRectFilled(p, pMax, bg, metrics::kPadRadius);
    if (selected && !clip.isPlaying) {
        dl->AddRect(p, pMax, IM_COL32(0x38, 0x38, 0x38, 0xff), metrics::kPadRadius, 0, 1.0f);
    }

    // Top-left mono duration
    char durBuf[24];
    if (clip.isPlaying) {
        std::snprintf(durBuf, sizeof(durBuf), "%.1fs", clip.playProgress * clip.durationSec);
    } else {
        std::snprintf(durBuf, sizeof(durBuf), "%.1fs", clip.durationSec);
    }
    drawTextLeft(dl, fonts.monoSmall, 10.5f, ImVec2(p.x + 10.0f, p.y + 9.0f),
                 clip.isPlaying ? colors::kCyan : colors::kTextSubtle, durBuf);

    // Top-right subtle stop control ONLY when playing and hovered
    if (clip.isPlaying && hovered) {
        icons::drawUiIcon(dl, icons::UiIcon::Stop, stopCenter, 9.5f,
                          stopHover ? colors::kStopFg : colors::kTextSecondary, 1.5f);
    }

    // Bold sculptural icon directly on pad surface (NO decorative square/circle)
    const ImVec2 iconCenter(p.x + size.x * 0.5f, p.y + 52.0f);
    const ImU32 icCol = clip.isPlaying ? colors::kTextPrimary : IM_COL32(0xcc, 0xcc, 0xcc, 0xff);
    icons::drawClipIcon(dl, clip.icon, iconCenter, 30.0f, icCol, bg, clip.isPlaying ? colors::kCyan : 0);

    // Clip title
    drawTextCentered(dl, fonts.uiMedium, 12.5f, ImVec2(p.x + size.x * 0.5f, p.y + 89.0f),
                     IM_COL32(0xe8, 0xe8, 0xe8, 0xff), clip.name.c_str());

    // Plain muted hotkey (NO pill box)
    const bool hasKey = !clip.hotkey.empty();
    const char* kbText = hasKey ? clip.hotkey.c_str() : "Add keybind";
    drawTextCentered(dl, hasKey ? fonts.monoSmall : fonts.uiSmall, hasKey ? 10.5f : 11.0f, kbCenter,
                     kbHover ? colors::kTextSecondary : (hasKey ? colors::kTextMuted : colors::kTextSubtle),
                     kbText);

    // Crisp 3px bottom #00d4ff progress bar when playing
    if (clip.isPlaying) {
        dl->PushClipRect(p, pMax, true);
        const float barY0 = pMax.y - 3.0f;
        const float barW = size.x * clamp01(clip.playProgress);
        dl->AddRectFilled(ImVec2(p.x, barY0), ImVec2(pMax.x, pMax.y), IM_COL32(0x18, 0x18, 0x18, 0xff), 0.0f);
        dl->AddRectFilled(ImVec2(p.x, barY0), ImVec2(p.x + barW, pMax.y), colors::kCyan, 0.0f);
        dl->PopClipRect();
    }

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + size.y));
    ImGui::Dummy(ImVec2(size.x, 0.0f));
    ImGui::PopID();
    return res;
}

void dualLevelMeter(const ThemeFonts& fonts,
                    const MeterState& meters,
                    bool micMuted,
                    float width) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float labelW = 28.0f;
    const float barW = std::max(44.0f, width - labelW);
    const float barH = 4.0f;

    const ImVec2 micLabelSz = measureText(fonts.monoSmall, 10.0f, "MIC");
    drawTextLeft(dl, fonts.monoSmall, 10.0f, ImVec2(p.x, p.y + 3.0f - micLabelSz.y * 0.5f),
                 micMuted ? colors::kCrimson : colors::kTextMuted, "MIC");
    drawFlatMeterTrack(dl,
                       ImVec2(p.x + labelW, p.y + 1.0f),
                       ImVec2(p.x + labelW + barW, p.y + 1.0f + barH),
                       meters.micRms, meters.micPeak, meters.micPeakHold, micMuted);

    const float row2Y = p.y + 11.0f;
    const ImVec2 outLabelSz = measureText(fonts.monoSmall, 10.0f, "OUT");
    drawTextLeft(dl, fonts.monoSmall, 10.0f, ImVec2(p.x, row2Y + 3.0f - outLabelSz.y * 0.5f),
                 colors::kTextMuted, "OUT");
    drawFlatMeterTrack(dl,
                       ImVec2(p.x + labelW, row2Y + 1.0f),
                       ImVec2(p.x + labelW + barW, row2Y + 1.0f + barH),
                       meters.outRms, meters.outPeak, meters.outPeakHold, false);

    ImGui::Dummy(ImVec2(width, 18.0f));
}

void singleMeterBar(const ThemeFonts& fonts,
                    const char* label,
                    float rms,
                    float peak,
                    float peakHold,
                    float width,
                    bool muted) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float labelW = (label && label[0]) ? 42.0f : 0.0f;
    const float barW = std::max(60.0f, width - labelW - 48.0f);

    if (labelW > 0.0f) {
        const ImVec2 lsz = measureText(fonts.monoSmall, 10.5f, label);
        drawTextLeft(dl, fonts.monoSmall, 10.5f, ImVec2(p.x, p.y + 7.0f - lsz.y * 0.5f),
                     muted ? colors::kCrimson : colors::kTextMuted, label);
    }

    drawFlatMeterTrack(dl,
                       ImVec2(p.x + labelW, p.y + 5.0f),
                       ImVec2(p.x + labelW + barW, p.y + 9.0f),
                       rms, peak, peakHold, muted);

    char dbBuf[24];
    if (muted || peak < 0.004f) {
        std::snprintf(dbBuf, sizeof(dbBuf), "-inf");
    } else {
        const float db = std::max(-60.0f, 20.0f * std::log10(peak));
        std::snprintf(dbBuf, sizeof(dbBuf), "%.0f dB", db);
    }
    drawTextRight(dl, fonts.monoSmall, 10.5f, ImVec2(p.x + width, p.y + 7.0f),
                  peak > 0.90f ? colors::kCrimson : colors::kTextMuted, dbBuf);

    ImGui::Dummy(ImVec2(width, 14.0f));
}

void eqResponseCurve(ImDrawList* dl,
                     ImVec2 pos,
                     ImVec2 size,
                     float lowDb,
                     float midDb,
                     float highDb,
                     bool enabled) {
    const ImVec2 pMax(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(pos, pMax, colors::kValueBox, 4.0f);
    dl->AddRect(pos, pMax, IM_COL32(0x22, 0x22, 0x22, 0xff), 4.0f, 0, 1.0f);

    const float midY = pos.y + size.y * 0.5f;
    dl->AddLine(ImVec2(pos.x + 8.0f, midY), ImVec2(pMax.x - 8.0f, midY), colors::kHairlineSubtle, 1.0f);

    constexpr int kPts = 40;
    ImVec2 pts[kPts];
    const float gainScale = (size.y * 0.36f) / 14.0f;
    for (int i = 0; i < kPts; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kPts - 1);
        const float freqHz = 30.0f * std::pow(18000.0f / 30.0f, t);
        const float db = enabled ? eq::chainMagnitudeDb(freqHz, 48000.0f, lowDb, midDb, highDb) : 0.0f;
        pts[i] = ImVec2(pos.x + 8.0f + t * (size.x - 16.0f),
                        std::clamp(midY - db * gainScale, pos.y + 7.0f, pMax.y - 7.0f));
    }

    const ImU32 lineCol = enabled ? colors::kCyan : colors::kTextSubtle;
    const ImU32 fillCol = enabled ? colors::kCyanArea : withAlpha(colors::kTextSubtle, 0.08f);

    const ImDrawListFlags prevFlags = dl->Flags;
    dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
    for (int i = 0; i < kPts - 1; ++i) {
        const ImVec2 a = pts[i];
        const ImVec2 b = pts[i + 1];
        dl->AddQuadFilled(a, b, ImVec2(b.x, midY), ImVec2(a.x, midY), fillCol);
    }
    dl->Flags = prevFlags;
    dl->AddPolyline(pts, kPts, lineCol, 0, 2.0f);
}

bool keycapButton(const char* id,
                  const ThemeFonts& fonts,
                  const char* shortcut,
                  ImVec2 size,
                  bool conflict) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();

    const bool empty = (!shortcut || !shortcut[0]);
    const char* label = empty ? "Unbound" : shortcut;

    ImU32 bg = empty ? IM_COL32(0, 0, 0, 0) : (hovered ? colors::kControlHover : colors::kKeycapBg);
    ImU32 border = empty ? IM_COL32(0, 0, 0, 0) : colors::kKeycapBorder;
    ImU32 fg = empty ? colors::kTextSubtle : colors::kTextPrimary;

    if (conflict) {
        bg = hovered ? colors::kStopBgHover : IM_COL32(0x2a, 0x16, 0x16, 0xff);
        border = colors::kCrimson;
        fg = colors::kStopFg;
    }

    if ((bg >> 24) > 0) {
        dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), bg, 4.0f);
    }
    if ((border >> 24) > 0) {
        dl->AddRect(p, ImVec2(p.x + size.x, p.y + size.y), border, 4.0f, 0, 1.0f);
    }
    drawTextCentered(dl, fonts.monoSmall, 11.0f,
                     ImVec2(p.x + size.x * 0.5f, p.y + size.y * 0.5f), fg, label);
    return clicked;
}

}  // namespace tonebus::widgets
