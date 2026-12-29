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
#include <shellapi.h>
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

std::string trimAscii(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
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

bool runHiddenCapture(const std::wstring& cmdLine, DWORD timeoutMs, DWORD& outExitCode, std::string& outStdout) {
    outExitCode = static_cast<DWORD>(-1);
    outStdout.clear();

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return false;
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;

    PROCESS_INFORMATION pi{};
    std::wstring mutCmd = cmdLine;
    const BOOL ok = CreateProcessW(nullptr, mutCmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(writePipe);
    if (!ok) {
        CloseHandle(readPipe);
        return false;
    }

    char buf[512];
    DWORD read = 0;
    while (ReadFile(readPipe, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
        buf[read] = '\0';
        outStdout += buf;
        if (outStdout.size() > 8192) break;
    }
    CloseHandle(readPipe);

    WaitForSingleObject(pi.hProcess, timeoutMs);
    GetExitCodeProcess(pi.hProcess, &outExitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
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
    sei.nShow = SW_HIDE;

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

void scheduleSelfDeleteExe(const std::wstring& targetExe) {
    const std::wstring cmd =
        L"cmd.exe /C timeout /t 1 /nobreak >nul & del /f /q \"" + targetExe + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring mutCmd = cmd;
    if (CreateProcessW(nullptr, mutCmd.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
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
        if (installer.empty()) {
            outMessage = "NOT_INSTALLED";
            return false;
        }
        DWORD exitCode = 1;
        std::string stdoutText;
        const std::wstring cmd = L"\"" + utf8ToWide(installer.string()) + L"\" --status";
        if (!runHiddenCapture(cmd, 8000, exitCode, stdoutText)) {
            outMessage = "STATUS_UNKNOWN";
            return false;
        }
        outMessage = trimAscii(stdoutText);
        return (exitCode == 0);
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
                     std::string& outError) {
    outError.clear();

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
        sei.nShow = SW_HIDE;

        if (!ShellExecuteExW(&sei)) {
            outError = "Uninstall cancelled (administrator permission declined).";
            return false;
        }
        return true;
    }

    // No elevated helper present: perform safe user-space cleanup directly.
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
        wchar_t exePath[MAX_PATH * 4]{};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
        if (len > 0) {
            scheduleSelfDeleteExe(std::wstring(exePath, len));
        }
    }
    return true;
}

void setLaunchAtStartup(bool enabled) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return;
    }

    if (enabled) {
        wchar_t exePath[MAX_PATH * 4]{};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
        if (len > 0) {
            const std::wstring cmd = std::wstring(L"\"") + exePath + L"\" --tray";
            RegSetValueExW(hKey, L"tonebus", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(cmd.c_str()),
                           static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
        }
    } else {
        RegDeleteValueW(hKey, L"tonebus");
    }
    RegCloseKey(hKey);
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
