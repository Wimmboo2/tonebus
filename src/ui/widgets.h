#pragma once

#include <imgui.h>
#include <cstddef>
#include "icons.h"
#include "theme.h"

namespace tonebus::widgets {

void drawTextLeft(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* text);
void drawTextCentered(ImDrawList* dl, ImFont* font, float size, ImVec2 center, ImU32 col, const char* text);
void drawTextRight(ImDrawList* dl, ImFont* font, float size, ImVec2 rightCenter, ImU32 col, const char* text);
ImVec2 measureText(ImFont* font, float size, const char* text);

// Flat native switch (32 x 17 default, zero border, zero glow).
bool pillToggle(const char* id, bool* value, ImU32 activeColor = colors::kCyan, float scale = 1.0f);

// Bare inline switch + label for bottom bar (NO pill box, NO border).
bool inlineSwitch(const char* id,
                  const ThemeFonts& fonts,
                  const char* label,
                  bool* value,
                  ImU32 activeColor = colors::kCyan);

// Slim 3px slider with crisp white circular thumb and borderless #111111 numeric readout box.
// Double-click resets to defaultVal.
bool labeledSlider(const char* id,
                   const ThemeFonts& fonts,
                   const char* label,
                   float* value,
                   float minVal,
                   float maxVal,
                   float defaultVal,
                   const char* fmt,
                   float width = -1.0f,
                   bool disabled = false,
                   bool showUnitBox = true);

// Flat rounded search input (#1e1e1e, border only on focus).
bool searchInput(const char* id,
                 const ThemeFonts& fonts,
                 char* buf,
                 size_t bufSize,
                 const char* placeholder,
                 float width,
                 float height = 32.0f);

// Flat dropdown select button + crisp #1a1a1a popup menu.
bool dropdownSelect(const char* id,
                    const ThemeFonts& fonts,
                    const char* const* items,
                    int itemCount,
                    int* selectedIdx,
                    float width,
                    float height = 32.0f,
                    const char* prefixLabel = nullptr,
                    ImU32 bgColor = colors::kInputBg);

// Flat segmented trough (#141414, active segment #282828 + thin cyan underline, zero glowing border).
bool segmentedControl(const char* id,
                      const ThemeFonts& fonts,
                      const char* const* labels,
                      int count,
                      int* selectedIdx,
                      float width,
                      float height = 30.0f);

enum class ButtonStyle : uint8_t {
    Neutral = 0,     // #242424 flat, #f2f2f2 text
    Ghost,           // transparent until hover
    AccentSolid,     // #00d4ff fill, #0a0a0a text (modal primary Save/Create only)
    DangerFlat       // #2a1c1c fill, #ff6b6b text (Stop / Clear / Delete)
};

bool actionButton(const char* id,
                  const ThemeFonts& fonts,
                  const char* label,
                  ImVec2 size,
                  ButtonStyle style = ButtonStyle::Neutral,
                  bool hasIcon = false,
                  icons::UiIcon icon = icons::UiIcon::Plus,
                  bool useMono = false);

// Flat square icon button (transparent by default; filled uses #242424 with zero border).
bool iconButton(const char* id,
                ImVec2 size,
                icons::UiIcon icon,
                ImU32 iconColor = colors::kTextSecondary,
                bool filled = false,
                const char* tooltip = nullptr,
                bool danger = false);

// Borderless Voicemod-style Voicebox icon tile floating directly on #121212.
struct VoiceTileResult {
    bool clicked = false;
    bool keybindClicked = false;
};

VoiceTileResult voiceTile(const char* id,
                          const ThemeFonts& fonts,
                          const VoicePreset& preset,
                          bool selected,
                          ImVec2 size);

// Tactile flat hardware pad for Soundboard (#1b1b1b, bottom 3px cyan progress sweep).
struct ClipTileResult {
    bool clicked = false;
    bool stopClicked = false;
    bool keybindClicked = false;
};

ClipTileResult soundClipTile(const char* id,
                             const ThemeFonts& fonts,
                             const SoundClip& clip,
                             bool selected,
                             ImVec2 size);

// Flat live dual horizontal meters (MIC & OUT) — cyan fill + crimson clip peak only.
void dualLevelMeter(const ThemeFonts& fonts,
                    const MeterState& meters,
                    bool micMuted,
                    float width);

// Single flat horizontal meter bar (Audio & Setup).
void singleMeterBar(const ThemeFonts& fonts,
                    const char* label,
                    float rms,
                    float peak,
                    float peakHold,
                    float width,
                    bool muted = false);

// Minimal flat #111111 3-band EQ curve plot (#00d4ff curve).
void eqResponseCurve(ImDrawList* dl,
                     ImVec2 pos,
                     ImVec2 size,
                     float lowDb,
                     float midDb,
                     float highDb,
                     bool enabled);

// Neutral keycap button/chip (turns crimson ONLY on conflict).
bool keycapButton(const char* id,
                  const ThemeFonts& fonts,
                  const char* shortcut,
                  ImVec2 size,
                  bool conflict = false);

}  // namespace tonebus::widgets
