// Standalone elevated Win32 installer & zero-trace uninstaller for TonebusAudio.
// Hardware ID: ROOT\TonebusAudio
//
// CLI Modes:
//   --status
//   --install <path_to_inf> [--enable-testsigning]
//   --repair <path_to_inf> [--enable-testsigning]
//   --uninstall
//   --purge-all --wait-pid <pid> --app-dir <dir> --appdata-dir <dir> [--delete-binaries]

#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "../core/purge_safety.h"

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <shellapi.h>
#include <shlobj.h>

namespace fs = std::filesystem;

namespace {

constexpr const wchar_t* kHardwareId = L"ROOT\\TonebusAudio";
constexpr const wchar_t* kInfBaseName = L"TonebusAudio.inf";
constexpr const wchar_t* kCertSubjectToken = L"TonebusAudio";
// Standard Windows MEDIA setup class GUID ({4d36e96c-e325-11ce-bfc1-08002be10318}).
constexpr GUID kTonebusMediaClassGuid = {0x4d36e96c, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

// Exit codes
constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitTestSigningRequired = 10;

std::string toLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::wstring toLowerWide(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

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

std::string getArgUtf8(int argc, wchar_t** argv, const wchar_t* flag) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) {
            return wideToUtf8(argv[i + 1]);
        }
    }
    return {};
}

bool hasFlag(int argc, wchar_t** argv, const wchar_t* flag) {
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) return true;
    }
    return false;
}

bool runCommandCapture(const std::wstring& cmdLine, DWORD& outExitCode, std::string& outOutput) {
    outExitCode = static_cast<DWORD>(-1);
    outOutput.clear();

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

    char buf[1024];
    DWORD nRead = 0;
    while (ReadFile(readPipe, buf, sizeof(buf) - 1, &nRead, nullptr) && nRead > 0) {
        buf[nRead] = '\0';
        outOutput += buf;
        if (outOutput.size() > 65536) break;
    }
    CloseHandle(readPipe);

    WaitForSingleObject(pi.hProcess, 60000);
    GetExitCodeProcess(pi.hProcess, &outExitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// Queries Windows Code Integrity status via ntdll!NtQuerySystemInformation(0x67).
bool isTestSigningEnabled() {
    struct SYSTEM_CODEINTEGRITY_INFORMATION {
        ULONG Length;
        ULONG CodeIntegrityOptions;
    };
    constexpr ULONG kSystemCodeIntegrityInformation = 0x67;
    constexpr ULONG kCodeIntegrityOptionTestSign = 0x02;

    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        using NtQueryFn = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
        auto raw = GetProcAddress(ntdll, "NtQuerySystemInformation");
        NtQueryFn fn = nullptr;
        std::memcpy(&fn, &raw, sizeof(fn));
        if (fn) {
            SYSTEM_CODEINTEGRITY_INFORMATION ci{};
            ci.Length = sizeof(ci);
            ULONG retLen = 0;
            if (fn(kSystemCodeIntegrityInformation, &ci, sizeof(ci), &retLen) == 0) {
                return (ci.CodeIntegrityOptions & kCodeIntegrityOptionTestSign) != 0;
            }
        }
    }

    // Fallback check via bcdedit output.
    DWORD exitCode = 1;
    std::string out;
    if (runCommandCapture(L"bcdedit.exe /enum {current}", exitCode, out) && exitCode == 0) {
        const std::string lo = toLowerAscii(out);
        if (lo.find("testsigning") != std::string::npos && lo.find("yes") != std::string::npos) {
            return true;
        }
    }
    return false;
}

int countTonebusDeviceNodes() {
    int count = 0;
    HDEVINFO devInfo = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (devInfo == INVALID_HANDLE_VALUE) {
        devInfo = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
    }
    if (devInfo == INVALID_HANDLE_VALUE) return 0;

    SP_DEVINFO_DATA data{};
    data.cbSize = sizeof(data);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devInfo, i, &data); ++i) {
        wchar_t hwIds[1024]{};
        if (!SetupDiGetDeviceRegistryPropertyW(devInfo, &data, SPDRP_HARDWAREID, nullptr,
                                               reinterpret_cast<PBYTE>(hwIds), sizeof(hwIds) - sizeof(wchar_t), nullptr)) {
            continue;
        }
        for (const wchar_t* p = hwIds; *p != L'\0'; p += wcslen(p) + 1) {
            if (_wcsicmp(p, kHardwareId) == 0) {
                count++;
                break;
            }
        }
    }
    SetupDiDestroyDeviceInfoList(devInfo);
    return count;
}

