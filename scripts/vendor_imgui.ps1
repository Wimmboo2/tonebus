# Vendors Dear ImGui v1.91.8 into third_party/imgui/ for offline split builds.
param(
    [string]$Tag = "v1.91.8"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Dest = Join-Path $Root "third_party\imgui"
$Tmp = Join-Path $env:TEMP "tonebus_imgui_src"

if (Test-Path $Tmp) { Remove-Item -Recurse -Force $Tmp }
git clone --depth 1 --branch $Tag https://github.com/ocornut/imgui.git $Tmp

New-Item -ItemType Directory -Force -Path (Join-Path $Dest "backends") | Out-Null
$CoreFiles = @(
    "imgui.h", "imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp",
    "imgui_widgets.cpp", "imgui_internal.h", "imconfig.h",
    "imstb_rectpack.h", "imstb_textedit.h", "imstb_truetype.h", "LICENSE.txt"
)
foreach ($f in $CoreFiles) {
    Copy-Item -Force (Join-Path $Tmp $f) (Join-Path $Dest $f)
}

$BackendFiles = @(
    "imgui_impl_sdl2.h", "imgui_impl_sdl2.cpp",
    "imgui_impl_opengl3.h", "imgui_impl_opengl3.cpp", "imgui_impl_opengl3_loader.h",
    "imgui_impl_win32.h", "imgui_impl_win32.cpp",
    "imgui_impl_dx11.h", "imgui_impl_dx11.cpp"
)
foreach ($f in $BackendFiles) {
    Copy-Item -Force (Join-Path $Tmp "backends\$f") (Join-Path $Dest "backends\$f")
}

Remove-Item -Recurse -Force $Tmp
Write-Host "Vendored Dear ImGui $Tag into $Dest"
