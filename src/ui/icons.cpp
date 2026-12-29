#include "icons.h"

#include <algorithm>
#include <cmath>

namespace tonebus::icons {

namespace {

constexpr float kPi = 3.14159265f;

inline ImVec2 pt(ImVec2 c, float s, float x, float y) {
    return ImVec2(c.x + x * s, c.y + y * s);
}

inline void ln(ImDrawList* dl, ImVec2 c, float s, float x1, float y1, float x2, float y2, ImU32 col, float t) {
    dl->AddLine(pt(c, s, x1, y1), pt(c, s, x2, y2), col, t);
}

inline void rc(ImDrawList* dl, ImVec2 c, float s, float x1, float y1, float x2, float y2, ImU32 col, float t, float rounding = 0.0f) {
    dl->AddRect(pt(c, s, x1, y1), pt(c, s, x2, y2), col, rounding * s, 0, t);
}

inline void rcf(ImDrawList* dl, ImVec2 c, float s, float x1, float y1, float x2, float y2, ImU32 col, float rounding = 0.0f) {
    dl->AddRectFilled(pt(c, s, x1, y1), pt(c, s, x2, y2), col, rounding * s);
}

inline void pillBar(ImDrawList* dl, ImVec2 c, float s, float x1, float y1, float x2, float y2, ImU32 col) {
    const float h = std::fabs(y2 - y1) * s;
    const float w = std::fabs(x2 - x1) * s;
    dl->AddRectFilled(pt(c, s, x1, y1), pt(c, s, x2, y2), col, std::min(h, w) * 0.5f);
}

inline float thick(float size, float ratio, float minPx = 2.0f, float maxPx = 4.2f) {
    return std::clamp(size * ratio, minPx, maxPx);
}

inline void drawFilledStar(ImDrawList* dl, ImVec2 c, float s, float rOut, float rIn, ImU32 col) {
    ImVec2 pts[10];
    for (int i = 0; i < 10; ++i) {
        const float r = (i % 2 == 0) ? rOut : rIn;
        const float a = -kPi * 0.5f + static_cast<float>(i) * kPi / 5.0f;
        pts[i] = pt(c, s, std::cos(a) * r, std::sin(a) * r);
    }
    for (int i = 0; i < 5; ++i) {
        const int i0 = i * 2;
        const int prev = (i0 + 9) % 10;
        const int next = (i0 + 1) % 10;
        dl->AddTriangleFilled(c, pts[prev], pts[i0], col);
        dl->AddTriangleFilled(c, pts[i0], pts[next], col);
    }
}

}  // namespace

void drawUiIcon(ImDrawList* dl, UiIcon icon, ImVec2 c, float size, ImU32 col, float stroke) {
    const float s = size * 0.5f;
    const float t = stroke;

    switch (icon) {
        case UiIcon::TonebusMark: {
            ln(dl, c, s, -0.82f, 0.0f, 0.82f, 0.0f, col, t * 1.15f);
            rcf(dl, c, s, -0.78f, -0.44f, -0.46f, 0.44f, col, 0.14f);
            rcf(dl, c, s, -0.16f, -0.72f, 0.16f, 0.72f, col, 0.14f);
            rcf(dl, c, s, 0.46f, -0.34f, 0.78f, 0.34f, col, 0.14f);
            break;
        }
        case UiIcon::WaveformEmblem: {
            // Subtle minimal 5-bar center mark for top bar
            pillBar(dl, c, s, -0.76f, -0.24f, -0.56f, 0.24f, col);
            pillBar(dl, c, s, -0.42f, -0.54f, -0.22f, 0.54f, col);
            pillBar(dl, c, s, -0.10f, -0.78f, 0.10f, 0.78f, col);
            pillBar(dl, c, s, 0.22f, -0.44f, 0.42f, 0.44f, col);
            pillBar(dl, c, s, 0.56f, -0.20f, 0.76f, 0.20f, col);
            break;
        }
        case UiIcon::Mic: {
            rcf(dl, c, s, -0.28f, -0.80f, 0.28f, 0.06f, col, 0.28f);
            dl->PathArcTo(pt(c, s, 0.0f, 0.02f), 0.56f * s, 0.15f, kPi - 0.15f, 16);
            dl->PathStroke(col, 0, t);
            ln(dl, c, s, 0.0f, 0.58f, 0.0f, 0.84f, col, t);
            ln(dl, c, s, -0.34f, 0.84f, 0.34f, 0.84f, col, t);
            break;
        }
        case UiIcon::MicOff: {
            rc(dl, c, s, -0.28f, -0.78f, 0.28f, 0.06f, col, t, 0.28f);
            dl->PathArcTo(pt(c, s, 0.0f, 0.02f), 0.54f * s, 0.20f, 2.45f, 14);
            dl->PathStroke(col, 0, t);
            ln(dl, c, s, 0.0f, 0.56f, 0.0f, 0.82f, col, t);
            ln(dl, c, s, -0.30f, 0.82f, 0.30f, 0.82f, col, t);
            ln(dl, c, s, -0.76f, -0.70f, 0.76f, 0.70f, col, t * 1.1f);
            break;
        }
        case UiIcon::SoundboardPad: {
            rcf(dl, c, s, -0.78f, -0.78f, -0.10f, -0.10f, col, 0.16f);
            rc(dl, c, s, 0.10f, -0.78f, 0.78f, -0.10f, col, t * 0.9f, 0.16f);
            rc(dl, c, s, -0.78f, 0.10f, -0.10f, 0.78f, col, t * 0.9f, 0.16f);
            rcf(dl, c, s, 0.10f, 0.10f, 0.78f, 0.78f, col, 0.16f);
            break;
        }
        case UiIcon::Sliders: {
            ln(dl, c, s, -0.60f, -0.76f, -0.60f, 0.76f, col, t * 0.95f);
            ln(dl, c, s, 0.0f, -0.76f, 0.0f, 0.76f, col, t * 0.95f);
            ln(dl, c, s, 0.60f, -0.76f, 0.60f, 0.76f, col, t * 0.95f);
            dl->AddCircleFilled(pt(c, s, -0.60f, -0.26f), 0.21f * s, col, 12);
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.30f), 0.21f * s, col, 12);
            dl->AddCircleFilled(pt(c, s, 0.60f, -0.06f), 0.21f * s, col, 12);
            break;
        }
        case UiIcon::Keyboard: {
            rc(dl, c, s, -0.84f, -0.52f, 0.84f, 0.52f, col, t, 0.16f);
            ln(dl, c, s, -0.56f, -0.16f, -0.38f, -0.16f, col, t);
            ln(dl, c, s, -0.14f, -0.16f, 0.04f, -0.16f, col, t);
            ln(dl, c, s, 0.28f, -0.16f, 0.46f, -0.16f, col, t);
            ln(dl, c, s, -0.44f, 0.20f, 0.44f, 0.20f, col, t);
            break;
        }
        case UiIcon::Gear: {
            dl->AddCircle(c, 0.28f * s, col, 16, t);
            dl->AddCircle(c, 0.60f * s, col, 18, t);
            for (int i = 0; i < 6; ++i) {
                const float a = static_cast<float>(i) * kPi / 3.0f;
                const float ca = std::cos(a), sa = std::sin(a);
                ln(dl, c, s, ca * 0.60f, sa * 0.60f, ca * 0.88f, sa * 0.88f, col, t * 1.3f);
            }
            break;
        }
        case UiIcon::Search: {
            dl->AddCircle(pt(c, s, -0.16f, -0.16f), 0.52f * s, col, 20, t);
            ln(dl, c, s, 0.22f, 0.22f, 0.76f, 0.76f, col, t * 1.15f);
            break;
        }
        case UiIcon::Dice: {
            rc(dl, c, s, -0.74f, -0.74f, 0.74f, 0.74f, col, t, 0.22f);
            const float r = 0.13f * s;
            dl->AddCircleFilled(pt(c, s, -0.34f, -0.34f), r, col, 10);
            dl->AddCircleFilled(pt(c, s, 0.34f, -0.34f), r, col, 10);
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.0f), r, col, 10);
            dl->AddCircleFilled(pt(c, s, -0.34f, 0.34f), r, col, 10);
            dl->AddCircleFilled(pt(c, s, 0.34f, 0.34f), r, col, 10);
            break;
        }
        case UiIcon::ChevronDoubleRight: {
            ln(dl, c, s, -0.48f, -0.46f, -0.02f, 0.0f, col, t);
            ln(dl, c, s, -0.02f, 0.0f, -0.48f, 0.46f, col, t);
            ln(dl, c, s, 0.08f, -0.46f, 0.54f, 0.0f, col, t);
            ln(dl, c, s, 0.54f, 0.0f, 0.08f, 0.46f, col, t);
            break;
        }
        case UiIcon::ChevronDoubleLeft: {
            ln(dl, c, s, 0.48f, -0.46f, 0.02f, 0.0f, col, t);
            ln(dl, c, s, 0.02f, 0.0f, 0.48f, 0.46f, col, t);
            ln(dl, c, s, -0.08f, -0.46f, -0.54f, 0.0f, col, t);
            ln(dl, c, s, -0.54f, 0.0f, -0.08f, 0.46f, col, t);
            break;
        }
        case UiIcon::ChevronDown: {
            ln(dl, c, s, -0.48f, -0.22f, 0.0f, 0.28f, col, t);
            ln(dl, c, s, 0.0f, 0.28f, 0.48f, -0.22f, col, t);
            break;
        }
        case UiIcon::Play: {
            dl->AddTriangleFilled(pt(c, s, -0.40f, -0.60f), pt(c, s, -0.40f, 0.60f), pt(c, s, 0.62f, 0.0f), col);
            break;
        }
        case UiIcon::Stop: {
            rcf(dl, c, s, -0.50f, -0.50f, 0.50f, 0.50f, col, 0.14f);
            break;
        }
        case UiIcon::Plus: {
            ln(dl, c, s, 0.0f, -0.62f, 0.0f, 0.62f, col, t);
            ln(dl, c, s, -0.62f, 0.0f, 0.62f, 0.0f, col, t);
            break;
        }
        case UiIcon::Duplicate: {
            rc(dl, c, s, -0.22f, -0.68f, 0.68f, 0.22f, col, t, 0.14f);
            rc(dl, c, s, -0.68f, -0.22f, 0.22f, 0.68f, col, t, 0.14f);
            break;
        }
        case UiIcon::Reset: {
            dl->PathArcTo(c, 0.60f * s, -0.45f, 4.35f, 20);
            dl->PathStroke(col, 0, t);
            ln(dl, c, s, -0.30f, -0.76f, -0.10f, -0.44f, col, t);
            ln(dl, c, s, -0.10f, -0.44f, 0.22f, -0.60f, col, t);
            break;
        }
        case UiIcon::Trash: {
            ln(dl, c, s, -0.62f, -0.46f, 0.62f, -0.46f, col, t);
            ln(dl, c, s, -0.24f, -0.72f, 0.24f, -0.72f, col, t);
            ln(dl, c, s, -0.48f, -0.46f, -0.40f, 0.72f, col, t);
            ln(dl, c, s, 0.48f, -0.46f, 0.40f, 0.72f, col, t);
            ln(dl, c, s, -0.40f, 0.72f, 0.40f, 0.72f, col, t);
            ln(dl, c, s, -0.14f, -0.16f, -0.12f, 0.42f, col, t * 0.9f);
            ln(dl, c, s, 0.14f, -0.16f, 0.12f, 0.42f, col, t * 0.9f);
            break;
        }
        case UiIcon::Star: {
            ImVec2 pts[10];
            for (int i = 0; i < 10; ++i) {
                const float r = (i % 2 == 0) ? 0.76f : 0.34f;
                const float a = -kPi * 0.5f + static_cast<float>(i) * kPi / 5.0f;
                pts[i] = pt(c, s, std::cos(a) * r, std::sin(a) * r);
            }
            dl->AddPolyline(pts, 10, col, ImDrawFlags_Closed, t * 0.9f);
            break;
        }
        case UiIcon::StarFilled: {
            drawFilledStar(dl, c, s, 0.78f, 0.34f, col);
            break;
        }
        case UiIcon::Volume: {
            ImVec2 poly[6] = {
                pt(c, s, -0.70f, -0.26f),
                pt(c, s, -0.36f, -0.26f),
                pt(c, s, 0.04f, -0.62f),
                pt(c, s, 0.04f, 0.62f),
                pt(c, s, -0.36f, 0.26f),
                pt(c, s, -0.70f, 0.26f)
            };
            dl->AddConvexPolyFilled(poly, 6, col);
            dl->PathArcTo(pt(c, s, 0.06f, 0.0f), 0.38f * s, -0.78f, 0.78f, 10);
            dl->PathStroke(col, 0, t);
            dl->PathArcTo(pt(c, s, 0.06f, 0.0f), 0.66f * s, -0.72f, 0.72f, 12);
            dl->PathStroke(col, 0, t);
            break;
        }
        case UiIcon::VolumeMuted: {
            ImVec2 poly[6] = {
                pt(c, s, -0.70f, -0.26f),
                pt(c, s, -0.36f, -0.26f),
                pt(c, s, 0.04f, -0.62f),
                pt(c, s, 0.04f, 0.62f),
                pt(c, s, -0.36f, 0.26f),
                pt(c, s, -0.70f, 0.26f)
            };
            dl->AddConvexPolyFilled(poly, 6, col);
            ln(dl, c, s, 0.28f, -0.28f, 0.72f, 0.28f, col, t);
            ln(dl, c, s, 0.72f, -0.28f, 0.28f, 0.28f, col, t);
            break;
        }
        case UiIcon::AlertTriangle: {
            ImVec2 p0 = pt(c, s, 0.0f, -0.72f);
            ImVec2 p1 = pt(c, s, 0.76f, 0.64f);
            ImVec2 p2 = pt(c, s, -0.76f, 0.64f);
            dl->AddTriangle(p0, p1, p2, col, t);
            ln(dl, c, s, 0.0f, -0.22f, 0.0f, 0.20f, col, t);
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.42f), 0.095f * s, col, 8);
            break;
        }
        case UiIcon::Minimize:
            ln(dl, c, s, -0.56f, 0.10f, 0.56f, 0.10f, col, t * 0.85f);
            break;
        case UiIcon::Maximize:
            rc(dl, c, s, -0.48f, -0.48f, 0.48f, 0.48f, col, t * 0.85f, 0.04f);
            break;
        case UiIcon::Close:
            ln(dl, c, s, -0.46f, -0.46f, 0.46f, 0.46f, col, t * 0.9f);
            ln(dl, c, s, 0.46f, -0.46f, -0.46f, 0.46f, col, t * 0.9f);
            break;
        case UiIcon::Keycap:
            rc(dl, c, s, -0.78f, -0.56f, 0.78f, 0.56f, col, t * 0.95f, 0.18f);
            ln(dl, c, s, -0.34f, 0.18f, 0.34f, 0.18f, col, t * 0.9f);
            break;
        case UiIcon::XSmall:
            ln(dl, c, s, -0.38f, -0.38f, 0.38f, 0.38f, col, t);
            ln(dl, c, s, 0.38f, -0.38f, -0.38f, 0.38f, col, t);
            break;
    }
}