bool removeTonebusDeviceNodes() {
    HDEVINFO devInfo = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
    if (devInfo == INVALID_HANDLE_VALUE) return false;

    SP_DEVINFO_DATA data{};
    data.cbSize = sizeof(data);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devInfo, i, &data); ++i) {
        wchar_t hwIds[1024]{};
        if (!SetupDiGetDeviceRegistryPropertyW(devInfo, &data, SPDRP_HARDWAREID, nullptr,
                                               reinterpret_cast<PBYTE>(hwIds), sizeof(hwIds) - sizeof(wchar_t), nullptr)) {
            continue;
        }
        bool match = false;
        for (const wchar_t* p = hwIds; *p != L'\0'; p += wcslen(p) + 1) {
            if (_wcsicmp(p, kHardwareId) == 0) {
                match = true;
                break;
            }
        }
        if (match) {
            SetupDiCallClassInstaller(DIF_REMOVE, devInfo, &data);
        }
    }
    SetupDiDestroyDeviceInfoList(devInfo);
    return true;
}

bool createRootDeviceAndUpdate(const std::wstring& infPath) {
    GUID mediaClassGuid = kTonebusMediaClassGuid;
    HDEVINFO devInfo = SetupDiCreateDeviceInfoList(&mediaClassGuid, nullptr);
    if (devInfo == INVALID_HANDLE_VALUE) return false;

    SP_DEVINFO_DATA data{};
    data.cbSize = sizeof(data);
    if (!SetupDiCreateDeviceInfoW(devInfo, L"TonebusAudio", &mediaClassGuid,
                                  L"Tonebus Virtual Audio Cable", nullptr, DICD_GENERATE_ID, &data)) {
        SetupDiDestroyDeviceInfoList(devInfo);
        return false;
    }

    // Double-NUL terminated multi-sz hardware ID: ROOT\TonebusAudio\0\0
    wchar_t multiHwId[64]{};
    wcscpy_s(multiHwId, kHardwareId);
    const DWORD byteLen = static_cast<DWORD>((wcslen(kHardwareId) + 2) * sizeof(wchar_t));
    if (!SetupDiSetDeviceRegistryPropertyW(devInfo, &data, SPDRP_HARDWAREID,
                                           reinterpret_cast<const BYTE*>(multiHwId), byteLen)) {
        SetupDiDestroyDeviceInfoList(devInfo);
        return false;
    }

    if (!SetupDiCallClassInstaller(DIF_REGISTERDEVICE, devInfo, &data)) {
        SetupDiDestroyDeviceInfoList(devInfo);
        return false;
    }
    SetupDiDestroyDeviceInfoList(devInfo);

    HMODULE newdev = LoadLibraryW(L"newdev.dll");
    if (!newdev) return false;
    using UpdateFn = BOOL(WINAPI*)(HWND, LPCWSTR, LPCWSTR, DWORD, PBOOL);
    auto raw = GetProcAddress(newdev, "UpdateDriverForPlugAndPlayDevicesW");
    UpdateFn updateFn = nullptr;
    std::memcpy(&updateFn, &raw, sizeof(updateFn));
    bool ok = false;
    if (updateFn) {
        BOOL rebootRequired = FALSE;
        ok = updateFn(nullptr, kHardwareId, infPath.c_str(), 1 /*INSTALLFLAG_FORCE*/, &rebootRequired) != FALSE;
    }
    FreeLibrary(newdev);
    return ok;
}

