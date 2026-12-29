#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tonebus::driver_mgr {

enum class EndpointKind : uint8_t {
    Standard = 0,
    TonebusVirtual,
    OpenVirtualDriver,
    VbCable
};

struct CableMatch {
    EndpointKind kind = EndpointKind::Standard;
    int playbackIdx = -1;
    int captureIdx = -1;
    std::string renderDeviceName;
    std::string captureDeviceName;
    std::string cableLabel;
};

enum class DriverAction : uint8_t {
    Install = 0,
    Repair,
    Uninstall,
    Status
};

// Cross-platform endpoint classification (tested by dsp_tests).
EndpointKind classifyEndpointName(const std::string& name);

// Detects the highest-priority virtual audio cable pair across playback + capture devices.
// Priority: TonebusVirtual > OpenVirtualDriver (MIT Virtual-Audio-Driver) > VbCable > Standard.
CableMatch detectVirtualCable(const std::vector<std::string>& playbackNames,
                              const std::vector<std::string>& captureNames);

// Executes driver install/repair/uninstall/status via tonebus_driver_install.exe (elevated via UAC).
// Returns true if the action completed/launched successfully, false otherwise.
// Sets outOpenModal = true when user-facing guidance modal should be opened (e.g. missing WDK package).
bool runDriverAction(const std::string& exeDir,
                     DriverAction action,
                     std::string& outMessage,
                     bool& outOpenModal);

// Backwards-compatible wrapper for install action.
bool launchInstallerIfPresent(const std::string& exeDir, std::string& outMessage);

// Starts full zero-trace uninstall:
//   - Removes the user's Startup folder shortcut (tonebus.lnk) immediately.
//   - If tonebus_driver_install.exe is present, launches it elevated with --purge-all --wait-pid <pid> ...
//     so it waits for tonebus.exe to exit, removes driver + driver store + test cert + AppData + allowlisted binaries.
//   - Otherwise performs safe user-space config/registry cleanup via direct Win32 APIs and sets outMessage
//     telling the user they can delete tonebus.exe (zero shell/cmd.exe spawning inside tonebus.exe).
// Returns true if purge started and caller should exit immediately; false if UAC was cancelled.
bool launchFullPurge(const std::string& exeDir,
                     const std::string& appDataDir,
                     bool deleteBinaries,
                     std::string& outMessage);

// Manages the user's Windows Startup folder shortcut (tonebus.lnk) for Launch at startup.
void setLaunchAtStartup(bool enabled);

}  // namespace tonebus::driver_mgr
