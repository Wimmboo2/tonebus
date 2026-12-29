#include "theme.h"
#include "embedded_fonts.h"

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

ImFont* loadFirstAvailable(ImGuiIO& io, const std::vector<const char*>& paths, float sizePx, bool mono) {
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = true;
    cfg.RasterizerMultiply = mono ? 1.0f : 1.0f;

    for (const char* p : paths) {
        if (fileExists(p)) {
            if (ImFont* f = io.Fonts->AddFontFromFileTTF(p, sizePx, &cfg)) {
                return f;
            }
        }
    }
    return nullptr;
}

ImFont* loadEmbeddedOrDisk(ImGuiIO& io,
                          const unsigned char* data,
                          std::size_t size,
                          const std::vector<const char*>& fallbackPaths,
                          float sizePx,
                          bool mono) {
    if (data && size > 0) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        cfg.PixelSnapH = true;
        cfg.FontDataOwnedByAtlas = false;  // Static embedded array; never free()!
        if (ImFont* f = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data),
                                                       static_cast<int>(size), sizePx, &cfg)) {
            return f;
        }
    }
    return loadFirstAvailable(io, fallbackPaths, sizePx, mono);
}

}  // namespace

ThemeFonts ThemeFonts::load() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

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
    fonts.uiRegular  = loadEmbeddedOrDisk(io, fonts_data::kInterRegularTtf, fonts_data::kInterRegularTtfSize, regularPaths, 13.5f, false);
    fonts.uiMedium   = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  13.5f, false);
    fonts.uiHeading  = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  16.0f, false);
    fonts.uiSmall    = loadEmbeddedOrDisk(io, fonts_data::kInterRegularTtf, fonts_data::kInterRegularTtfSize, regularPaths, 12.0f, false);
    fonts.uiSmallMed = loadEmbeddedOrDisk(io, fonts_data::kInterMediumTtf,  fonts_data::kInterMediumTtfSize,  mediumPaths,  11.5f, false);
    fonts.mono       = loadEmbeddedOrDisk(io, fonts_data::kJetBrainsMonoRegularTtf, fonts_data::kJetBrainsMonoRegularTtfSize, monoPaths, 12.0f, true);
    fonts.monoSmall  = loadEmbeddedOrDisk(io, fonts_data::kJetBrainsMonoRegularTtf, fonts_data::kJetBrainsMonoRegularTtfSize, monoPaths, 11.0f, true);

    if (!fonts.uiRegular)  fonts.uiRegular  = io.Fonts->AddFontDefault();
    if (!fonts.uiMedium)   fonts.uiMedium   = fonts.uiRegular;
    if (!fonts.uiHeading)  fonts.uiHeading  = fonts.uiMedium;
    if (!fonts.uiSmall)    fonts.uiSmall    = fonts.uiRegular;
    if (!fonts.uiSmallMed) fonts.uiSmallMed = fonts.uiMedium;
    if (!fonts.mono)       fonts.mono       = fonts.uiRegular;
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
