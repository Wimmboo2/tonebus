#pragma once

#include <string>

namespace tonebus::driver_mgr {

// Looks for <exeDir>/driver/tonebus_driver_install.exe and launches it elevated if found.
// Returns true if installer launched, false if absent (sets user-facing guidance message).
bool launchInstallerIfPresent(const std::string& exeDir, std::string& outMessage);

// Updates HKCU\Software\Microsoft\Windows\CurrentVersion\Run for Launch at startup.
void setLaunchAtStartup(bool enabled);

}  // namespace tonebus::driver_mgr
