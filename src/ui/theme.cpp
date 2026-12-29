#include "theme.h"

#ifdef _WIN32
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../platform/resource.h"
#else
#include "embedded_fonts.h"
#endif

#include <cstdio>
#include <vector>

namespace tonebus {

namespace colors {

ImU32 accentColorFor(AccentTint) {
    // Strictly monochrome studio instrument icons; accent cyan is reserved for active selection.
    return kTextIconIdle;
}

}  // namespace colors

namespace {

bool fileExists(const char* path) {
    if (!path) return false;
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

ImFontConfig makeFontConfig(bool mono, bool ownedByAtlas) {
    ImFontConfig cfg;
    cfg.OversampleH = 4;               // 4x horizontal sub-pixel AA box prefilter
    cfg.OversampleV = 2;               // 2x vertical AA prefilter for smooth curves & diagonals
    cfg.PixelSnapH = false;            // Allow sub-pixel horizontal placement matching OversampleH=4
    cfg.RasterizerMultiply = mono ? 1.12f : 1.16f;  // Dark-mode gamma thinning compensation
    cfg.FontDataOwnedByAtlas = ownedByAtlas;
    return cfg;
}

ImFont* loadFirstAvailable(ImGuiIO& io, const std::vector<const char*>& paths, float sizePx, bool mono) {
    ImFontConfig cfg = makeFontConfig(mono, true);

    for (const char* p : paths) {
        if (fileExists(p)) {
            if (ImFont* f = io.Fonts->AddFontFromFileTTF(p, sizePx, &cfg)) {
                return f;
            }
        }
    }
    return nullptr;
}

#ifdef _WIN32
ImFont* loadWin32RcDataFont(ImGuiIO& io,
                            WORD resId,
                            const std::vector<const char*>& fallbackPaths,
                            float sizePx,
                            bool mono) {
    HRSRC hRes = FindResourceW(nullptr, MAKEINTRESOURCEW(resId), MAKEINTRESOURCEW(10) /*RT_RCDATA*/);
    if (hRes) {
        const DWORD sz = SizeofResource(nullptr, hRes);
        HGLOBAL hData = LoadResource(nullptr, hRes);
        if (hData && sz > 0) {
            void* ptr = LockResource(hData);
            if (ptr) {
                ImFontConfig cfg = makeFontConfig(mono, false);  // Resource memory owned by module image; never free()!
                if (ImFont* f = io.Fonts->AddFontFromMemoryTTF(ptr, static_cast<int>(sz), sizePx, &cfg)) {
                    return f;
                }
            }
        }
    }
    return loadFirstAvailable(io, fallbackPaths, sizePx, mono);
}
#else
ImFont* loadEmbeddedOrDisk(ImGuiIO& io,
                          const unsigned char* data,
                          std::size_t size,
                          const std::vector<const char*>& fallbackPaths,
                          float sizePx,
                          bool mono) {
    if (data && size > 0) {
        ImFontConfig cfg = makeFontConfig(mono, false);  // Static embedded array; never free()!
        if (ImFont* f = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data),
                                                       static_cast<int>(size), sizePx, &cfg)) {
            return f;
        }
    }
    return loadFirstAvailable(io, fallbackPaths, sizePx, mono);
}
#endif

}  // namespace

ThemeFonts ThemeFonts::load() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    io.Fonts->TexDesiredWidth = 2048;

    // Calm weights strictly: 400 Regular and 500 Medium (no Bold / SemiBold).
    const std::vector<const char*> regularPaths = {
        "assets/fonts/Inter-Regular.ttf",
        "../assets/fonts/Inter-Regular.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };
    const std::vector<const char*> mediumPaths = {
        "assets/fonts/Inter-Medium.ttf",
        "../assets/fonts/Inter-Medium.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };
    const std::vector<const char*> monoPaths = {
        "assets/fonts/JetBrainsMono-Regular.ttf",
        "../assets/fonts/JetBrainsMono-Regular.ttf",
        "C:/Windows/Fonts/consola.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
    };

    ThemeFonts fonts;
#ifdef _WIN32
    fonts.uiRegular  = loadWin32RcDataFont(io, IDR_FONT_INTER_REG, regularPaths, 13.0f, false);
    fonts.uiMedium   = loadWin32RcDataFont(io, IDR_FONT_INTER_MED, mediumPaths,  13.0f, false);
    fonts.uiTitle    = loadWin32RcDataFont(io, IDR_FONT_INTER_MED, mediumPaths,  14.0f, false);
    fonts.uiHeading  = loadWin32RcDataFont(io, IDR_FONT_INTER_MED, mediumPaths,  16.0f, false);
    fonts.uiSmall    = loadWin32RcDataFont(io, IDR_FONT_INTER_REG, regularPaths, 12.0f, false);
    fonts.uiSmallMed = loadWin32RcDataFont(io, IDR_FONT_INTER_MED, mediumPaths,  12.0f, false);
    fonts.uiLabel    = loadWin32RcDataFont(io, IDR_FONT_INTER_MED, mediumPaths,  11.0f, false);
    fonts.mono       = loadWin32RcDataFont(io, IDR_FONT_JETBRAINS, monoPaths,    12.0f, true);
    fonts.monoLarge  = loadWin32RcDataFont(io, IDR_FONT_JETBRAINS, monoPaths,    15.0f, true);
    fonts.monoSmall  = loadWin32RcDataFont(io, IDR_FONT_JETBRAINS, monoPaths,    11.0f, true);
#else
    fonts.uiRegular  = loadEmbeddedOrDisk(io, fonts_data::kInterRegularTtf, fonts_data::kInterRegularTtfSize, regularPaths, 13.0f, false);
    fonts.uiMedium   = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  13.0f, false);
    fonts.uiTitle    = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  14.0f, false);
    fonts.uiHeading  = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  16.0f, false);
    fonts.uiSmall    = loadEmbeddedOrDisk(io, fonts_data::kInterRegularTtf, fonts_data::kInterRegularTtfSize, regularPaths, 12.0f, false);
    fonts.uiSmallMed = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  12.0f, false);
    fonts.uiLabel    = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  11.0f, false);
    fonts.mono       = loadEmbeddedOrDisk(io, fonts_data::kJetBrainsMonoRegularTtf, fonts_data::kJetBrainsMonoRegularTtfSize, monoPaths, 12.0f, true);
    fonts.monoLarge  = loadEmbeddedOrDisk(io, fonts_data::kJetBrainsMonoRegularTtf, fonts_data::kJetBrainsMonoRegularTtfSize, monoPaths, 15.0f, true);
    fonts.monoSmall  = loadEmbeddedOrDisk(io, fonts_data::kJetBrainsMonoRegularTtf, fonts_data::kJetBrainsMonoRegularTtfSize, monoPaths, 11.0f, true);
