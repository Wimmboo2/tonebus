#pragma once

#include <imgui.h>
#include "../core/contracts.h"

namespace tonebus::icons {

enum class UiIcon : uint8_t {
    TonebusMark = 0,
    WaveformEmblem,
    Mic,
    MicOff,
    SoundboardPad,
    Sliders,
    Keyboard,
    Gear,
    Search,
    Dice,
    ChevronDoubleRight,
    ChevronDoubleLeft,
    ChevronDown,
    Play,
    Stop,
    Plus,
    Duplicate,
    Reset,
    Trash,
    Star,
    StarFilled,
    Volume,
    VolumeMuted,
    AlertTriangle,
    Minimize,
    Maximize,
    Close,
    Keycap,
    XSmall
};

void drawUiIcon(ImDrawList* dl, UiIcon icon, ImVec2 center, float size, ImU32 color, float stroke = 1.8f);

void drawPresetIcon(ImDrawList* dl,
                    PresetIcon icon,
                    ImVec2 center,
                    float size,
                    ImU32 color,
                    ImU32 cutoutCol = IM_COL32(0x12, 0x12, 0x12, 0xff),
                    ImU32 accentCol = 0);

void drawClipIcon(ImDrawList* dl,
                  ClipIcon icon,
                  ImVec2 center,
                  float size,
                  ImU32 color,
                  ImU32 cutoutCol = IM_COL32(0x1b, 0x1b, 0x1b, 0xff),
                  ImU32 accentCol = 0);

}  // namespace tonebus::icons