bool installTestCertificateFromFile(const fs::path& cerPath) {
    std::ifstream f(cerPath, std::ios::binary);
    if (!f) return false;
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return false;

    bool allOk = true;
    for (const wchar_t* storeName : {L"Root", L"TrustedPublisher"}) {
        HCERTSTORE hStore = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
                                          CERT_SYSTEM_STORE_LOCAL_MACHINE, storeName);
        if (!hStore) {
            allOk = false;
            continue;
        }
        PCCERT_CONTEXT ctx = CertCreateCertificateContext(X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
                                                          bytes.data(), static_cast<DWORD>(bytes.size()));
        if (ctx) {
            if (!CertAddCertificateContextToStore(hStore, ctx, CERT_STORE_ADD_REPLACE_EXISTING, nullptr)) {
                allOk = false;
            }
            CertFreeCertificateContext(ctx);
        } else {
            allOk = false;
        }
        CertCloseStore(hStore, 0);
    }
    return allOk;
}

void removeTonebusTestCertificates() {
    for (const wchar_t* storeName : {L"Root", L"TrustedPublisher"}) {
        HCERTSTORE hStore = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
                                          CERT_SYSTEM_STORE_LOCAL_MACHINE, storeName);
        if (!hStore) continue;

        std::vector<PCCERT_CONTEXT> toDelete;
        PCCERT_CONTEXT ctx = nullptr;
        while ((ctx = CertEnumCertificatesInStore(hStore, ctx)) != nullptr) {
            wchar_t nameBuf[512]{};
            if (CertGetNameStringW(ctx, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, nameBuf, 512) > 1) {
                if (toLowerWide(nameBuf).find(toLowerWide(kCertSubjectToken)) != std::wstring::npos) {
                    toDelete.push_back(CertDuplicateCertificateContext(ctx));
                }
            }
        }
        for (PCCERT_CONTEXT del : toDelete) {
            // CertDeleteCertificateFromStore frees the context.
            CertDeleteCertificateFromStore(del);
        }
        CertCloseStore(hStore, 0);
    }
}

void removeDriverStorePackages() {
    DWORD exitCode = 1;
    std::string out;
    if (!runCommandCapture(L"pnputil.exe /enum-drivers", exitCode, out) || exitCode != 0) {
        return;
    }

    // Parse blocks for TonebusAudio.inf and delete matching oemXX.inf packages.
    std::istringstream iss(out);
    std::string line;
    std::string currentOem;
    bool matchesTonebus = false;
    std::vector<std::string> oemList;

    auto flushBlock = [&]() {
        if (matchesTonebus && !currentOem.empty()) {
            oemList.push_back(currentOem);
        }
        currentOem.clear();
        matchesTonebus = false;
    };

    while (std::getline(iss, line)) {
        const std::string lo = toLowerAscii(line);
        if (lo.find("published name") != std::string::npos) {
            flushBlock();
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                std::string name = line.substr(colon + 1);
                while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.erase(name.begin());
                while (!name.empty() && (name.back() == '\r' || name.back() == '\n' || name.back() == ' ')) name.pop_back();
                currentOem = name;
            }
        } else if (lo.find("tonebusaudio.inf") != std::string::npos ||
                   lo.find("tonebus virtual") != std::string::npos) {
            matchesTonebus = true;
        }
    }
    flushBlock();

    for (const auto& oem : oemList) {
        DWORD delExit = 0;
        std::string delOut;
        const std::wstring cmd = L"pnputil.exe /delete-driver " + utf8ToWide(oem) + L" /uninstall /force";
        runCommandCapture(cmd, delExit, delOut);
    }
}

void removeStartupRegistryKey() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, L"tonebus");
        RegCloseKey(hKey);
    }

    wchar_t startupDir[MAX_PATH * 4]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_STARTUP, nullptr, SHGFP_TYPE_CURRENT, startupDir))) {
        std::error_code ec;
        fs::remove(fs::path(startupDir) / L"tonebus.lnk", ec);
    }
}

void waitForPidExit(DWORD pid) {
    if (pid == 0) return;
    HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!hProc) return;
    WaitForSingleObject(hProc, 15000);
    CloseHandle(hProc);
}

