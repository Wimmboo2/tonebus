#pragma once

#include <imgui.h>
#include "../core/contracts.h"

namespace tonebus {

namespace colors {

// True neutral obsidian / charcoal planes (zero blue tint)
constexpr ImU32 kTopBarBg        = IM_COL32(0x0e, 0x0e, 0x0e, 0xff);  // #0e0e0e
constexpr ImU32 kValueBox        = IM_COL32(0x11, 0x11, 0x11, 0xff);  // #111111
constexpr ImU32 kCanvas          = IM_COL32(0x12, 0x12, 0x12, 0xff);  // #121212
constexpr ImU32 kRackSurface     = IM_COL32(0x16, 0x16, 0x16, 0xff);  // #161616
constexpr ImU32 kChrome          = IM_COL32(0x1a, 0x1a, 0x1a, 0xff);  // #1a1a1a
constexpr ImU32 kPadSurface      = IM_COL32(0x1b, 0x1b, 0x1b, 0xff);  // #1b1b1b
constexpr ImU32 kInputBg         = IM_COL32(0x1e, 0x1e, 0x1e, 0xff);  // #1e1e1e
constexpr ImU32 kPadHover        = IM_COL32(0x21, 0x21, 0x21, 0xff);  // #212121
constexpr ImU32 kPadPlaying      = IM_COL32(0x24, 0x24, 0x24, 0xff);  // #242424
constexpr ImU32 kControl         = IM_COL32(0x23, 0x23, 0x23, 0xff);  // #232323
constexpr ImU32 kControlHover    = IM_COL32(0x2b, 0x2b, 0x2b, 0xff);  // #2b2b2b
constexpr ImU32 kControlActive   = IM_COL32(0x33, 0x33, 0x33, 0xff);  // #333333

// Single-pixel structural hairlines
constexpr ImU32 kHairline        = IM_COL32(0x26, 0x26, 0x26, 0xff);  // #262626
constexpr ImU32 kHairlineSubtle  = IM_COL32(0x20, 0x20, 0x20, 0xff);  // #202020
constexpr ImU32 kBorderFocus     = IM_COL32(0x36, 0x36, 0x36, 0xff);  // #363636

// Calm neutral typography
constexpr ImU32 kTextPrimary     = IM_COL32(0xf2, 0xf2, 0xf2, 0xff);  // #f2f2f2
constexpr ImU32 kTextIconIdle    = IM_COL32(0xc8, 0xc8, 0xc8, 0xff);  // #c8c8c8
constexpr ImU32 kTextSecondary   = IM_COL32(0x99, 0x99, 0x99, 0xff);  // #999999
constexpr ImU32 kTextMuted       = IM_COL32(0x66, 0x66, 0x66, 0xff);  // #666666
constexpr ImU32 kTextSubtle      = IM_COL32(0x5e, 0x5e, 0x5e, 0xff);  // #5e5e5e
constexpr ImU32 kTextOnAccent    = IM_COL32(0x0a, 0x0a, 0x0a, 0xff);  // #0a0a0a

// Single restrained primary accent: electric cyan
constexpr ImU32 kCyan            = IM_COL32(0x00, 0xd4, 0xff, 0xff);  // #00d4ff
constexpr ImU32 kCyanHover       = IM_COL32(0x33, 0xdf, 0xff, 0xff);  // #33dfff
constexpr ImU32 kCyanArea        = IM_COL32(0x00, 0xd4, 0xff, 0x22);  // EQ fill only

// Semantic danger ONLY (conflicts, clipping peak, delete / stop actions)
constexpr ImU32 kCrimson         = IM_COL32(0xe5, 0x48, 0x4d, 0xff);  // #e5484d
constexpr ImU32 kStopBg          = IM_COL32(0x2a, 0x1c, 0x1c, 0xff);  // #2a1c1c
constexpr ImU32 kStopBgHover     = IM_COL32(0x38, 0x22, 0x22, 0xff);  // #382222
constexpr ImU32 kStopFg          = IM_COL32(0xff, 0x6b, 0x6b, 0xff);  // #ff6b6b
constexpr ImU32 kConflictBg      = IM_COL32(0xe5, 0x48, 0x4d, 0x16);  // flat subtle tint
constexpr ImU32 kConflictBanner  = IM_COL32(0x22, 0x15, 0x15, 0xff);  // #221515
constexpr ImU32 kConflictRule    = IM_COL32(0x38, 0x1d, 0x1d, 0xff);  // #381d1d

// Switch neutrals
constexpr ImU32 kSwitchOff       = IM_COL32(0x2e, 0x2e, 0x2e, 0xff);  // #2e2e2e
constexpr ImU32 kSwitchKnobOff   = IM_COL32(0x88, 0x88, 0x88, 0xff);  // #888888
constexpr ImU32 kSwitchKnobOn    = IM_COL32(0x0e, 0x0e, 0x0e, 0xff);  // #0e0e0e

// Keycap neutral surface
constexpr ImU32 kKeycapBg        = IM_COL32(0x1f, 0x1f, 0x1f, 0xff);  // #1f1f1f
constexpr ImU32 kKeycapBorder    = IM_COL32(0x2c, 0x2c, 0x2c, 0xff);  // #2c2c2c

inline ImU32 withAlpha(ImU32 col, float alpha01) {
    const float clamped = alpha01 < 0.0f ? 0.0f : (alpha01 > 1.0f ? 1.0f : alpha01);
    const ImU32 a = static_cast<ImU32>(clamped * 255.0f + 0.5f);
    return (col & 0x00ffffffu) | ((a & 0xffu) << 24);
}

inline ImU32 lerp(ImU32 a, ImU32 b, float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    const int ar = (a >> 0) & 0xff, ag = (a >> 8) & 0xff, ab = (a >> 16) & 0xff, aa = (a >> 24) & 0xff;
    const int br = (b >> 0) & 0xff, bg = (b >> 8) & 0xff, bb = (b >> 16) & 0xff, ba = (b >> 24) & 0xff;
    return IM_COL32(
        static_cast<ImU32>(ar + (br - ar) * t),
        static_cast<ImU32>(ag + (bg - ag) * t),
        static_cast<ImU32>(ab + (bb - ab) * t),
        static_cast<ImU32>(aa + (ba - aa) * t));
}

ImU32 accentColorFor(AccentTint tint);

}  // namespace colors

namespace metrics {
constexpr float kTopBarH         = 36.0f;
constexpr float kBottomBarH      = 42.0f;
constexpr float kRailCollapsedW  = 54.0f;
constexpr float kRailExpandedW   = 176.0f;
constexpr float kInspectorW      = 270.0f;
constexpr float kControlRadius   = 5.0f;
constexpr float kPadRadius       = 6.0f;
constexpr float kPad             = 20.0f;
constexpr float kGap             = 10.0f;
}  // namespace metrics

struct ThemeFonts {
    ImFont* uiRegular  = nullptr;  // 13 Inter Regular
    ImFont* uiMedium   = nullptr;  // 13 Inter Medium
    ImFont* uiTitle    = nullptr;  // 14 Inter Medium
    ImFont* uiHeading  = nullptr;  // 16 Inter Medium
    ImFont* uiSmall    = nullptr;  // 12 Inter Regular
    ImFont* uiSmallMed = nullptr;  // 12 Inter Medium
    ImFont* uiLabel    = nullptr;  // 11 Inter Medium
    ImFont* mono       = nullptr;  // 12 JetBrains Mono Regular
    ImFont* monoLarge  = nullptr;  // 15 JetBrains Mono Regular
    ImFont* monoSmall  = nullptr;  // 11 JetBrains Mono Regular

    static ThemeFonts load();
};

void applyImGuiTheme();

}  // namespace tonebus
