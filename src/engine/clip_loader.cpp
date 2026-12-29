#include "clip_loader.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include <miniaudio.h>

namespace tonebus {

ClipLoader::ClipLoader() : worker_(&ClipLoader::workerLoop, this) {}

ClipLoader::~ClipLoader() {
    {
        std::lock_guard<std::mutex> lk(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void ClipLoader::enqueue(const std::string& clipId,
                         const std::string& filePath,
                         uint32_t targetSampleRate) {
    {
        std::lock_guard<std::mutex> lk(mutex_);
        queue_.push_back(Job{clipId, filePath, targetSampleRate});
    }
    cv_.notify_one();
}

std::vector<LoadResult> ClipLoader::pollCompleted() {
    std::vector<LoadResult> out;
    std::lock_guard<std::mutex> lk(mutex_);
    if (!completed_.empty()) {
        out.swap(completed_);
    }
    return out;
}

void ClipLoader::workerLoop() {
    while (true) {
        Job job;
        {
            std::unique_lock<std::mutex> lk(mutex_);
            cv_.wait(lk, [&]() { return stop_ || !queue_.empty(); });
            if (stop_ && queue_.empty()) return;
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        LoadResult res = decodeFileSync(job.clipId, job.filePath, job.sampleRate);
        {
            std::lock_guard<std::mutex> lk(mutex_);
            completed_.push_back(std::move(res));
        }
    }
}

LoadResult ClipLoader::decodeFileSync(const std::string& clipId,
                                      const std::string& filePath,
                                      uint32_t targetSampleRate) {
    LoadResult res;
    res.clipId = clipId;
    res.filePath = filePath;

    if (filePath.empty()) {
        res.missing = true;
        return res;
    }

    std::error_code ec;
    if (!std::filesystem::exists(filePath, ec)) {
        res.missing = true;
        return res;
    }

    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, targetSampleRate);
    ma_decoder decoder{};
    ma_result mr = ma_decoder_init_file(filePath.c_str(), &cfg, &decoder);
    if (mr != MA_SUCCESS) {
        res.missing = false;
        res.ok = false;
        return res;
    }

    auto decoded = std::make_shared<DecodedClip>();
    decoded->clipId = clipId;
    decoded->filePath = filePath;
    decoded->sampleRate = targetSampleRate;

    constexpr ma_uint64 kChunkFrames = 4096;
    std::vector<float> chunk(static_cast<size_t>(kChunkFrames * 2), 0.0f);
    // Cap decoded length at 10 minutes per clip to protect memory.
    const size_t maxFrames = static_cast<size_t>(targetSampleRate) * 600;

    while (decoded->frameCount < maxFrames) {
        ma_uint64 framesRead = 0;
        const ma_result rr = ma_decoder_read_pcm_frames(&decoder, chunk.data(), kChunkFrames, &framesRead);
        if (framesRead > 0) {
            const size_t prev = decoded->pcmStereo.size();
            decoded->pcmStereo.resize(prev + static_cast<size_t>(framesRead * 2));
            std::copy_n(chunk.data(), static_cast<size_t>(framesRead * 2), decoded->pcmStereo.data() + prev);
            decoded->frameCount += static_cast<size_t>(framesRead);
        }
        if (rr != MA_SUCCESS || framesRead == 0) break;
    }

    ma_decoder_uninit(&decoder);

    if (decoded->frameCount == 0) {
        res.ok = false;
        return res;
    }

    decoded->durationSec = static_cast<float>(decoded->frameCount) / static_cast<float>(std::max<uint32_t>(1, targetSampleRate));
    res.ok = true;
    res.missing = false;
    res.clip = std::move(decoded);
    return res;
}

}  // namespace tonebus
