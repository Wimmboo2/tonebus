#include "config_store.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include <json.hpp>

#ifdef _WIN32
#include <windows.h>
#endif

#include "factory_presets.h"

namespace tonebus {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

json fxToJson(const FxParams& fx) {
    return json{
        {"gate_enabled", fx.gateEnabled},
        {"gate_threshold_db", fx.gateThresholdDb},
        {"gate_release_ms", fx.gateReleaseMs},
        {"gate_reduction_db", fx.gateReductionDb},
        {"pitch_enabled", fx.pitchEnabled},
        {"pitch_semitones", fx.pitchSemitones},
        {"formant_shift", fx.formantShift},
        {"pitch_mix", fx.pitchMix},
        {"eq_enabled", fx.eqEnabled},
        {"eq_low_db", fx.eqLowDb},
        {"eq_mid_db", fx.eqMidDb},
        {"eq_high_db", fx.eqHighDb},
        {"mod_enabled", fx.modEnabled},
        {"drive", fx.drive},
        {"robot_carrier_hz", fx.robotCarrierHz},
        {"radio_bandpass", fx.radioBandpass},
        {"bitcrush", fx.bitcrush},
        {"reverb_enabled", fx.reverbEnabled},
        {"reverb_size", fx.reverbSize},
        {"reverb_damp", fx.reverbDamp},
        {"reverb_mix", fx.reverbMix},
        {"master_dry_wet", fx.masterDryWet},
        {"voice_volume", fx.voiceVolume}
    };
}

void jsonToFx(const json& j, FxParams& fx) {
    auto getB = [&](const char* k, bool& dst) { if (j.contains(k) && j[k].is_boolean()) dst = j[k].get<bool>(); };
    auto getF = [&](const char* k, float& dst) { if (j.contains(k) && j[k].is_number()) dst = j[k].get<float>(); };
    getB("gate_enabled", fx.gateEnabled);
    getF("gate_threshold_db", fx.gateThresholdDb);
    getF("gate_release_ms", fx.gateReleaseMs);
    getF("gate_reduction_db", fx.gateReductionDb);
    getB("pitch_enabled", fx.pitchEnabled);
    getF("pitch_semitones", fx.pitchSemitones);
    getF("formant_shift", fx.formantShift);
    getF("pitch_mix", fx.pitchMix);
    getB("eq_enabled", fx.eqEnabled);
    getF("eq_low_db", fx.eqLowDb);
    getF("eq_mid_db", fx.eqMidDb);
    getF("eq_high_db", fx.eqHighDb);
    getB("mod_enabled", fx.modEnabled);
    getF("drive", fx.drive);
    getF("robot_carrier_hz", fx.robotCarrierHz);
    getF("radio_bandpass", fx.radioBandpass);
    getF("bitcrush", fx.bitcrush);
    getB("reverb_enabled", fx.reverbEnabled);
    getF("reverb_size", fx.reverbSize);
    getF("reverb_damp", fx.reverbDamp);
    getF("reverb_mix", fx.reverbMix);
    getF("master_dry_wet", fx.masterDryWet);
    getF("voice_volume", fx.voiceVolume);
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
#endif

}  // namespace

std::string ConfigStore::detectExeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (len > 0) {
        return wideToUtf8(fs::path(buf).parent_path().wstring());
    }
#endif
    std::error_code ec;
    return fs::current_path(ec).string();
}

std::string ConfigStore::sanitizeFilename(const std::string& id) {
    std::string out;
    out.reserve(id.size());
    for (unsigned char c : id) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('_');
        }
    }
    return out.empty() ? "item" : out;
}

ConfigStore::ConfigStore(std::string explicitBaseDir, std::string exeDir)
    : exeDir_(exeDir.empty() ? detectExeDir() : std::move(exeDir)) {
    if (!explicitBaseDir.empty()) {
        baseDir_ = std::move(explicitBaseDir);
        explicitDir_ = true;
        portable_ = false;
    } else {
        std::error_code ec;
        const bool flagExists = !exeDir_.empty() && fs::exists(fs::path(exeDir_) / "portable.flag", ec);
        portable_ = flagExists;
        baseDir_ = resolveDefaultDir(portable_);
    }
    ensureDirs();
}