void scheduleSelfDelete() {
    wchar_t selfPath[MAX_PATH * 4]{};
    const DWORD len = GetModuleFileNameW(nullptr, selfPath, static_cast<DWORD>(sizeof(selfPath) / sizeof(selfPath[0])));
    if (len == 0) return;
    const std::wstring cmd =
        L"cmd.exe /C timeout /t 1 /nobreak >nul & del /f /q \"" + std::wstring(selfPath, len) + L"\"";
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

int cmdStatus() {
    const int nodes = countTonebusDeviceNodes();
    if (nodes > 0) {
        std::cout << "INSTALLED\n";
        return kExitOk;
    }
    if (!isTestSigningEnabled()) {
        std::cout << "NOT_INSTALLED\n";
        return kExitOk;
    }
    std::cout << "NOT_INSTALLED_TESTSIGNING_ON\n";
    return kExitOk;
}

int cmdInstallOrRepair(const fs::path& infPath, bool repair, bool allowEnableTestSigning) {
    std::error_code ec;
    if (infPath.empty() || !fs::exists(infPath, ec)) {
        std::cerr << "ERROR: INF file not found: " << infPath.string() << "\n";
        return kExitError;
    }

    const fs::path dir = infPath.parent_path();
    const fs::path sysPath = dir / "TonebusAudio.sys";
    const fs::path catPath = dir / "TonebusAudio.cat";
    const fs::path cerPath = dir / "TonebusAudioTest.cer";

    if (!fs::exists(sysPath, ec) || !fs::exists(catPath, ec)) {
        std::cerr << "ERROR: Missing TonebusAudio.sys or TonebusAudio.cat next to INF.\n";
        return kExitError;
    }

    const bool hasTestCert = fs::exists(cerPath, ec);
    if (hasTestCert && !isTestSigningEnabled()) {
        if (!allowEnableTestSigning) {
            std::cerr << "WARNING: Test-signed package requires Windows Test-Signing mode.\n"
                      << "Note: Some kernel anti-cheat games block Test-Signing mode.\n"
                      << "Re-run with --enable-testsigning to enable bcdedit /set testsigning on, or use a signed virtual cable.\n";
            return kExitTestSigningRequired;
        }
        DWORD bcdExit = 1;
        std::string bcdOut;
        runCommandCapture(L"bcdedit.exe /set testsigning on", bcdExit, bcdOut);
        std::cout << "TESTSIGNING_ENABLED_REBOOT_REQUIRED\n";
    }

    if (repair) {
        removeTonebusDeviceNodes();
        removeDriverStorePackages();
    }

    if (hasTestCert) {
        installTestCertificateFromFile(cerPath);
    }

    DWORD pnpExit = 1;
    std::string pnpOut;
    const std::wstring addCmd = L"pnputil.exe /add-driver \"" + utf8ToWide(infPath.string()) + L"\" /install";
    runCommandCapture(addCmd, pnpExit, pnpOut);

    if (countTonebusDeviceNodes() == 0) {
        if (!createRootDeviceAndUpdate(utf8ToWide(infPath.string()))) {
            std::cerr << "ERROR: Failed to register " << wideToUtf8(kHardwareId) << " device node.\n";
            if (!pnpOut.empty()) std::cerr << pnpOut << "\n";
            return kExitError;
        }
    }

    std::cout << (repair ? "REPAIRED\n" : "INSTALLED\n");
    return kExitOk;
}

int cmdUninstall() {
    removeTonebusDeviceNodes();
    removeDriverStorePackages();
    removeTonebusTestCertificates();
    std::cout << "UNINSTALLED\n";
    return kExitOk;
}

int cmdPurgeAll(DWORD waitPid, const std::string& appDirStr, const std::string& appDataDirStr, bool deleteBinaries) {
    // 1. Wait cleanly for tonebus.exe to release files & audio handles.
    waitForPidExit(waitPid);

    // 2. Full kernel driver + Driver Store + test cert removal.
    removeTonebusDeviceNodes();
    removeDriverStorePackages();
    removeTonebusTestCertificates();

    // 3. Remove HKCU startup entry.
    removeStartupRegistryKey();

    // 4. Safely remove validated %APPDATA%\tonebus\ config directory.
    std::error_code ec;
    if (!appDataDirStr.empty() && tonebus::purge_safety::isSafeAppDataPurgePath(appDataDirStr)) {
        fs::remove_all(fs::path(appDataDirStr), ec);
    }

    // 5. Remove portable flag & portable data subfolder strictly inside <app-dir>.
    if (!appDirStr.empty()) {
        const fs::path appDir(appDirStr);
        fs::remove(appDir / "portable.flag", ec);
        if (fs::exists(appDir / "tonebus_data", ec)) {
            fs::remove_all(appDir / "tonebus_data", ec);
        }
        if (fs::exists(appDir / "data" / "config.json", ec)) {
            fs::remove_all(appDir / "data", ec);
        }

        // 6. CRITICAL SAFETY: NEVER recursively delete <app-dir>.
        // Only delete exact allowlisted files inside <app-dir> and remove driver\ ONLY if empty.
        if (deleteBinaries) {
            for (const char* rel : tonebus::purge_safety::allowlistedAppFiles()) {
                if (tonebus::purge_safety::isAllowlistedAppBinary(rel)) {
                    fs::remove(appDir / rel, ec);
                }
            }
            const fs::path drvDir = appDir / "driver";
            if (fs::exists(drvDir, ec) && fs::is_empty(drvDir, ec)) {
                RemoveDirectoryW(utf8ToWide(drvDir.string()).c_str());
            }
        }
    }

    std::cout << "PURGE_COMPLETE\n";
    if (deleteBinaries) {
        scheduleSelfDelete();
    }
    return kExitOk;
}

}  // namespace

