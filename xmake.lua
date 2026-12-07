-- ============================================================
-- CasaBuilder xmake.lua
-- Cross-compile from macOS (M3) → Android ARM64
--
-- Prerequisites on your Mac:
--   brew install xmake
--   Download Android NDK r28c from:
--   https://developer.android.com/ndk/downloads
--   Extract to ~/android-ndk-r28c (or set NDK env var)
--
-- Build:
--   xmake f -y -p android -a arm64-v8a -m release \
--     --ndk=~/android-ndk-r28c
--   xmake
--
-- Output: build/android/arm64-v8a/release/libcasabuilder.so
-- Then pack into .levipack (see package.sh)
-- ============================================================

set_project("casa-builder")
set_version("1.0.0")

-- Target platform must be set via CLI: xmake f -p android -a arm64-v8a
if is_plat("android") then
    set_toolchains("ndk")
end

target("casabuilder")
    set_kind("shared")                -- .so
    set_languages("c++17")

    -- Source files
    add_files(
        "src/main.cpp",
        "src/structure/McStructureParser.cpp",
        "src/build/BuildManager.cpp",
        "src/render/GhostRenderer.cpp",
        "src/ui/ModMenu.cpp"
    )

    -- Include paths
    add_includedirs("include")

    -- Android system libraries
    add_syslinks(
        "android",   -- Android native
        "log",       -- __android_log_print
        "EGL",       -- eglSwapBuffers hook
        "GLESv3",    -- OpenGL ES 3.0
        "dl",        -- dlopen / dlsym
        "pthread"    -- std::mutex
    )

    -- Compiler flags
    add_cxxflags(
        "-fvisibility=hidden",       -- hide symbols except explicitly exported
        "-ffunction-sections",
        "-fdata-sections",
        "-O2",
        "-march=armv8-a",
        "-fno-rtti"                  -- smaller binary
    )

    -- Linker flags
    add_ldflags(
        "-Wl,--gc-sections",         -- strip unused code
        "-Wl,-z,nocopyreloc"
    )

    -- Export only leviModInit and the constructor
    -- (everything else hidden via -fvisibility=hidden)

    -- Optional: link ImGui if you have it from LeviLamroid
    -- add_includedirs("$(projectdir)/third_party/imgui")
    -- add_files("third_party/imgui/imgui.cpp",
    --           "third_party/imgui/imgui_draw.cpp",
    --           "third_party/imgui/imgui_tables.cpp",
    --           "third_party/imgui/imgui_widgets.cpp",
    --           "third_party/imgui/backends/imgui_impl_opengl3.cpp")
    -- add_defines("HAS_IMGUI=1")

    -- Realme C75 target: ARM64, Android 10+
    if is_plat("android") then
        set_targetdir("$(buildir)/android/arm64-v8a/$(mode)")
    end