void drawPresetIcon(ImDrawList* dl,
                    PresetIcon icon,
                    ImVec2 c,
                    float size,
                    ImU32 col,
                    ImU32 cutoutCol,
                    ImU32 accentCol) {
    const float s = size * 0.5f;
    const float t = thick(size, 0.068f, 2.2f, 3.6f);
    const ImU32 hi = (accentCol != 0) ? accentCol : col;

    switch (icon) {
        case PresetIcon::CleanMic: {
            // Solid condenser capsule + 2 dark grille slits + thick U-cradle + solid base
            rcf(dl, c, s, -0.32f, -0.82f, 0.32f, 0.10f, col, 0.32f);
            pillBar(dl, c, s, -0.18f, -0.54f, 0.18f, -0.42f, cutoutCol);
            pillBar(dl, c, s, -0.18f, -0.28f, 0.18f, -0.16f, cutoutCol);
            dl->PathArcTo(pt(c, s, 0.0f, -0.02f), 0.56f * s, 0.08f, kPi - 0.08f, 20);
            dl->PathStroke(hi, 0, t);
            rcf(dl, c, s, -0.08f, 0.52f, 0.08f, 0.78f, col, 0.03f);
            pillBar(dl, c, s, -0.42f, 0.70f, 0.42f, 0.86f, col);
            break;
        }
        case PresetIcon::RadioBadge: {
            // Solid radio body + angled thick antenna + speaker cutout + 2 dial bars + top knob
            ln(dl, c, s, -0.46f, -0.26f, 0.36f, -0.82f, hi, t * 0.9f);
            rcf(dl, c, s, -0.44f, -0.40f, -0.22f, -0.22f, col, 0.06f);
            rcf(dl, c, s, -0.78f, -0.30f, 0.78f, 0.74f, col, 0.16f);
            // Circular speaker cutout + inner solid dot
            dl->AddCircleFilled(pt(c, s, -0.28f, 0.22f), 0.31f * s, cutoutCol, 22);
            dl->AddCircleFilled(pt(c, s, -0.28f, 0.22f), 0.13f * s, hi, 14);
            // Dial bars / tuning knob cutouts
            pillBar(dl, c, s, 0.18f, -0.06f, 0.58f, 0.06f, cutoutCol);
            pillBar(dl, c, s, 0.18f, 0.18f, 0.58f, 0.30f, cutoutCol);
            dl->AddCircleFilled(pt(c, s, 0.38f, 0.48f), 0.10f * s, hi == col ? cutoutCol : hi, 12);
            break;
        }
        case PresetIcon::BassWave: {
            // Bold concentric bass driver rings + solid dust cap + thick side arcs
            dl->AddCircle(c, 0.52f * s, col, 26, t * 1.15f);
            dl->AddCircleFilled(c, 0.26f * s, hi, 18);
            dl->PathArcTo(c, 0.80f * s, -0.68f, 0.68f, 14);
            dl->PathStroke(col, 0, t * 0.9f);
            dl->PathArcTo(c, 0.80f * s, kPi - 0.68f, kPi + 0.68f, 14);
            dl->PathStroke(col, 0, t * 0.9f);
            break;
        }
        case PresetIcon::RobotHead: {
            // Solid head + antenna orb + dark visor with bright eyes + mouth grille + ear bolts
            rcf(dl, c, s, -0.07f, -0.72f, 0.07f, -0.34f, col, 0.02f);
            dl->AddCircleFilled(pt(c, s, 0.0f, -0.76f), 0.14f * s, hi, 14);
            rcf(dl, c, s, -0.90f, -0.08f, -0.68f, 0.34f, col, 0.08f);
            rcf(dl, c, s, 0.68f, -0.08f, 0.90f, 0.34f, col, 0.08f);
            rcf(dl, c, s, -0.72f, -0.38f, 0.72f, 0.72f, col, 0.22f);
            // Dark visor slit + 2 bright square eyes
            rcf(dl, c, s, -0.50f, -0.18f, 0.50f, 0.18f, cutoutCol, 0.09f);
            rcf(dl, c, s, -0.34f, -0.09f, -0.14f, 0.09f, hi, 0.03f);
            rcf(dl, c, s, 0.14f, -0.09f, 0.34f, 0.09f, hi, 0.03f);
            // Segmented mouth cutout
            rcf(dl, c, s, -0.38f, 0.38f, -0.18f, 0.52f, cutoutCol, 0.03f);
            rcf(dl, c, s, -0.10f, 0.38f, 0.10f, 0.52f, cutoutCol, 0.03f);
            rcf(dl, c, s, 0.18f, 0.38f, 0.38f, 0.52f, cutoutCol, 0.03f);
            break;
        }
        case PresetIcon::CaveArch: {
            // Solid rock dome polygon with deep dark arched cavern cutout + inner echo arc
            ImVec2 rock[7] = {
                pt(c, s, -0.86f, 0.70f),
                pt(c, s, -0.78f, -0.08f),
                pt(c, s, -0.44f, -0.62f),
                pt(c, s, 0.02f, -0.76f),
                pt(c, s, 0.48f, -0.56f),
                pt(c, s, 0.80f, -0.02f),
                pt(c, s, 0.86f, 0.70f)
            };
            dl->AddConvexPolyFilled(rock, 7, col);
            // Deep dark arched cavern opening
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.18f), 0.44f * s, cutoutCol, 22);
            rcf(dl, c, s, -0.44f, 0.18f, 0.44f, 0.74f, cutoutCol, 0.0f);
            // Echo arc inside cavern
            dl->PathArcTo(pt(c, s, 0.0f, 0.28f), 0.22f * s, kPi + 0.35f, 2.0f * kPi - 0.35f, 14);
            dl->PathStroke(hi, 0, t * 0.8f);
            break;
        }
        case PresetIcon::Chipmunk: {
            // Bold stacked high-pitch double chevrons + solid apex diamond + crisp sonic dots
            ln(dl, c, s, -0.58f, 0.16f, 0.0f, -0.34f, col, t * 1.2f);
            ln(dl, c, s, 0.0f, -0.34f, 0.58f, 0.16f, col, t * 1.2f);
            ln(dl, c, s, -0.58f, 0.66f, 0.0f, 0.16f, col, t * 1.2f);
            ln(dl, c, s, 0.0f, 0.16f, 0.58f, 0.66f, col, t * 1.2f);
            ImVec2 d[4] = {
                pt(c, s, 0.0f, -0.84f),
                pt(c, s, 0.20f, -0.62f),
                pt(c, s, 0.0f, -0.40f),
                pt(c, s, -0.20f, -0.62f)
            };
            dl->AddConvexPolyFilled(d, 4, hi);
            dl->AddCircleFilled(pt(c, s, -0.58f, -0.42f), 0.09f * s, hi, 10);
            dl->AddCircleFilled(pt(c, s, 0.58f, -0.42f), 0.09f * s, hi, 10);
            break;
        }
        case PresetIcon::PhoneHandset: {
            // Solid classic curved handset silhouette + thick sound arc
            ImVec2 segs[6];
            const int n = 10;
            // Curved spine
            dl->PathClear();
            for (int i = 0; i <= n; ++i) {
                const float u = static_cast<float>(i) / static_cast<float>(n);
                const float a = kPi * 0.78f - u * kPi * 0.56f;
                const float px = -0.05f + std::cos(a + 1.0f) * 0.72f;
                const float py = 0.05f + std::sin(a + 1.0f) * 0.72f;
                (void)segs;
                dl->PathLineTo(pt(c, s, -0.52f + u * 1.04f, -0.42f + u * 0.90f + std::sin(u * kPi) * 0.32f));
            }
            dl->PathStroke(col, 0, t * 2.1f);
            // Solid ear & mouth caps
            rcf(dl, c, s, -0.74f, -0.68f, -0.28f, -0.22f, col, 0.16f);
            rcf(dl, c, s, 0.24f, 0.26f, 0.72f, 0.72f, col, 0.16f);
            // Bold sound arcs top-right
            dl->PathArcTo(pt(c, s, 0.22f, -0.24f), 0.30f * s, -1.35f, -0.15f, 10);
            dl->PathStroke(hi, 0, t * 0.85f);
            dl->PathArcTo(pt(c, s, 0.22f, -0.24f), 0.56f * s, -1.35f, -0.15f, 12);
            dl->PathStroke(hi, 0, t * 0.85f);
            break;
        }
        case PresetIcon::Cathedral: {
            // Solid gothic pointed facade + dark arched doorway + circular rose window + spire cross
            rcf(dl, c, s, -0.06f, -0.88f, 0.06f, -0.46f, hi, 0.02f);
            rcf(dl, c, s, -0.20f, -0.74f, 0.20f, -0.62f, hi, 0.02f);
            // Spire triangle
            dl->AddTriangleFilled(pt(c, s, 0.0f, -0.52f), pt(c, s, 0.62f, 0.02f), pt(c, s, -0.62f, 0.02f), col);
            // Main facade block
            rcf(dl, c, s, -0.62f, 0.00f, 0.62f, 0.78f, col, 0.0f);
            // Rose window cutout
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.06f), 0.16f * s, cutoutCol, 16);
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.06f), 0.06f * s, hi, 10);
            // Tall arched doorway cutout
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.44f), 0.19f * s, cutoutCol, 16);
            rcf(dl, c, s, -0.19f, 0.44f, 0.19f, 0.80f, cutoutCol, 0.0f);
            // Side lancet slits
            pillBar(dl, c, s, -0.45f, 0.26f, -0.34f, 0.60f, cutoutCol);
            pillBar(dl, c, s, 0.34f, 0.26f, 0.45f, 0.60f, cutoutCol);
            break;
        }
        case PresetIcon::PixelBit: {
            // Chunky solid pixel-stepped square-wave blocks
            rcf(dl, c, s, -0.84f, -0.08f, -0.52f, 0.24f, col, 0.04f);
            rcf(dl, c, s, -0.56f, -0.56f, -0.08f, 0.24f, col, 0.04f);
            rcf(dl, c, s, -0.32f, -0.32f, -0.08f, 0.56f, cutoutCol, 0.0f); // clean carve
            rcf(dl, c, s, -0.56f, -0.56f, -0.12f, -0.26f, hi, 0.04f);
            rcf(dl, c, s, -0.16f, -0.56f, 0.12f, 0.58f, col, 0.04f);
            rcf(dl, c, s, 0.08f, 0.28f, 0.56f, 0.58f, hi, 0.04f);
            rcf(dl, c, s, 0.32f, -0.24f, 0.60f, 0.58f, col, 0.04f);
            rcf(dl, c, s, 0.52f, -0.24f, 0.84f, 0.06f, col, 0.04f);
            break;
        }
        case PresetIcon::WhisperLines: {
            // Bold tapered rounded-pill horizontal breath bars of staggered lengths
            pillBar(dl, c, s, -0.78f, -0.52f, 0.14f, -0.30f, col);
            pillBar(dl, c, s, 0.30f, -0.52f, 0.78f, -0.30f, hi);
            pillBar(dl, c, s, -0.52f, -0.11f, 0.64f, 0.11f, col);
            pillBar(dl, c, s, -0.78f, 0.30f, -0.20f, 0.52f, hi);
            pillBar(dl, c, s, -0.04f, 0.30f, 0.78f, 0.52f, col);
            break;
        }
        case PresetIcon::Megaphone: {
            // Solid flared bullhorn cone + rear cap + angled grip + 2 bold acoustic arcs
            ImVec2 cone[4] = {
                pt(c, s, -0.58f, -0.22f),
                pt(c, s, 0.38f, -0.68f),
                pt(c, s, 0.38f, 0.52f),
                pt(c, s, -0.58f, 0.16f)
            };
            dl->AddConvexPolyFilled(cone, 4, col);
            rcf(dl, c, s, -0.82f, -0.24f, -0.54f, 0.18f, col, 0.08f);
            ImVec2 grip[4] = {
                pt(c, s, -0.44f, 0.18f),
                pt(c, s, -0.20f, 0.24f),
                pt(c, s, -0.06f, 0.78f),
                pt(c, s, -0.30f, 0.78f)
            };
            dl->AddConvexPolyFilled(grip, 4, col);
            dl->PathArcTo(pt(c, s, 0.40f, -0.08f), 0.32f * s, -0.78f, 0.78f, 10);
            dl->PathStroke(hi, 0, t);
            dl->PathArcTo(pt(c, s, 0.40f, -0.08f), 0.56f * s, -0.70f, 0.70f, 12);
            dl->PathStroke(hi, 0, t);
            break;
        }
        case PresetIcon::HeliumBalloon: {
            // Solid filled oval balloon + knot triangle + subtle specular cutout + wavy string
            dl->AddEllipseFilled(pt(c, s, 0.0f, -0.24f), ImVec2(0.54f * s, 0.60f * s), col, 0.0f, 26);
            dl->PathArcTo(pt(c, s, -0.04f, -0.24f), 0.34f * s, kPi + 0.30f, kPi + 1.20f, 12);
            dl->PathStroke(cutoutCol, 0, t * 0.9f);
            dl->AddTriangleFilled(pt(c, s, -0.14f, 0.46f), pt(c, s, 0.14f, 0.46f), pt(c, s, 0.0f, 0.28f), hi);
            ImVec2 strPts[4] = {
                pt(c, s, 0.0f, 0.44f),
                pt(c, s, -0.16f, 0.60f),
                pt(c, s, 0.14f, 0.74f),
                pt(c, s, 0.0f, 0.88f)
            };
            dl->AddPolyline(strPts, 4, col, 0, t * 0.85f);
            break;
        }
        case PresetIcon::BroadcastTower: {
            // Solid tapered broadcast pylon + beacon sphere + thick symmetrical transmission arcs
            dl->AddCircleFilled(pt(c, s, 0.0f, -0.18f), 0.16f * s, hi, 16);
            ImVec2 pylon[3] = {
                pt(c, s, 0.0f, -0.08f),
                pt(c, s, 0.44f, 0.80f),
                pt(c, s, -0.44f, 0.80f)
            };
            dl->AddConvexPolyFilled(pylon, 3, col);
            // Cut inner triangle to feel engineered
            dl->AddTriangleFilled(pt(c, s, 0.0f, 0.22f), pt(c, s, 0.20f, 0.68f), pt(c, s, -0.20f, 0.68f), cutoutCol);
            dl->PathArcTo(pt(c, s, 0.0f, -0.18f), 0.46f * s, -0.80f, 0.80f, 12);
            dl->PathStroke(hi, 0, t * 0.95f);
            dl->PathArcTo(pt(c, s, 0.0f, -0.18f), 0.46f * s, kPi - 0.80f, kPi + 0.80f, 12);
            dl->PathStroke(hi, 0, t * 0.95f);
            dl->PathArcTo(pt(c, s, 0.0f, -0.18f), 0.76f * s, -0.72f, 0.72f, 14);
            dl->PathStroke(col, 0, t * 0.9f);
            dl->PathArcTo(pt(c, s, 0.0f, -0.18f), 0.76f * s, kPi - 0.72f, kPi + 0.72f, 14);
            dl->PathStroke(col, 0, t * 0.9f);
            break;
        }
        case PresetIcon::Walkie: {
            // Solid rugged body + tall left antenna + dark LCD screen cutout + 3 grille bars + PTT tab
            pillBar(dl, c, s, -0.34f, -0.88f, -0.14f, -0.26f, hi);
            rcf(dl, c, s, -0.58f, 0.02f, -0.44f, 0.34f, hi, 0.04f);
            rcf(dl, c, s, -0.46f, -0.32f, 0.46f, 0.80f, col, 0.14f);
            rcf(dl, c, s, -0.28f, -0.12f, 0.28f, 0.24f, cutoutCol, 0.06f);
            pillBar(dl, c, s, -0.26f, 0.36f, 0.26f, 0.46f, cutoutCol);
            pillBar(dl, c, s, -0.26f, 0.54f, 0.26f, 0.64f, cutoutCol);
            break;
        }
        case PresetIcon::SubCone: {
            // Solid square enclosure + dark cone recess + bright surround ring + dome + 4 bolts
            rcf(dl, c, s, -0.78f, -0.78f, 0.78f, 0.78f, col, 0.18f);
            dl->AddCircleFilled(c, 0.56f * s, cutoutCol, 28);
            dl->AddCircle(c, 0.44f * s, col, 24, t * 0.9f);
            dl->AddCircleFilled(c, 0.21f * s, hi, 16);
            const float b = 0.58f;
            const float br = 0.07f * s;
            dl->AddCircleFilled(pt(c, s, -b, -b), br, cutoutCol, 8);
            dl->AddCircleFilled(pt(c, s, b, -b), br, cutoutCol, 8);
            dl->AddCircleFilled(pt(c, s, -b, b), br, cutoutCol, 8);
            dl->AddCircleFilled(pt(c, s, b, b), br, cutoutCol, 8);
            break;
        }
        case PresetIcon::TapeReel: {
            // Solid cassette body + trapezoidal bottom bump + 2 dark reel cutouts + tape window
            rcf(dl, c, s, -0.82f, -0.52f, 0.82f, 0.56f, col, 0.14f);
            // Dark tape window across middle
            rcf(dl, c, s, -0.60f, -0.24f, 0.60f, 0.20f, cutoutCol, 0.08f);
            // Two bright reel hubs inside window
            dl->AddCircleFilled(pt(c, s, -0.32f, -0.02f), 0.15f * s, hi, 14);
            dl->AddCircleFilled(pt(c, s, 0.32f, -0.02f), 0.15f * s, hi, 14);
            dl->AddCircleFilled(pt(c, s, -0.32f, -0.02f), 0.06f * s, cutoutCol, 10);
            dl->AddCircleFilled(pt(c, s, 0.32f, -0.02f), 0.06f * s, cutoutCol, 10);
            // Bottom trapezoidal capstan cutout
            ImVec2 trap[4] = {
                pt(c, s, -0.46f, 0.58f),
                pt(c, s, -0.36f, 0.32f),
                pt(c, s, 0.36f, 0.32f),
                pt(c, s, 0.46f, 0.58f)
            };
            dl->AddConvexPolyFilled(trap, 4, cutoutCol);
            break;
        }
    }
}