std::string ConfigStore::resolveDefaultDir(bool forcePortable) const {
    if (forcePortable && !exeDir_.empty()) {
        return (fs::path(exeDir_) / "data").string();
    }
#ifdef _WIN32
    if (const wchar_t* wAppdata = _wgetenv(L"APPDATA")) {
        if (wAppdata[0] != L'\0') {
            return wideToUtf8((fs::path(wAppdata) / L"tonebus").wstring());
        }
    }
    if (const char* appdata = std::getenv("APPDATA")) {
        if (appdata[0] != '\0') {
            return (fs::path(appdata) / "tonebus").string();
        }
    }
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME")) {
        if (xdg[0] != '\0') {
            return (fs::path(xdg) / "tonebus").string();
        }
    }
    if (const char* home = std::getenv("HOME")) {
        if (home[0] != '\0') {
            return (fs::path(home) / ".config" / "tonebus").string();
        }
    }
#endif
    return (fs::path(exeDir_.empty() ? "." : exeDir_) / "data").string();
}

void ConfigStore::ensureDirs() const {
    std::error_code ec;
    fs::create_directories(fs::path(baseDir_), ec);
    fs::create_directories(fs::path(baseDir_) / "voice_presets", ec);
    fs::create_directories(fs::path(baseDir_) / "boards", ec);
}

void ConfigStore::setPortableMode(bool enabled) {
    if (explicitDir_ || portable_ == enabled) return;
    portable_ = enabled;

    std::error_code ec;
    const fs::path flagPath = fs::path(exeDir_) / "portable.flag";
    if (enabled) {
        std::ofstream f(flagPath, std::ios::trunc);
        f << "portable=1\n";
    } else if (fs::exists(flagPath, ec)) {
        fs::remove(flagPath, ec);
    }

    baseDir_ = resolveDefaultDir(portable_);
    ensureDirs();
}

