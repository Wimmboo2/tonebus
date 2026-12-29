#pragma once

#include <string>
#include <vector>
#include "contracts.h"

namespace tonebus {

// Schema-versioned atomic JSON persistence for tonebus:
//   <baseDir>/config.json
//   <baseDir>/voice_presets/<id>.json
//   <baseDir>/boards/<id>.json
class ConfigStore {
public:
    static constexpr int kSchemaVersion = 1;

    // If explicitBaseDir is non-empty, uses it directly (useful for unit tests).
    // Otherwise checks <exeDir>/portable.flag -> <exeDir>/data/, else %APPDATA%/tonebus/.
    explicit ConfigStore(std::string explicitBaseDir = {}, std::string exeDir = {});

    const std::string& baseDir() const { return baseDir_; }
    const std::string& exeDir() const { return exeDir_; }
    bool isPortable() const { return portable_; }

    // Switches between portable (<exeDir>/data) and standard (%APPDATA%/tonebus)
    // and manages <exeDir>/portable.flag when exeDir is known.
    void setPortableMode(bool enabled);

    // Loads full snapshot settings, presets, boards, and global hotkeys.
    // Seeds factory presets/boards on first run (when empty).
    void loadAll(UiSnapshot& state);

    // Individual atomic saves (write .tmp then replace).
    bool saveConfig(const UiSnapshot& state);
    bool saveVoicePreset(const VoicePreset& preset);
    bool saveAllVoicePresets(const std::vector<VoicePreset>& voices);
    bool deleteVoicePreset(const std::string& id);
    bool saveBoard(const SoundBoard& board, const std::vector<SoundClip>& allClips);
    bool saveAllBoards(const std::vector<SoundBoard>& boards, const std::vector<SoundClip>& allClips);
    bool deleteBoard(const std::string& id);
    bool saveAll(const UiSnapshot& state);

    static std::string detectExeDir();
    static std::string sanitizeFilename(const std::string& id);

private:
    bool writeAtomic(const std::string& path, const std::string& contents) const;
    bool readTextFile(const std::string& path, std::string& out) const;
    void ensureDirs() const;
    std::string resolveDefaultDir(bool forcePortable) const;

    std::string exeDir_;
    std::string baseDir_;
    bool portable_ = false;
    bool explicitDir_ = false;
};

}  // namespace tonebus