void drawClipIcon(ImDrawList* dl,
                  ClipIcon icon,
                  ImVec2 c,
                  float size,
                  ImU32 col,
                  ImU32 cutoutCol,
                  ImU32 accentCol) {
    const float s = size * 0.5f;
    const float t = thick(size, 0.085f, 2.0f, 3.2f);
    const ImU32 hi = (accentCol != 0) ? accentCol : col;

    switch (icon) {
        case ClipIcon::Horn: {
            ImVec2 body[4] = {
                pt(c, s, -0.76f, -0.02f),
                pt(c, s, 0.36f, -0.62f),
                pt(c, s, 0.36f, 0.56f),
                pt(c, s, -0.76f, 0.24f)
            };
            dl->AddConvexPolyFilled(body, 4, col);
            dl->PathArcTo(pt(c, s, 0.40f, -0.02f), 0.36f * s, -0.78f, 0.78f, 10);
            dl->PathStroke(hi, 0, t);
            break;
        }
        case ClipIcon::DrumStick: {
            ln(dl, c, s, -0.68f, -0.58f, 0.42f, 0.46f, col, t * 1.15f);
            ln(dl, c, s, 0.68f, -0.58f, -0.42f, 0.46f, col, t * 1.15f);
            dl->AddCircleFilled(pt(c, s, -0.50f, 0.52f), 0.18f * s, hi, 12);
            dl->AddCircleFilled(pt(c, s, 0.50f, 0.52f), 0.18f * s, hi, 12);
            break;
        }
        case ClipIcon::HandsClap: {
            pillBar(dl, c, s, -0.72f, -0.30f, -0.52f, 0.30f, col);
            pillBar(dl, c, s, -0.40f, -0.60f, -0.20f, 0.60f, hi);
            pillBar(dl, c, s, -0.10f, -0.80f, 0.10f, 0.80f, col);
            pillBar(dl, c, s, 0.20f, -0.58f, 0.40f, 0.58f, hi);
            pillBar(dl, c, s, 0.52f, -0.28f, 0.72f, 0.28f, col);
            break;
        }
        case ClipIcon::BleepBar: {
            rcf(dl, c, s, -0.82f, -0.44f, 0.82f, 0.44f, col, 0.14f);
            // Dark bold censored marks
            ln(dl, c, s, -0.52f, -0.16f, -0.16f, 0.16f, cutoutCol, t);
            ln(dl, c, s, -0.16f, -0.16f, -0.52f, 0.16f, cutoutCol, t);
            ln(dl, c, s, 0.16f, -0.16f, 0.52f, 0.16f, cutoutCol, t);
            ln(dl, c, s, 0.52f, -0.16f, 0.16f, 0.16f, cutoutCol, t);
            break;
        }
        case ClipIcon::Bell: {
            dl->AddCircleFilled(pt(c, s, 0.0f, -0.02f), 0.54f * s, col, 22);
            rcf(dl, c, s, -0.54f, -0.02f, 0.54f, 0.44f, col, 0.0f);
            pillBar(dl, c, s, -0.78f, 0.30f, 0.78f, 0.50f, col);
            dl->AddCircleFilled(pt(c, s, 0.0f, 0.66f), 0.16f * s, hi, 12);
            break;
        }
        case ClipIcon::Whoosh: {
            pillBar(dl, c, s, -0.78f, -0.48f, 0.48f, -0.26f, col);
            pillBar(dl, c, s, -0.50f, -0.11f, 0.78f, 0.11f, hi);
            pillBar(dl, c, s, -0.74f, 0.26f, 0.26f, 0.48f, col);
            break;
        }
        case ClipIcon::Snare: {
            rcf(dl, c, s, -0.68f, -0.26f, 0.68f, 0.44f, col, 0.06f);
            dl->AddEllipseFilled(pt(c, s, 0.0f, 0.44f), ImVec2(0.68f * s, 0.24f * s), col, 0.0f, 22);
            dl->AddEllipseFilled(pt(c, s, 0.0f, -0.26f), ImVec2(0.68f * s, 0.24f * s), col, 0.0f, 22);
            dl->AddEllipseFilled(pt(c, s, 0.0f, -0.26f), ImVec2(0.46f * s, 0.14f * s), cutoutCol, 0.0f, 18);
            ln(dl, c, s, -0.34f, 0.02f, -0.34f, 0.40f, cutoutCol, t * 0.75f);
            ln(dl, c, s, 0.34f, 0.02f, 0.34f, 0.40f, cutoutCol, t * 0.75f);
            break;
        }
        case ClipIcon::Chime: {
            dl->AddCircle(c, 0.68f * s, col, 24, t);
            dl->AddCircle(c, 0.34f * s, hi, 18, t);
            dl->AddCircleFilled(c, 0.13f * s, col, 12);
            break;
        }
        case ClipIcon::Trophy: {
            rcf(dl, c, s, -0.48f, -0.68f, 0.48f, -0.02f, col, 0.10f);
            dl->AddCircleFilled(pt(c, s, 0.0f, -0.04f), 0.46f * s, col, 18);
            rcf(dl, c, s, -0.14f, 0.32f, 0.14f, 0.62f, col, 0.02f);
            pillBar(dl, c, s, -0.42f, 0.56f, 0.42f, 0.74f, hi);
            break;
        }
        case ClipIcon::FailCross: {
            dl->AddCircleFilled(c, 0.72f * s, col, 24);
            ln(dl, c, s, -0.30f, -0.30f, 0.30f, 0.30f, cutoutCol, t * 1.15f);
            ln(dl, c, s, 0.30f, -0.30f, -0.30f, 0.30f, cutoutCol, t * 1.15f);
            break;
        }
        case ClipIcon::Zap: {
            dl->AddTriangleFilled(pt(c, s, 0.22f, -0.82f), pt(c, s, -0.50f, 0.10f), pt(c, s, 0.12f, 0.10f), hi);
            dl->AddTriangleFilled(pt(c, s, -0.18f, 0.82f), pt(c, s, 0.52f, -0.10f), pt(c, s, -0.08f, -0.10f), col);
            break;
        }
        case ClipIcon::LaughWave: {
            dl->AddCircleFilled(c, 0.72f * s, col, 24);
            dl->AddCircleFilled(pt(c, s, -0.25f, -0.16f), 0.10f * s, cutoutCol, 10);
            dl->AddCircleFilled(pt(c, s, 0.25f, -0.16f), 0.10f * s, cutoutCol, 10);
            dl->PathArcTo(pt(c, s, 0.0f, 0.06f), 0.36f * s, 0.18f, kPi - 0.18f, 14);
            dl->PathStroke(cutoutCol, 0, t);
            break;
        }
    }
}

}  // namespace tonebus::icons
