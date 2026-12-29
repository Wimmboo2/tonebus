#include "soundboard_mixer.h"

#include <algorithm>
#include <cmath>

namespace tonebus {

void SoundboardMixer::prepare(float sampleRate) noexcept {
    sampleRate_ = std::max(8000.0f, sampleRate);
    fadeSamples_ = std::max(16.0f, sampleRate_ * 0.005f);  // 5 ms linear fade-out
    reset();
}

void SoundboardMixer::reset() noexcept {
    for (auto& v : voices_) v = Voice{};
    for (auto& p : clipPlaying_) p.store(0, std::memory_order_relaxed);
    for (auto& pr : clipProgress_) pr.store(0.0f, std::memory_order_relaxed);
    seq_ = 1;
}

void SoundboardMixer::beginFadeOut(Voice& v) noexcept {
    if (!v.active || v.fadingOut) return;
    v.fadingOut = true;
    v.fadeStep = 1.0f / std::max(1.0f, fadeSamples_);
}

void SoundboardMixer::trigger(int clipSlot,
                              const DecodedClip* clipData,
                              ClipPlayMode mode,
                              float gain) noexcept {
    if (!clipData || clipData->frameCount == 0 || clipSlot < 0 || clipSlot >= static_cast<int>(kMaxTrackedClips)) {
        return;
    }

    if (mode == ClipPlayMode::Toggle) {
        bool stoppedAny = false;
        for (auto& v : voices_) {
            if (v.active && !v.fadingOut && v.clipSlot == clipSlot) {
                beginFadeOut(v);
                stoppedAny = true;
            }
        }
        if (stoppedAny) return;
    } else if (mode == ClipPlayMode::Restart) {
        for (auto& v : voices_) {
            if (v.active && !v.fadingOut && v.clipSlot == clipSlot) {
                beginFadeOut(v);
            }
        }
    }

    // Pick a free slot; otherwise steal the oldest fading voice, else oldest active voice.
    Voice* chosen = nullptr;
    for (auto& v : voices_) {
        if (!v.active) { chosen = &v; break; }
    }
    if (!chosen) {
        for (auto& v : voices_) {
            if (v.fadingOut && (!chosen || v.age < chosen->age)) chosen = &v;
        }
    }
    if (!chosen) {
        for (auto& v : voices_) {
            if (!chosen || v.age < chosen->age) chosen = &v;
        }
    }

    if (!chosen) return;
    chosen->active = true;
    chosen->fadingOut = false;
    chosen->clipSlot = clipSlot;
    chosen->data = clipData;
    chosen->pos = 0;
    chosen->gain = std::clamp(gain, 0.0f, 1.5f);
    chosen->fade = 1.0f;
    chosen->fadeStep = 0.0f;
    chosen->age = seq_++;
    refreshTelemetry();
}

void SoundboardMixer::stopClip(int clipSlot) noexcept {
    for (auto& v : voices_) {
        if (v.active && v.clipSlot == clipSlot) beginFadeOut(v);
    }
}

void SoundboardMixer::stopAll() noexcept {
    for (auto& v : voices_) {
        if (v.active) beginFadeOut(v);
    }
}

void SoundboardMixer::setClipGain(int clipSlot, float gain) noexcept {
    const float g = std::clamp(gain, 0.0f, 1.5f);
    for (auto& v : voices_) {
        if (v.active && v.clipSlot == clipSlot) v.gain = g;
    }
}

void SoundboardMixer::mixAdd(float* interleavedStereo, int frames) noexcept {
    if (!interleavedStereo || frames <= 0) return;

    for (auto& v : voices_) {
        if (!v.active || !v.data) continue;
        const float* pcm = v.data->pcmStereo.data();
        const size_t total = v.data->frameCount;

        for (int i = 0; i < frames; ++i) {
            if (v.pos >= total) {
                v.active = false;
                break;
            }
            float env = v.gain;
            if (v.fadingOut) {
                v.fade -= v.fadeStep;
                if (v.fade <= 0.0f) {
                    v.active = false;
                    v.fade = 0.0f;
                    break;
                }
                env *= v.fade;
            }
            interleavedStereo[i * 2]     += pcm[v.pos * 2]     * env;
            interleavedStereo[i * 2 + 1] += pcm[v.pos * 2 + 1] * env;
            v.pos++;
        }
    }

    refreshTelemetry();
}

void SoundboardMixer::refreshTelemetry() noexcept {
    std::array<uint8_t, kMaxTrackedClips> active{};
    std::array<float, kMaxTrackedClips> prog{};

    for (const auto& v : voices_) {
        if (!v.active || !v.data || v.clipSlot < 0 || v.clipSlot >= static_cast<int>(kMaxTrackedClips)) continue;
        active[v.clipSlot] = 1;
        const float p = static_cast<float>(v.pos) / static_cast<float>(std::max<size_t>(1, v.data->frameCount));
        if (p > prog[v.clipSlot]) prog[v.clipSlot] = std::clamp(p, 0.0f, 1.0f);
    }

    for (size_t i = 0; i < kMaxTrackedClips; ++i) {
        clipPlaying_[i].store(active[i], std::memory_order_relaxed);
        clipProgress_[i].store(active[i] ? prog[i] : 0.0f, std::memory_order_relaxed);
    }
}

bool SoundboardMixer::isClipPlaying(int clipSlot) const noexcept {
    if (clipSlot < 0 || clipSlot >= static_cast<int>(kMaxTrackedClips)) return false;
    return clipPlaying_[clipSlot].load(std::memory_order_relaxed) != 0;
}

float SoundboardMixer::clipProgress(int clipSlot) const noexcept {
    if (clipSlot < 0 || clipSlot >= static_cast<int>(kMaxTrackedClips)) return 0.0f;
    return clipProgress_[clipSlot].load(std::memory_order_relaxed);
}

int SoundboardMixer::activeVoiceCount() const noexcept {
    int count = 0;
    for (const auto& v : voices_) if (v.active) count++;
    return count;
}

}  // namespace tonebus