bool ConfigStore::writeAtomic(const std::string& path, const std::string& contents) const {
    try {
        const fs::path dst(path);
        const fs::path tmp(path + ".tmp");
        std::error_code ec;
        fs::create_directories(dst.parent_path(), ec);

#ifdef _WIN32
        const std::wstring wTmp = utf8ToWide(tmp.string());
        const std::wstring wDst = utf8ToWide(dst.string());
        HANDLE h = CreateFileW(wTmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const bool okWrite = WriteFile(h, contents.data(), static_cast<DWORD>(contents.size()), &written, nullptr)
                          && written == static_cast<DWORD>(contents.size());
        FlushFileBuffers(h);
        CloseHandle(h);
        if (!okWrite) {
            DeleteFileW(wTmp.c_str());
            return false;
        }
        return MoveFileExW(wTmp.c_str(), wDst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
            out.flush();
            if (!out) return false;
        }
        return std::rename(tmp.c_str(), dst.c_str()) == 0;
#endif
    } catch (...) {
        return false;
    }
}

bool ConfigStore::readTextFile(const std::string& path, std::string& out) const {
#ifdef _WIN32
    std::ifstream in(fs::path(utf8ToWide(path)), std::ios::binary);
#else
    std::ifstream in(path, std::ios::binary);
#endif
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool ConfigStore::saveConfig(const UiSnapshot& state) {
    json globalHotkeys = json::array();
    for (const auto& hk : state.hotkeys) {
        if (hk.category == HotkeyCategory::Global) {
            globalHotkeys.push_back(json{
                {"id", hk.id},
                {"action", hk.action},
                {"target_id", hk.targetId},
                {"shortcut", hk.shortcut},
                {"mode", static_cast<int>(hk.mode)}
            });
        }
    }

    const std::string inName = (state.driver.selectedInputIdx >= 0 &&
                                state.driver.selectedInputIdx < static_cast<int>(state.driver.inputDevices.size()))
        ? state.driver.inputDevices[state.driver.selectedInputIdx] : "";
    const std::string monName = (state.driver.selectedMonitorIdx >= 0 &&
                                 state.driver.selectedMonitorIdx < static_cast<int>(state.driver.monitorDevices.size()))
        ? state.driver.monitorDevices[state.driver.selectedMonitorIdx] : "";
    const std::string fbName = (state.driver.selectedFallbackIdx >= 0 &&
                                state.driver.selectedFallbackIdx < static_cast<int>(state.driver.fallbackDevices.size()))
        ? state.driver.fallbackDevices[state.driver.selectedFallbackIdx] : "";

    json doc{
        {"schema_version", kSchemaVersion},
        {"selected_voice_id", state.selectedVoiceId},
        {"active_board_id", state.activeBoardId},
        {"selected_clip_id", state.selectedClipId},
        {"hear_myself", state.hearMyself},
        {"voice_changer_enabled", state.voiceChangerEnabled},
        {"hotkeys_enabled", state.hotkeysEnabled},
        {"mic_muted", state.micMuted},
        {"monitor_volume", state.monitorVolume},
        {"ab_slot_b", state.abSlotB},
        {"sample_rate_hz", state.driver.sampleRateHz},
        {"buffer_size_samples", state.driver.bufferSizeSamples},
        {"input_device_name", inName},
        {"monitor_device_name", monName},
        {"fallback_device_name", fbName},
        {"start_minimized_to_tray", state.driver.startMinimizedToTray},
        {"portable_mode", state.driver.portableMode},
        {"auto_start_with_os", state.driver.autoStartWithOs},
        {"global_hotkeys", globalHotkeys}
    };
    return writeAtomic((fs::path(baseDir_) / "config.json").string(), doc.dump(2));
}

bool ConfigStore::saveVoicePreset(const VoicePreset& p) {
    json doc{
        {"schema_version", kSchemaVersion},
        {"id", p.id},
        {"name", p.name},
        {"category", p.category},
        {"icon", static_cast<int>(p.icon)},
        {"tint", static_cast<int>(p.tint)},
        {"favorite", p.favorite},
        {"recent_order", p.recentOrder},
        {"hotkey", p.hotkey},
        {"fx", fxToJson(p.fx)},
        {"fx_slot_b", fxToJson(p.fxSlotB)},
        {"defaults", fxToJson(p.defaults)}
    };
    const fs::path path = fs::path(baseDir_) / "voice_presets" / (sanitizeFilename(p.id) + ".json");
    return writeAtomic(path.string(), doc.dump(2));
}

bool ConfigStore::saveAllVoicePresets(const std::vector<VoicePreset>& voices) {
    bool ok = true;
    for (const auto& v : voices) ok &= saveVoicePreset(v);
    return ok;
}

bool ConfigStore::deleteVoicePreset(const std::string& id) {
    std::error_code ec;
    return fs::remove(fs::path(baseDir_) / "voice_presets" / (sanitizeFilename(id) + ".json"), ec);
}

bool ConfigStore::saveBoard(const SoundBoard& board, const std::vector<SoundClip>& allClips) {
    json clipsArr = json::array();
    for (const auto& c : allClips) {
        if (c.boardId != board.id) continue;
        clipsArr.push_back(json{
            {"id", c.id},
            {"board_id", c.boardId},
            {"name", c.name},
            {"file_path", c.filePath},
            {"icon", static_cast<int>(c.icon)},
            {"tint", static_cast<int>(c.tint)},
            {"mode", static_cast<int>(c.mode)},
            {"volume", c.volume},
            {"duration_sec", c.durationSec},
            {"hotkey", c.hotkey}
        });
    }
    json doc{
        {"schema_version", kSchemaVersion},
        {"id", board.id},
        {"name", board.name},
        {"clips", clipsArr}
    };
    const fs::path path = fs::path(baseDir_) / "boards" / (sanitizeFilename(board.id) + ".json");
    return writeAtomic(path.string(), doc.dump(2));
}

bool ConfigStore::saveAllBoards(const std::vector<SoundBoard>& boards, const std::vector<SoundClip>& allClips) {
    bool ok = true;
    for (const auto& b : boards) ok &= saveBoard(b, allClips);
    return ok;
}

bool ConfigStore::deleteBoard(const std::string& id) {
    std::error_code ec;
    return fs::remove(fs::path(baseDir_) / "boards" / (sanitizeFilename(id) + ".json"), ec);
}

bool ConfigStore::saveAll(const UiSnapshot& state) {
    bool ok = saveConfig(state);
    ok &= saveAllVoicePresets(state.voices);
    ok &= saveAllBoards(state.boards, state.clips);
    return ok;
}

void ConfigStore::loadAll(UiSnapshot& state) {
    ensureDirs();

    // 1. Load voice presets (seed 16 factory presets if empty).
    state.voices.clear();
    std::error_code ec;
    const fs::path voicesDir = fs::path(baseDir_) / "voice_presets";
    if (fs::exists(voicesDir, ec)) {
        for (const auto& entry : fs::directory_iterator(voicesDir, ec)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
            std::string raw;
            if (!readTextFile(entry.path().string(), raw)) continue;
            try {
                const json j = json::parse(raw);
                VoicePreset p;
                p.id = j.value("id", entry.path().stem().string());
                p.name = j.value("name", p.id);
                p.category = j.value("category", "Custom");
                p.icon = static_cast<PresetIcon>(std::clamp(j.value("icon", 0), 0, 15));
                p.tint = static_cast<AccentTint>(std::clamp(j.value("tint", 0), 0, 5));
                p.favorite = j.value("favorite", false);
                p.recentOrder = j.value("recent_order", 0);
                p.hotkey = j.value("hotkey", "");
                if (j.contains("fx")) jsonToFx(j["fx"], p.fx);
                if (j.contains("defaults")) jsonToFx(j["defaults"], p.defaults); else p.defaults = p.fx;
                if (j.contains("fx_slot_b")) jsonToFx(j["fx_slot_b"], p.fxSlotB); else p.fxSlotB = p.fx;
                state.voices.push_back(std::move(p));
            } catch (...) {
                // Skip malformed preset file cleanly.
            }
        }
    }
    if (state.voices.empty()) {
        state.voices = factory::createFactoryVoices();
        saveAllVoicePresets(state.voices);
    }
    std::sort(state.voices.begin(), state.voices.end(), [](const VoicePreset& a, const VoicePreset& b) {
        return a.name < b.name;
    });

    // 2. Load soundboards & clips (seed default empty boards if none exist).
    state.boards.clear();
    state.clips.clear();
    const fs::path boardsDir = fs::path(baseDir_) / "boards";
    if (fs::exists(boardsDir, ec)) {
        for (const auto& entry : fs::directory_iterator(boardsDir, ec)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
            std::string raw;
            if (!readTextFile(entry.path().string(), raw)) continue;
            try {
                const json j = json::parse(raw);
                SoundBoard b;
                b.id = j.value("id", entry.path().stem().string());
                b.name = j.value("name", b.id);
                state.boards.push_back(b);
                if (j.contains("clips") && j["clips"].is_array()) {
                    for (const auto& cj : j["clips"]) {
                        SoundClip c;
                        c.id = cj.value("id", "");
                        if (c.id.empty()) continue;
                        c.boardId = cj.value("board_id", b.id);
                        c.name = cj.value("name", "Clip");
                        c.filePath = cj.value("file_path", "");
                        c.icon = static_cast<ClipIcon>(std::clamp(cj.value("icon", 0), 0, 11));
                        c.tint = static_cast<AccentTint>(std::clamp(cj.value("tint", 0), 0, 5));
                        c.mode = static_cast<ClipPlayMode>(std::clamp(cj.value("mode", 0), 0, 2));
                        c.volume = std::clamp(cj.value("volume", 80.0f), 0.0f, 120.0f);
                        c.durationSec = std::max(0.1f, cj.value("duration_sec", 2.0f));
                        c.hotkey = cj.value("hotkey", "");
                        state.clips.push_back(std::move(c));
                    }
                }
            } catch (...) {
                // Skip malformed board file cleanly.
            }
        }
    }
    if (state.boards.empty()) {
        state.boards = factory::createFactoryBoards();
        saveAllBoards(state.boards, state.clips);
    }
    std::sort(state.boards.begin(), state.boards.end(), [](const SoundBoard& a, const SoundBoard& b) {
        if (a.id == "main_board") return true;
        if (b.id == "main_board") return false;
        return a.name < b.name;
    });

    // 3. Load config.json (settings + global hotkeys).
    std::vector<HotkeyEntry> globalHotkeys = factory::createFactoryGlobalHotkeys();
    std::string cfgRaw;
    if (readTextFile((fs::path(baseDir_) / "config.json").string(), cfgRaw)) {
        try {
            const json j = json::parse(cfgRaw);
            state.selectedVoiceId = j.value("selected_voice_id", state.selectedVoiceId);
            state.activeBoardId = j.value("active_board_id", state.activeBoardId);
            state.selectedClipId = j.value("selected_clip_id", state.selectedClipId);
            state.hearMyself = j.value("hear_myself", false);
            state.voiceChangerEnabled = j.value("voice_changer_enabled", true);
            state.hotkeysEnabled = j.value("hotkeys_enabled", true);
            state.micMuted = j.value("mic_muted", false);
            state.monitorVolume = std::clamp(j.value("monitor_volume", 78.0f), 0.0f, 100.0f);
            state.abSlotB = j.value("ab_slot_b", false);

            const int sr = j.value("sample_rate_hz", 48000);
            state.driver.sampleRateHz = (sr == 44100 || sr == 48000) ? sr : 48000;
            const int bs = j.value("buffer_size_samples", 128);
            state.driver.bufferSizeSamples = (bs == 128 || bs == 256 || bs == 512 || bs == 1024) ? bs : 128;
            state.driver.startMinimizedToTray = j.value("start_minimized_to_tray", true);
            state.driver.portableMode = j.value("portable_mode", portable_);
            state.driver.autoStartWithOs = j.value("auto_start_with_os", false);

            auto matchDevice = [](const std::vector<std::string>& list, const std::string& name, int fallback) {
                if (name.empty()) return fallback;
                for (size_t i = 0; i < list.size(); ++i) {
                    if (list[i] == name) return static_cast<int>(i);
                }
                return fallback;
            };
            state.driver.selectedInputIdx = matchDevice(state.driver.inputDevices, j.value("input_device_name", ""), state.driver.selectedInputIdx);
            state.driver.selectedMonitorIdx = matchDevice(state.driver.monitorDevices, j.value("monitor_device_name", ""), state.driver.selectedMonitorIdx);
            state.driver.selectedFallbackIdx = matchDevice(state.driver.fallbackDevices, j.value("fallback_device_name", ""), state.driver.selectedFallbackIdx);

            if (j.contains("global_hotkeys") && j["global_hotkeys"].is_array()) {
                std::vector<HotkeyEntry> loaded;
                for (const auto& hj : j["global_hotkeys"]) {
                    HotkeyEntry hk;
                    hk.id = hj.value("id", "");
                    hk.action = hj.value("action", "");
                    hk.targetId = hj.value("target_id", "");
                    hk.category = HotkeyCategory::Global;
                    hk.shortcut = hj.value("shortcut", "");
                    hk.mode = static_cast<HotkeyMode>(std::clamp(hj.value("mode", 0), 0, 2));
                    if (!hk.id.empty()) loaded.push_back(std::move(hk));
                }
                if (!loaded.empty()) globalHotkeys = std::move(loaded);
            }
        } catch (...) {
            // Keep defaults if config.json is corrupt.
        }
    } else {
        saveConfig(state);
    }

    // 4. Rebuild unified hotkey table (global + voice presets + clips).
    state.hotkeys = std::move(globalHotkeys);
    for (const auto& v : state.voices) {
        if (!v.hotkey.empty()) {
            state.hotkeys.push_back({"hk_v_" + v.id, v.name, v.id, HotkeyCategory::Voice, v.hotkey, HotkeyMode::Toggle, false, ""});
        }
    }
    for (const auto& c : state.clips) {
        if (!c.hotkey.empty()) {
            state.hotkeys.push_back({"hk_c_" + c.id, c.name, c.id, HotkeyCategory::Soundboard, c.hotkey, HotkeyMode::Trigger, false, ""});
        }
    }

    // Ensure valid selections.
    if (state.selectedVoiceId.empty() && !state.voices.empty()) {
        state.selectedVoiceId = state.voices.front().id;
    }
    if (state.activeBoardId.empty() && !state.boards.empty()) {
        state.activeBoardId = state.boards.front().id;
    }
    bool foundVoice = false;
    for (const auto& v : state.voices) if (v.id == state.selectedVoiceId) foundVoice = true;
    if (!foundVoice && !state.voices.empty()) state.selectedVoiceId = state.voices.front().id;

    bool foundBoard = false;
    for (const auto& b : state.boards) if (b.id == state.activeBoardId) foundBoard = true;
    if (!foundBoard && !state.boards.empty()) state.activeBoardId = state.boards.front().id;
}

}  // namespace tonebus