#endif

    if (!fonts.uiRegular)  fonts.uiRegular  = io.Fonts->AddFontDefault();
    if (!fonts.uiMedium)   fonts.uiMedium   = fonts.uiRegular;
    if (!fonts.uiTitle)    fonts.uiTitle    = fonts.uiMedium;
    if (!fonts.uiHeading)  fonts.uiHeading  = fonts.uiMedium;
    if (!fonts.uiSmall)    fonts.uiSmall    = fonts.uiRegular;
    if (!fonts.uiSmallMed) fonts.uiSmallMed = fonts.uiMedium;
    if (!fonts.uiLabel)    fonts.uiLabel    = fonts.uiSmallMed;
    if (!fonts.mono)       fonts.mono       = fonts.uiRegular;
    if (!fonts.monoLarge)  fonts.monoLarge  = fonts.mono;
    if (!fonts.monoSmall)  fonts.monoSmall  = fonts.mono;

    io.FontDefault = fonts.uiRegular;
    return fonts;
}

void applyImGuiTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding     = ImVec2(0.0f, 0.0f);
    s.FramePadding      = ImVec2(10.0f, 6.0f);
    s.CellPadding       = ImVec2(10.0f, 7.0f);
    s.ItemSpacing       = ImVec2(8.0f, 8.0f);
    s.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
    s.IndentSpacing     = 14.0f;
    s.ScrollbarSize     = 6.0f;
    s.GrabMinSize       = 10.0f;

    s.WindowBorderSize  = 0.0f;
    s.ChildBorderSize   = 0.0f;
    s.PopupBorderSize   = 1.0f;
    s.FrameBorderSize   = 0.0f;

    s.WindowRounding    = 0.0f;
    s.ChildRounding     = 0.0f;
    s.FrameRounding     = metrics::kControlRadius;
    s.PopupRounding     = 6.0f;
    s.ScrollbarRounding = 3.0f;
    s.GrabRounding      = 5.0f;
    s.TabRounding       = 4.0f;

    s.AntiAliasedLines       = true;
    s.AntiAliasedLinesUseTex = true;
    s.AntiAliasedFill        = true;
    s.CircleTessellationMaxError = 0.15f;

    auto col = [](ImU32 u) { return ImGui::ColorConvertU32ToFloat4(u); };
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = col(colors::kTextPrimary);
    c[ImGuiCol_TextDisabled]         = col(colors::kTextMuted);
    c[ImGuiCol_WindowBg]             = col(colors::kCanvas);
    c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg]              = col(colors::kChrome);
    c[ImGuiCol_Border]               = col(colors::kHairline);
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = col(colors::kInputBg);
    c[ImGuiCol_FrameBgHovered]       = col(colors::kControlHover);
    c[ImGuiCol_FrameBgActive]        = col(colors::kControlActive);
    c[ImGuiCol_TitleBg]              = col(colors::kTopBarBg);
    c[ImGuiCol_TitleBgActive]        = col(colors::kTopBarBg);
    c[ImGuiCol_MenuBarBg]            = col(colors::kTopBarBg);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]        = col(colors::kControlHover);
    c[ImGuiCol_ScrollbarGrabHovered] = col(colors::kTextMuted);
    c[ImGuiCol_ScrollbarGrabActive]  = col(colors::kTextSecondary);
    c[ImGuiCol_CheckMark]            = col(colors::kCyan);
    c[ImGuiCol_SliderGrab]           = col(colors::kTextPrimary);
    c[ImGuiCol_SliderGrabActive]     = col(colors::kCyan);
    c[ImGuiCol_Button]               = col(colors::kControl);
    c[ImGuiCol_ButtonHovered]        = col(colors::kControlHover);
    c[ImGuiCol_ButtonActive]         = col(colors::kControlActive);
    c[ImGuiCol_Header]               = col(colors::kControl);
    c[ImGuiCol_HeaderHovered]        = col(colors::kControlHover);
    c[ImGuiCol_HeaderActive]         = col(colors::kControlActive);
    c[ImGuiCol_Separator]            = col(colors::kHairline);
    c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0.0f, 0.0f, 0.0f, 0.68f);
}

}  // namespace tonebus
