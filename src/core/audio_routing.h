#pragma once

#include <algorithm>
#include <cstddef>

namespace tonebus::routing {

struct RouteParams {
    bool usingSameDeviceForMonitor = false;
    bool separateMonitor = false;
    float hearGainStart = 0.0f;
    float hearGainEnd = 0.0f;
    float monVolStart = 0.78f;
    float monVolEnd = 0.78f;
};

// Combines processed stereo voice + stereo soundboard clips into:
//   - primaryOutStereo: main output stream (Virtual Cable when separateMonitor, or User Headphones when usingSameDeviceForMonitor)
//   - monitorOutStereo: optional separate monitor output buffer (populated ONLY when separateMonitor && monitorOutStereo != nullptr)
//
// Routing guarantees:
//   1. usingSameDeviceForMonitor == true (Monitor Output == Fallback Output == Headphones):
//      primaryOutStereo receives (voice * hearGain + clips) * monVol.
//      When Hear Myself is OFF (hearGain == 0), ZERO mic voice reaches the headphones while clips still play.
//   2. separateMonitor == true (Virtual Cable != Monitor Headphones):
//      primaryOutStereo ALWAYS receives voice + clips (for Discord/OBS regardless of Hear Myself).
//      monitorOutStereo receives (voice * hearGain + clips) * monVol (voice only when Hear Myself is ON).
//   3. Otherwise: primaryOutStereo receives voice + clips.
inline void mixVoiceAndClips(const float* voiceStereo,
                             const float* clipsStereo,
                             float* primaryOutStereo,
                             float* monitorOutStereo,
                             size_t frames,
                             const RouteParams& p) noexcept {
    if (!primaryOutStereo || frames == 0) return;
    const float inv = (frames > 1) ? (1.0f / static_cast<float>(frames - 1)) : 0.0f;

    for (size_t i = 0; i < frames; ++i) {
        const float t = (frames > 1) ? (static_cast<float>(i) * inv) : 1.0f;
        const float hg = p.hearGainStart + (p.hearGainEnd - p.hearGainStart) * t;
        const float mv = p.monVolStart + (p.monVolEnd - p.monVolStart) * t;

        const float vL = voiceStereo ? voiceStereo[i * 2] : 0.0f;
        const float vR = voiceStereo ? voiceStereo[i * 2 + 1] : 0.0f;
        const float cL = clipsStereo ? clipsStereo[i * 2] : 0.0f;
        const float cR = clipsStereo ? clipsStereo[i * 2 + 1] : 0.0f;

        if (p.usingSameDeviceForMonitor) {
            primaryOutStereo[i * 2]     = (vL * hg + cL) * mv;
            primaryOutStereo[i * 2 + 1] = (vR * hg + cR) * mv;
        } else {
            primaryOutStereo[i * 2]     = vL + cL;
            primaryOutStereo[i * 2 + 1] = vR + cR;
            if (p.separateMonitor && monitorOutStereo) {
                monitorOutStereo[i * 2]     = (vL * hg + cL) * mv;
                monitorOutStereo[i * 2 + 1] = (vR * hg + cR) * mv;
            }
        }
    }
}

}  // namespace tonebus::routing
