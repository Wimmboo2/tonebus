#include "driver_mgr.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <filesystem>

namespace tonebus::driver_mgr {

namespace {
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
}  // namespace

bool launchInstallerIfPresent(const std::string& exeDir, std::string& outMessage) {
    const std::filesystem::path inst = std::filesystem::path(exeDir) / "driver" / "tonebus_driver_install.exe";
    std::error_code ec;
    if (!std::filesystem::exists(inst, ec)) {
        outMessage = "The tonebus kernel virtual audio driver ships in Phase 3.\n"
                     "Place driver\\tonebus_driver_install.exe next to tonebus.exe when available,\n"
                     "or select VB-Cable Input / any output device under Fallback Output right now.";
        return false;
    }

    const std::wstring wPath = utf8ToWide(inst.string());
    const HINSTANCE res = ShellExecuteW(nullptr, L"runas", wPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<intptr_t>(res) > 32) {
        outMessage = "Launched virtual driver installer";
        return true;
    }
    outMessage = "Driver installer could not be started (elevation cancelled or blocked).";
    return false;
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

}  // namespace tonebus::driver_mgr

#else
namespace tonebus::driver_mgr {
bool launchInstallerIfPresent(const std::string&, std::string& outMessage) {
    outMessage = "Virtual driver installer is Windows-only.";
    return false;
}
void setLaunchAtStartup(bool) {}
}  // namespace tonebus::driver_mgr
#endif
