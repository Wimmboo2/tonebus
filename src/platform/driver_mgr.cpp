#include "driver_mgr.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "../core/purge_safety.h"

#ifdef _WIN32
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace tonebus::driver_mgr {

namespace {

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool hasSub(const std::string& haystackLower, const char* needleLower) {
    return haystackLower.find(needleLower) != std::string::npos;
}

}  // namespace

EndpointKind classifyEndpointName(const std::string& name) {
    const std::string lo = toLowerAscii(name);
    if (hasSub(lo, "tonebus - voice changer") ||
        hasSub(lo, "tonebus virtual") ||
        hasSub(lo, "tonebusaudio") ||
        hasSub(lo, "tonebus")) {
        return EndpointKind::TonebusVirtual;
    }
    if (hasSub(lo, "virtual audio driver") ||
        hasSub(lo, "virtual mic driver") ||
        hasSub(lo, "virtual mic") ||
        hasSub(lo, "virtual speaker")) {
        return EndpointKind::OpenVirtualDriver;
    }
    if (hasSub(lo, "vb-cable") ||
        hasSub(lo, "vb-audio") ||
        hasSub(lo, "cable input") ||
        hasSub(lo, "cable output")) {
        return EndpointKind::VbCable;
    }
    return EndpointKind::Standard;
}

CableMatch detectVirtualCable(const std::vector<std::string>& playbackNames,
                              const std::vector<std::string>& captureNames) {
    auto findPair = [&](EndpointKind target, const char* label) -> CableMatch {
        CableMatch m;
        for (size_t i = 0; i < playbackNames.size(); ++i) {
            if (classifyEndpointName(playbackNames[i]) == target) {
                m.playbackIdx = static_cast<int>(i);
                m.renderDeviceName = playbackNames[i];
                break;
            }
        }
        for (size_t i = 0; i < captureNames.size(); ++i) {
            if (classifyEndpointName(captureNames[i]) == target) {
                m.captureIdx = static_cast<int>(i);
                m.captureDeviceName = captureNames[i];
                break;
            }
        }
        if (m.playbackIdx >= 0 || m.captureIdx >= 0) {
            m.kind = target;
            m.cableLabel = label;
        }
        return m;
    };

    CableMatch m = findPair(EndpointKind::TonebusVirtual, "Tonebus Virtual Audio");
    if (m.kind == EndpointKind::TonebusVirtual) return m;

    m = findPair(EndpointKind::OpenVirtualDriver, "Virtual Audio Driver (MIT)");
    if (m.kind == EndpointKind::OpenVirtualDriver) return m;

    m = findPair(EndpointKind::VbCable, "VB-Cable");
    if (m.kind == EndpointKind::VbCable) return m;

    return {};
}

#ifdef _WIN32

namespace {

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::filesystem::path findInstallerExe(const std::string& exeDir) {
    std::error_code ec;
    const std::filesystem::path base(exeDir);
    const std::filesystem::path c1 = base / "tonebus_driver_install.exe";
    if (std::filesystem::exists(c1, ec)) return c1;
    const std::filesystem::path c2 = base / "driver" / "tonebus_driver_install.exe";
    if (std::filesystem::exists(c2, ec)) return c2;
    return {};
}

std::filesystem::path findDriverInf(const std::string& exeDir) {
    std::error_code ec;
    const std::filesystem::path base(exeDir);
    const std::filesystem::path c1 = base / "driver" / "TonebusAudio.inf";
    if (std::filesystem::exists(c1, ec)) return c1;
    const std::filesystem::path c2 = base / "TonebusAudio.inf";
    if (std::filesystem::exists(c2, ec)) return c2;
    return {};
}

bool runElevatedAndWait(const std::filesystem::path& exe,
                        const std::wstring& params,
                        DWORD timeoutMs,
                        DWORD& outExitCode,
                        std::string& outError) {
    outExitCode = static_cast<DWORD>(-1);
    const std::wstring wExe = utf8ToWide(exe.string());

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = wExe.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;

    if (!ShellExecuteExW(&sei)) {
        outError = "Elevation cancelled or installer blocked by Windows.";
        return false;
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, timeoutMs);
        GetExitCodeProcess(sei.hProcess, &outExitCode);
        CloseHandle(sei.hProcess);
    } else {
        outExitCode = 0;
    }
    return true;
}

}  // namespace

