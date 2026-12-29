// Windows 10/11 native production host for tonebus.
// Frameless DX11 + Dear ImGui + WASAPI RealAudioEngine + Tray + Hotkeys + Drag-and-Drop.

#ifdef _WIN32

#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <d3d11.h>
#include <dwmapi.h>
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "../core/config_store.h"
#include "../engine/audio_engine.h"
#include "../engine/perf_bench.h"
#include "../ui/app_ui.h"
#include "../ui/theme.h"
#include "driver_mgr.h"
#include "resource.h"
#include "win32_hotkeys.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

constexpr UINT WM_TONEBUS_TRAY = WM_APP + 101;
constexpr UINT kTrayIconId = 1;
constexpr UINT kMenuOpen = 2001;
constexpr UINT kMenuVc = 2002;
constexpr UINT kMenuHm = 2003;
constexpr UINT kMenuStopAll = 2004;
constexpr UINT kMenuQuit = 2005;

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
IDXGISwapChain* g_swapChain = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
UINT g_resizeW = 0;
UINT g_resizeH = 0;

HWND g_hwnd = nullptr;
HICON g_trayIcon = nullptr;
bool g_running = true;
bool g_hiddenToTray = false;
bool g_hotkeyCapture = false;
bool g_dragRequested = false;

tonebus::RealAudioEngine* g_engine = nullptr;
tonebus::Win32Hotkeys g_hotkeys;

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

bool isSupportedAudioExt(const std::string& path) {
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot);
    for (char& c : ext) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return (ext == ".wav" || ext == ".mp3" || ext == ".flac");
}

void enableDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using Fn = BOOL(WINAPI*)(HANDLE);
        auto raw = GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        Fn fn = nullptr;
        std::memcpy(&fn, &raw, sizeof(fn));
        if (fn) {
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4
            if (fn(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)))) return;
        }
    }
    SetProcessDPIAware();
}

// Creates a crisp 32x32 ARGB tonebus bus-mark icon programmatically (zero external .ico dependency).
HICON createTonebusTrayIcon() {
    constexpr int W = 32;
    constexpr int H = 32;
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = W;
    bi.bV5Height = -H;  // top-down
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask   = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask  = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);
    if (!hColor || !bits) return LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));

    uint32_t* px = static_cast<uint32_t*>(bits);
    auto fillRect = [&](int x0, int y0, int x1, int y1, uint32_t argb) {
        for (int y = std::max(0, y0); y < std::min(H, y1); ++y) {
            for (int x = std::max(0, x0); x < std::min(W, x1); ++x) {
                px[y * W + x] = argb;
            }
        }
    };

    // Dark obsidian rounded base (#121212) + crisp #00d4ff 3-bar bus emblem
    fillRect(2, 2, 30, 30, 0xFF121212);
    fillRect(2, 2, 30, 3, 0xFF2E2E2E);
    fillRect(2, 29, 30, 30, 0xFF2E2E2E);
    fillRect(2, 2, 3, 30, 0xFF2E2E2E);
    fillRect(29, 2, 30, 30, 0xFF2E2E2E);

    constexpr uint32_t kCyan = 0xFF00D4FF;
    fillRect(6, 15, 26, 17, kCyan);  // center bus rail
    fillRect(7, 10, 11, 22, kCyan);
    fillRect(14, 6, 18, 26, kCyan);
    fillRect(21, 11, 25, 21, kCyan);

    HBITMAP hMask = CreateBitmap(W, H, 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmColor = hColor;
    ii.hbmMask = hMask;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(hColor);
    DeleteObject(hMask);
    return icon ? icon : LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
}

void addTrayIcon(HWND hwnd) {
    if (!g_trayIcon) {
        g_trayIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),
                                                   MAKEINTRESOURCEW(IDI_TONEBUS),
                                                   IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    }
    if (!g_trayIcon) g_trayIcon = createTonebusTrayIcon();
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TONEBUS_TRAY;
    nid.hIcon = g_trayIcon;
    wcscpy_s(nid.szTip, L"tonebus");
    Shell_NotifyIconW(NIM_ADD, &nid);
}

