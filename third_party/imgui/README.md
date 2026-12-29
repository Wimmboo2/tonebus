# Vendored Dear ImGui

`third_party/imgui/` holds Dear ImGui **v1.91.8** (MIT license), vendored directly with zero external package managers (`vcpkg`/`conan`).

- In the E2B Linux preview VM, Dear ImGui is vendored and pre-compiled once into `build/imgui_obj/*.o` so UI iteration builds stay near-instant.
- To vendor locally on Windows as well, run `scripts/vendor_imgui.ps1`.
