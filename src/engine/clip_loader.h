#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tonebus {

struct DecodedClip {
    std::string clipId;
    std::string filePath;
    std::vector<float> pcmStereo;  // interleaved L,R float32 at sampleRate
    size_t frameCount = 0;
    uint32_t sampleRate = 48000;
    float durationSec = 0.0f;
};

struct LoadResult {
    std::string clipId;
    std::string filePath;
    bool ok = false;
    bool missing = false;
    std::shared_ptr<const DecodedClip> clip;
};

// Background worker thread decoding .wav / .mp3 / .flac via miniaudio to stereo float32.
class ClipLoader {
public:
    ClipLoader();
    ~ClipLoader();

    ClipLoader(const ClipLoader&) = delete;
    ClipLoader& operator=(const ClipLoader&) = delete;

    // Enqueues a background decode job (non-blocking).
    void enqueue(const std::string& clipId, const std::string& filePath, uint32_t targetSampleRate);

    // Polls completed decode jobs on the UI/control thread.
    std::vector<LoadResult> pollCompleted();

    // Synchronous decode helper (used by headless tests and initial validation).
    static LoadResult decodeFileSync(const std::string& clipId,
                                     const std::string& filePath,
                                     uint32_t targetSampleRate);

private:
    struct Job {
        std::string clipId;
        std::string filePath;
        uint32_t sampleRate = 48000;
    };

    void workerLoop();

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Job> queue_;
    std::vector<LoadResult> completed_;
    bool stop_ = false;
    std::thread worker_;
};

}  // namespace tonebus