bool runDriverAction(const std::string& exeDir,
                     DriverAction action,
                     std::string& outMessage,
                     bool& outOpenModal) {
    outOpenModal = false;
    const auto installer = findInstallerExe(exeDir);
    const auto inf = findDriverInf(exeDir);

    if (action == DriverAction::Status) {
        // RealAudioEngine immediately re-scans WASAPI endpoints directly (no hidden subprocess).
        outMessage = "ENDPOINT_SCAN";
        return false;
    }

    if (action == DriverAction::Uninstall) {
        if (installer.empty()) {
            outOpenModal = true;
            outMessage = "tonebus_driver_install.exe was not found next to tonebus.exe.\n"
                         "Nothing to uninstall, or place the installer next to tonebus.exe to remove a kernel driver.";
            return false;
        }
        DWORD exitCode = 1;
        std::string err;
        if (!runElevatedAndWait(installer, L"--uninstall", 60000, exitCode, err)) {
            outMessage = err;
            return false;
        }
        if (exitCode == 0) {
            outMessage = "Virtual driver removed cleanly";
            return true;
        }
        outOpenModal = true;
        outMessage = "Driver uninstall returned code " + std::to_string(exitCode) + ".";
        return false;
    }

    // Install or Repair
    if (inf.empty() || installer.empty()) {
        outOpenModal = true;
        outMessage =
            "The compiled TonebusAudio kernel driver package (.inf/.sys/.cat) is not in the driver\\ folder yet.\n\n"
            "Options:\n"
            "1. Download tonebus-driver-x64-testsigned.zip from the repository's GitHub Actions "
            "Build Driver workflow and extract it into driver\\ next to tonebus.exe.\n"
            "2. Or use an existing signed virtual cable (MIT Virtual Audio Driver or VB-Cable) "
            "under Fallback Output with zero test-signing required.";
        return false;
    }

    const std::wstring verb = (action == DriverAction::Repair) ? L"--repair" : L"--install";
    const std::wstring params = verb + L" \"" + utf8ToWide(inf.string()) + L"\"";
    DWORD exitCode = 1;
    std::string err;
    if (!runElevatedAndWait(installer, params, 120000, exitCode, err)) {
        outMessage = err;
        return false;
    }

    if (exitCode == 0) {
        outMessage = (action == DriverAction::Repair)
            ? "tonebus Virtual Driver repaired"
            : "tonebus Virtual Driver installed";
        return true;
    }
    if (exitCode == 10) {
        outOpenModal = true;
        outMessage =
            "This TonebusAudio driver package is test-signed.\n\n"
            "Windows requires Test-Signing mode (bcdedit /set testsigning on + reboot) to load test-signed kernel drivers. "
            "Note: some kernel anti-cheat games block Test-Signing mode.\n\n"
            "Alternatively, install the signed Virtual Audio Driver (MIT) or VB-Cable and select it under Fallback Output.";
        return false;
    }
    outOpenModal = true;
    outMessage = "Driver installer returned error code " + std::to_string(exitCode) +
                 ". Run tonebus_driver_install.exe from an Administrator terminal for full diagnostics.";
    return false;
}

bool launchInstallerIfPresent(const std::string& exeDir, std::string& outMessage) {
    bool openModal = false;
    return runDriverAction(exeDir, DriverAction::Install, outMessage, openModal);
}

