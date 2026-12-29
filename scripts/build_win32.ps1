# Fast split Windows build using MSVC (cl.exe) for the Win32 + DX11 host.
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$ImGui = Join-Path $Root "third_party\imgui"
$ObjDir = Join-Path $Root "build\imgui_obj_win"
$OutExe = Join-Path $Root "build\tonebus.exe"

New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null

foreach ($f in @("imgui", "imgui_draw", "imgui_tables", "imgui_widgets")) {
    $obj = Join-Path $ObjDir "$f.obj"
    if (!(Test-Path $obj)) {
        cl /nologo /std:c++17 /O2 /MD /I"$ImGui" /c (Join-Path $ImGui "$f.cpp") /Fo:"$obj"
    }
}
foreach ($f in @("imgui_impl_win32", "imgui_impl_dx11")) {
    $obj = Join-Path $ObjDir "$f.obj"
    if (!(Test-Path $obj)) {
        cl /nologo /std:c++17 /O2 /MD /I"$ImGui" /I"$ImGui\backends" /c (Join-Path $ImGui "backends\$f.cpp") /Fo:"$obj"
    }
}

cl /nologo /std:c++17 /O2 /MD /EHsc /I"$Root\src" /I"$ImGui" /I"$ImGui\backends" `
    "$Root\src\ui\theme.cpp" `
    "$Root\src\ui\icons.cpp" `
    "$Root\src\ui\widgets.cpp" `
    "$Root\src\ui\mock_engine.cpp" `
    "$Root\src\ui\app_ui.cpp" `
    "$Root\src\platform\win32_stub.cpp" `
    "$ObjDir\*.obj" `
    /Fe:"$OutExe" /link /SUBSYSTEM:WINDOWS d3d11.lib dxgi.lib user32.lib gdi32.lib
Write-Host "Built $OutExe"