void removeTrayIcon(HWND hwnd) {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

void showFromTray(HWND hwnd) {
    g_hiddenToTray = false;
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

void hideToTray(HWND hwnd) {
    g_hiddenToTray = true;
    ShowWindow(hwnd, SW_HIDE);
}

void showTrayMenu(HWND hwnd) {
    if (!g_engine) return;
    const auto& snap = g_engine->snapshot();
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuOpen, L"Open tonebus");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (snap.voiceChangerEnabled ? MF_CHECKED : 0), kMenuVc, L"Voice Changer");
    AppendMenuW(menu, MF_STRING | (snap.hearMyself ? MF_CHECKED : 0), kMenuHm, L"Hear Myself");
    AppendMenuW(menu, MF_STRING, kMenuStopAll, L"Stop All Sounds");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuQuit, L"Quit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | TPM_LEFTALIGN,
                                    pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);

    switch (cmd) {
        case kMenuOpen: showFromTray(hwnd); break;
        case kMenuVc: {
            tonebus::Command c; c.type = tonebus::CommandType::SetVoiceChanger; c.boolVal = !snap.voiceChangerEnabled;
            g_engine->dispatch(c);
            break;
        }
        case kMenuHm: {
            tonebus::Command c; c.type = tonebus::CommandType::SetHearMyself; c.boolVal = !snap.hearMyself;
            g_engine->dispatch(c);
            break;
        }
        case kMenuStopAll: {
            tonebus::Command c; c.type = tonebus::CommandType::StopAll;
            g_engine->dispatch(c);
            break;
        }
        case kMenuQuit:
            g_running = false;
            PostQuitMessage(0);
            break;
    }
}

void openAudioFilePicker(HWND hwnd) {
    if (!g_engine) return;
    std::vector<wchar_t> fileBuf(32768, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Audio Files (*.wav;*.mp3;*.flac)\0*.wav;*.mp3;*.flac\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuf.size());
    ofn.lpstrTitle = L"Import Soundboard Clips";
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_PATHMUSTEXIST;

    if (!GetOpenFileNameW(&ofn)) return;

    std::vector<std::string> paths;
    const wchar_t* p = fileBuf.data();
    const std::wstring first = p;
    p += first.size() + 1;
    if (*p == L'\0') {
        const std::string utf = wideToUtf8(first);
        if (isSupportedAudioExt(utf)) paths.push_back(utf);
    } else {
        while (*p != L'\0') {
            const std::wstring name = p;
            const std::wstring full = first + L"\\" + name;
            const std::string utf = wideToUtf8(full);
            if (isSupportedAudioExt(utf)) paths.push_back(utf);
            p += name.size() + 1;
        }
    }
    if (!paths.empty()) {
        g_engine->importClipFiles(paths);
    }
}

void createRtv() {
    ID3D11Texture2D* backBuf = nullptr;
    if (SUCCEEDED(g_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuf)))) {
        g_device->CreateRenderTargetView(backBuf, nullptr, &g_rtv);
        backBuf->Release();
    }
}

void cleanupRtv() {
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
}

bool createDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL level;
    const D3D_FEATURE_LEVEL levels[2] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    if (FAILED(D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &level, &g_context))) {
        return false;
    }
    createRtv();
    return true;
}

void cleanupDeviceD3D() {
    cleanupRtv();
    if (g_swapChain) { g_swapChain->Release(); g_swapChain = nullptr; }
    if (g_context)   { g_context->Release();   g_context = nullptr; }
    if (g_device)    { g_device->Release();    g_device = nullptr; }
}