int main() {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc < 2) {
        std::cout << "Usage:\n"
                  << "  tonebus_driver_install.exe --status\n"
                  << "  tonebus_driver_install.exe --install <TonebusAudio.inf> [--enable-testsigning]\n"
                  << "  tonebus_driver_install.exe --repair <TonebusAudio.inf> [--enable-testsigning]\n"
                  << "  tonebus_driver_install.exe --uninstall\n"
                  << "  tonebus_driver_install.exe --purge-all --wait-pid <pid> --app-dir <dir> --appdata-dir <dir> [--delete-binaries]\n";
        if (argv) LocalFree(argv);
        return kExitError;
    }

    int rc = kExitError;
    const bool enableTestSigning = hasFlag(argc, argv, L"--enable-testsigning");

    if (hasFlag(argc, argv, L"--status")) {
        rc = cmdStatus();
    } else if (hasFlag(argc, argv, L"--install")) {
        rc = cmdInstallOrRepair(fs::path(getArgUtf8(argc, argv, L"--install")), false, enableTestSigning);
    } else if (hasFlag(argc, argv, L"--repair")) {
        rc = cmdInstallOrRepair(fs::path(getArgUtf8(argc, argv, L"--repair")), true, enableTestSigning);
    } else if (hasFlag(argc, argv, L"--uninstall")) {
        rc = cmdUninstall();
    } else if (hasFlag(argc, argv, L"--purge-all")) {
        const std::string pidStr = getArgUtf8(argc, argv, L"--wait-pid");
        const DWORD pid = pidStr.empty() ? 0 : static_cast<DWORD>(std::strtoul(pidStr.c_str(), nullptr, 10));
        const std::string appDir = getArgUtf8(argc, argv, L"--app-dir");
        const std::string appDataDir = getArgUtf8(argc, argv, L"--appdata-dir");
        const bool deleteBins = hasFlag(argc, argv, L"--delete-binaries");
        rc = cmdPurgeAll(pid, appDir, appDataDir, deleteBins);
    } else {
        std::cerr << "ERROR: Unknown command flag.\n";
    }

    LocalFree(argv);
    return rc;
}

#else
int main() {
    std::cerr << "tonebus_driver_install is Windows-only.\n";
    return 1;
}
#endif
