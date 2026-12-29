#include <SDL.h>
#include <SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../ui/app_ui.h"
#include "../ui/mock_engine.h"
#include "../ui/theme.h"

int main(int argc, char** argv) {
    int winW = 1180;
    int winH = 720;
    const char* startView = nullptr;
    bool demoPlaying = false;
    bool openUninstallModal = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            winW = std::max(900, std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            winH = std::max(580, std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--view") == 0 && i + 1 < argc) {
            startView = argv[++i];
        } else if (std::strcmp(argv[i], "--demo-playing") == 0) {
            demoPlaying = true;
        } else if (std::strcmp(argv[i], "--open-uninstall-modal") == 0) {
            openUninstallModal = true;
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    const char* glslVersion = "#version 130";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    const SDL_WindowFlags winFlags = static_cast<SDL_WindowFlags>(
        SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);

    SDL_Window* window = SDL_CreateWindow(
        "tonebus",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        winW,
        winH,
        winFlags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 900, 580);

    SDL_GLContext glCtx = SDL_GL_CreateContext(window);
    if (!glCtx) {
        std::fprintf(stderr, "Core 3.0 GL context failed, retrying compatibility profile: %s\n", SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        glslVersion = "#version 120";
        glCtx = SDL_GL_CreateContext(window);
        if (!glCtx) {
            std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 1;
        }
    }

    SDL_GL_MakeCurrent(window, glCtx);
    SDL_GL_SetSwapInterval(0);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    tonebus::applyImGuiTheme();
    const tonebus::ThemeFonts fonts = tonebus::ThemeFonts::load();

    ImGui_ImplSDL2_InitForOpenGL(window, glCtx);
    ImGui_ImplOpenGL3_Init(glslVersion);

    tonebus::MockEngine engine;
    const bool isSoundboard = (startView && std::strcmp(startView, "soundboard") == 0);
    if (startView) {
        tonebus::Command navCmd;
        navCmd.type = tonebus::CommandType::SetNav;
        if (isSoundboard) navCmd.intVal = static_cast<int>(tonebus::NavSection::Soundboard);
        else if (std::strcmp(startView, "fx") == 0) navCmd.intVal = static_cast<int>(tonebus::NavSection::FxRack);
        else if (std::strcmp(startView, "hotkeys") == 0) navCmd.intVal = static_cast<int>(tonebus::NavSection::Hotkeys);
        else if (std::strcmp(startView, "setup") == 0) navCmd.intVal = static_cast<int>(tonebus::NavSection::AudioSetup);
        else navCmd.intVal = static_cast<int>(tonebus::NavSection::Voicebox);
        engine.dispatch(navCmd);
    }
    auto triggerDemoClips = [&]() {
        tonebus::Command c1; c1.type = tonebus::CommandType::TriggerClip; c1.id = "clip_airhorn";
        tonebus::Command c2; c2.type = tonebus::CommandType::TriggerClip; c2.id = "clip_applause";
        engine.dispatch(c1);
        engine.dispatch(c2);
    };
    if (demoPlaying) {
        tonebus::Command hm; hm.type = tonebus::CommandType::SetHearMyself; hm.boolVal = true;
        engine.dispatch(hm);
        triggerDemoClips();
        // Stagger initial progress so both pads show distinct live sweeps immediately.
        engine.tick(0.05f);
        if (isSoundboard) {
            for (int i = 0; i < 40; ++i) engine.tick(0.04f);
            tonebus::Command c1; c1.type = tonebus::CommandType::TriggerClip; c1.id = "clip_applause";
            engine.dispatch(c1);
            engine.dispatch(c1);  // stop if toggle
            engine.dispatch(c1);  // restart fresh
            for (int i = 0; i < 16; ++i) engine.tick(0.04f);
        }
    }
    tonebus::AppUI ui(engine, fonts);
    if (openUninstallModal) ui.openUninstallModal();

    bool running = true;
    bool maximized = false;
    bool dragging = false;
    int dragOffsetX = 0;
    int dragOffsetY = 0;

    auto syncCallbacks = [&]() {
        tonebus::WindowCallbacks cbs;
        cbs.isMaximized = maximized;
        cbs.onMinimize = [&]() { SDL_MinimizeWindow(window); };
        cbs.onToggleMaximize = [&]() {
            maximized = !maximized;
            if (maximized) SDL_MaximizeWindow(window);
            else SDL_RestoreWindow(window);
        };
        cbs.onClose = [&]() { running = false; };
        cbs.onBeginDrag = [&]() {
            int gx = 0, gy = 0, wx = 0, wy = 0;
            SDL_GetGlobalMouseState(&gx, &gy);
            SDL_GetWindowPosition(window, &wx, &wy);
            dragOffsetX = gx - wx;
            dragOffsetY = gy - wy;
            dragging = true;
        };
        ui.setWindowCallbacks(std::move(cbs));
    };
    syncCallbacks();

    Uint64 lastCounter = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL2_ProcessEvent(&ev);
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_WINDOWEVENT &&
                       ev.window.event == SDL_WINDOWEVENT_CLOSE &&
                       ev.window.windowID == SDL_GetWindowID(window)) {
                running = false;
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                dragging = false;
            }
        }

        if (dragging && !maximized) {
            int gx = 0, gy = 0;
            Uint32 btns = SDL_GetGlobalMouseState(&gx, &gy);
            if ((btns & SDL_BUTTON_LMASK) == 0) {
                dragging = false;
            } else {
                SDL_SetWindowPosition(window, gx - dragOffsetX, gy - dragOffsetY);
            }
        }

        const Uint64 now = SDL_GetPerformanceCounter();
        const float dt = static_cast<float>(std::clamp(static_cast<double>(now - lastCounter) / freq, 0.001, 0.05));
        lastCounter = now;

        engine.tick(dt);
        if (demoPlaying && isSoundboard) {
            const auto& snap = engine.snapshot();
            bool airhornOn = false;
            bool applauseOn = false;
            for (const auto& c : snap.clips) {
                if (c.id == "clip_airhorn") airhornOn = c.isPlaying;
                if (c.id == "clip_applause") applauseOn = c.isPlaying;
            }
            if (!airhornOn) {
                tonebus::Command c; c.type = tonebus::CommandType::TriggerClip; c.id = "clip_airhorn";
                engine.dispatch(c);
            }
            if (!applauseOn) {
                tonebus::Command c; c.type = tonebus::CommandType::TriggerClip; c.id = "clip_applause";
                engine.dispatch(c);
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        ui.render();

        ImGui::Render();
        glViewport(0, 0, static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
        glClearColor(0.071f, 0.071f, 0.071f, 1.0f);  // #121212
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
        SDL_Delay(16);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DeleteContext(glCtx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