LRESULT WINAPI wndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;

    switch (msg) {
        case WM_NCCALCSIZE:
            if (wParam == TRUE) return 0;  // Fully frameless client area
            break;

        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hWnd, &pt);
            RECT rc{};
            GetClientRect(hWnd, &rc);
            constexpr int kBorder = 6;
            const bool left = pt.x < kBorder;
            const bool right = pt.x >= rc.right - kBorder;
            const bool top = pt.y < kBorder;
            const bool bottom = pt.y >= rc.bottom - kBorder;
            if (!IsZoomed(hWnd)) {
                if (top && left) return HTTOPLEFT;
                if (top && right) return HTTOPRIGHT;
                if (bottom && left) return HTBOTTOMLEFT;
                if (bottom && right) return HTBOTTOMRIGHT;
                if (left) return HTLEFT;
                if (right) return HTRIGHT;
                if (top) return HTTOP;
                if (bottom) return HTBOTTOM;
            }
            return HTCLIENT;
        }

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 900;
            mmi->ptMinTrackSize.y = 580;
            // Respect taskbar when maximized on frameless window.
            if (HMONITOR hMon = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST)) {
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(hMon, &mi)) {
                    mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                    mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                    mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                    mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
                }
            }
            return 0;
        }

        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) return 0;
            g_resizeW = static_cast<UINT>(LOWORD(lParam));
            g_resizeH = static_cast<UINT>(HIWORD(lParam));
            return 0;

        case WM_DROPFILES: {
            HDROP hDrop = reinterpret_cast<HDROP>(wParam);
            const UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
            std::vector<std::string> imported;
            for (UINT i = 0; i < count; ++i) {
                const UINT len = DragQueryFileW(hDrop, i, nullptr, 0);
                std::wstring buf(len + 1, L'\0');
                DragQueryFileW(hDrop, i, buf.data(), len + 1);
                buf.resize(len);
                const std::string utf = wideToUtf8(buf);
                if (isSupportedAudioExt(utf)) imported.push_back(utf);
            }
            DragFinish(hDrop);
            if (!imported.empty() && g_engine) {
                g_engine->importClipFiles(imported);
                tonebus::Command nav; nav.type = tonebus::CommandType::SetNav;
                nav.intVal = static_cast<int>(tonebus::NavSection::Soundboard);
                g_engine->dispatch(nav);
            }
            return 0;
        }

        case WM_HOTKEY:
            if (g_engine) g_hotkeys.handleWmHotkey(wParam, *g_engine);
            return 0;

        case WM_TONEBUS_TRAY:
            if (lParam == WM_LBUTTONDBLCLK || lParam == WM_LBUTTONUP) {
                showFromTray(hWnd);
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                showTrayMenu(hWnd);
            }
            return 0;

        case WM_CLOSE:
            if (g_engine && g_engine->snapshot().driver.startMinimizedToTray) {
                hideToTray(hWnd);
                return 0;
            }
            g_running = false;
            DestroyWindow(hWnd);
            return 0;

        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

}  // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int) {
    if (lpCmdLine && std::strstr(lpCmdLine, "--bench") != nullptr) {
        const std::string report = tonebus::runPerformanceBenchmark();
        bool wroteConsole = false;
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            FILE* fp = nullptr;
            if (freopen_s(&fp, "CONOUT$", "w", stdout) == 0 && fp) {
                std::fputs(report.c_str(), fp);
                std::fflush(fp);
                wroteConsole = true;
            }
            FreeConsole();
        }
        const std::string outPath = tonebus::ConfigStore::detectExeDir() + "\\tonebus_bench.txt";
        if (FILE* f = std::fopen(outPath.c_str(), "wb")) {
            std::fwrite(report.data(), 1, report.size(), f);
            std::fclose(f);
        }
        if (!wroteConsole) {
            const std::string msg = report + "\nSaved to: " + outPath;
            MessageBoxA(nullptr, msg.c_str(), "tonebus Benchmark", MB_OK | MB_ICONINFORMATION);
        }
        return 0;
    }

    enableDpiAwareness();

    const bool startInTray = (lpCmdLine && std::strstr(lpCmdLine, "--tray") != nullptr);

    HICON appIconBig = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_TONEBUS),
                                                     IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    HICON appIconSm  = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_TONEBUS),
                                                     IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    if (!appIconBig) appIconBig = createTonebusTrayIcon();
    if (!appIconSm)  appIconSm  = appIconBig;

    WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, wndProc, 0L, 0L, hInstance,
                   appIconBig, LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW)),
                   nullptr, nullptr, L"tonebus_win", appIconSm};
    RegisterClassExW(&wc);

    // Center window on primary monitor work area.
    const int initW = 1180;
    const int initH = 720;
    int posX = 100, posY = 60;
    RECT work{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        posX = work.left + ((work.right - work.left) - initW) / 2;
        posY = work.top + ((work.bottom - work.top) - initH) / 2;
    }

    g_hwnd = CreateWindowW(wc.lpszClassName, L"tonebus",
                           WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
                           posX, posY, initW, initH, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_hwnd) return 1;

    const MARGINS shadow{1, 1, 1, 1};
    DwmExtendFrameIntoClientArea(g_hwnd, &shadow);
    DragAcceptFiles(g_hwnd, TRUE);
    addTrayIcon(g_hwnd);
    g_hotkeys.attachWindow(g_hwnd);

    if (!createDeviceD3D(g_hwnd)) {
        removeTrayIcon(g_hwnd);
        cleanupDeviceD3D();
        DestroyWindow(g_hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    if (startInTray) {
        g_hiddenToTray = true;
        ShowWindow(g_hwnd, SW_HIDE);
    } else {
        ShowWindow(g_hwnd, SW_SHOWDEFAULT);
        UpdateWindow(g_hwnd);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    tonebus::applyImGuiTheme();
    const tonebus::ThemeFonts fonts = tonebus::ThemeFonts::load();

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    const std::string exeDir = tonebus::ConfigStore::detectExeDir();
    tonebus::RealAudioEngine engine(
        {},
        [exeDir](const std::string& action, std::string& outMsg, bool& outOpenModal) {
            tonebus::driver_mgr::DriverAction act = tonebus::driver_mgr::DriverAction::Install;
            if (action == "repair") act = tonebus::driver_mgr::DriverAction::Repair;
            else if (action == "uninstall") act = tonebus::driver_mgr::DriverAction::Uninstall;
            else if (action == "status") act = tonebus::driver_mgr::DriverAction::Status;
            return tonebus::driver_mgr::runDriverAction(exeDir, act, outMsg, outOpenModal);
        },
        [](bool enabled) {
            tonebus::driver_mgr::setLaunchAtStartup(enabled);
        });
    g_engine = &engine;

    tonebus::AppUI ui(engine, fonts);
    tonebus::WindowCallbacks cbs;
    cbs.onMinimize = []() { ShowWindow(g_hwnd, SW_MINIMIZE); };
    cbs.onToggleMaximize = []() { ShowWindow(g_hwnd, IsZoomed(g_hwnd) ? SW_RESTORE : SW_MAXIMIZE); };
    cbs.onClose = []() {
        if (g_engine && g_engine->snapshot().driver.startMinimizedToTray) {
            hideToTray(g_hwnd);
        } else {
            g_running = false;
        }
    };
    cbs.onBeginDrag = []() { g_dragRequested = true; };
    cbs.onAddClip = []() { openAudioFilePicker(g_hwnd); };
    cbs.onHotkeyCaptureChanged = [](bool active) { g_hotkeyCapture = active; };
    cbs.onRequestFullUninstall = [exeDir](bool deleteBinaries) {
        if (!g_engine) return;
        std::string msg;
        // Launch helper BEFORE stopping tonebus so if user declines UAC we keep running seamlessly.
        // Helper waits on --wait-pid before touching any files or driver nodes.
        if (tonebus::driver_mgr::launchFullPurge(exeDir, g_engine->configBaseDir(), deleteBinaries, msg)) {
            g_hotkeys.clear();
            g_engine->shutdownForExit(true /*skipSave*/);
            removeTrayIcon(g_hwnd);
            g_running = false;
            if (!msg.empty()) {
                MessageBoxA(g_hwnd, msg.c_str(), "tonebus Uninstall", MB_OK | MB_ICONINFORMATION);
            }
        } else if (!msg.empty()) {
            MessageBoxA(g_hwnd, msg.c_str(), "tonebus Uninstall", MB_OK | MB_ICONINFORMATION);
        }
    };
    ui.setWindowCallbacks(std::move(cbs));

    LARGE_INTEGER freq{}, last{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }
        if (!g_running) break;

        if (g_dragRequested) {
            g_dragRequested = false;
            ReleaseCapture();
            SendMessageW(g_hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }

        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const float dt = std::clamp(static_cast<float>(now.QuadPart - last.QuadPart) / static_cast<float>(freq.QuadPart), 0.001f, 0.1f);
        last = now;

        engine.tick(dt);
        g_hotkeys.sync(engine.snapshot(), g_hotkeyCapture || engine.isHotkeyCaptureActive());

        // 0 FPS when hidden to tray or minimized — audio + hotkeys stay fully active!
        if (g_hiddenToTray || IsIconic(g_hwnd)) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
            continue;
        }

        if (g_resizeW != 0 && g_resizeH != 0) {
            cleanupRtv();
            g_swapChain->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0);
            g_resizeW = g_resizeH = 0;
            createRtv();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ui.render();
        ImGui::Render();

        const float clearColor[4] = {0.071f, 0.071f, 0.071f, 1.0f};  // #121212
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_context->ClearRenderTargetView(g_rtv, clearColor);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swapChain->Present(1, 0);

        // Idle discipline: ~60 fps focused, ~15 fps unfocused.
        if (GetForegroundWindow() != g_hwnd) {
            Sleep(60);
        }
    }

    g_hotkeys.clear();
    g_engine = nullptr;
    removeTrayIcon(g_hwnd);
    if (g_trayIcon) { DestroyIcon(g_trayIcon); g_trayIcon = nullptr; }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanupDeviceD3D();
    DestroyWindow(g_hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}

#else
int main() { return 0; }
#endif