bool launchFullPurge(const std::string& exeDir,
                     const std::string& appDataDir,
                     bool deleteBinaries,
                     std::string& outMessage) {
    outMessage.clear();

    // Remove startup entry in user space first.
    setLaunchAtStartup(false);

    const auto installer = findInstallerExe(exeDir);
    if (!installer.empty()) {
        const DWORD pid = GetCurrentProcessId();
        std::wstring params = L"--purge-all --wait-pid " + std::to_wstring(pid) +
                              L" --app-dir \"" + utf8ToWide(exeDir) +
                              L"\" --appdata-dir \"" + utf8ToWide(appDataDir) + L"\"";
        if (deleteBinaries) {
            params += L" --delete-binaries";
        }

        const std::wstring wExe = utf8ToWide(installer.string());
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOASYNC;
        sei.lpVerb = L"runas";
        sei.lpFile = wExe.c_str();
        sei.lpParameters = params.c_str();
        sei.nShow = SW_SHOWNORMAL;

        if (!ShellExecuteExW(&sei)) {
            outMessage = "Uninstall cancelled (administrator permission declined).";
            return false;
        }
        return true;
    }

    // No elevated helper present: perform safe user-space cleanup directly (no cmd.exe spawning).
    std::error_code ec;
    if (!appDataDir.empty() && purge_safety::isSafeAppDataPurgePath(appDataDir)) {
        std::filesystem::remove_all(std::filesystem::path(appDataDir), ec);
    }

    if (!exeDir.empty()) {
        const std::filesystem::path base(exeDir);
        std::filesystem::remove(base / "portable.flag", ec);
        if (std::filesystem::exists(base / "tonebus_data", ec)) {
            std::filesystem::remove_all(base / "tonebus_data", ec);
        }
        if (std::filesystem::exists(base / "data", ec)) {
            // Only remove <app-dir>/data if it looks like tonebus portable data (has config.json).
            if (std::filesystem::exists(base / "data" / "config.json", ec)) {
                std::filesystem::remove_all(base / "data", ec);
            }
        }
    }

    if (deleteBinaries) {
        outMessage = "Settings, presets, and startup entry have been removed.\n"
                     "You can now delete tonebus.exe to complete removal.";
    } else {
        outMessage = "Settings, presets, and startup entry have been removed.";
    }
    return true;
}

void setLaunchAtStartup(bool enabled) {
    wchar_t startupDir[MAX_PATH * 4]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_STARTUP, nullptr, SHGFP_TYPE_CURRENT, startupDir))) {
        return;
    }
    const std::filesystem::path lnkPath = std::filesystem::path(startupDir) / L"tonebus.lnk";

    if (!enabled) {
        std::error_code ec;
        std::filesystem::remove(lnkPath, ec);
        return;
    }

    wchar_t exePath[MAX_PATH * 4]{};
    const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
    if (len == 0) return;
    const std::filesystem::path exeDir = std::filesystem::path(exePath).parent_path();

    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninit = SUCCEEDED(coHr);

    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IShellLinkW, reinterpret_cast<void**>(&link))) && link) {
        link->SetPath(exePath);
        link->SetArguments(L"--tray");
        link->SetWorkingDirectory(exeDir.c_str());
        link->SetDescription(L"tonebus");

        IPersistFile* pf = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
            pf->Save(lnkPath.c_str(), TRUE);
            pf->Release();
        }
        link->Release();
    }
    if (shouldUninit) {
        CoUninitialize();
    }
}

#else

bool runDriverAction(const std::string&, DriverAction action, std::string& outMessage, bool& outOpenModal) {
    if (action == DriverAction::Status) {
        outOpenModal = false;
        outMessage = "NOT_INSTALLED";
        return false;
    }
    outOpenModal = true;
    outMessage = "Virtual driver installer is Windows-only.";
    return false;
}

bool launchInstallerIfPresent(const std::string& exeDir, std::string& outMessage) {
    bool openModal = false;
    return runDriverAction(exeDir, DriverAction::Install, outMessage, openModal);
}

bool launchFullPurge(const std::string&, const std::string&, bool, std::string& outError) {
    outError = "Zero-trace uninstall is Windows-only.";
    return false;
}

void setLaunchAtStartup(bool) {}

#endif

}  // namespace tonebus::driver_mgr
