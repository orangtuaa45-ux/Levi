#pragma once
#include <string>
#include <vector>
#include <functional>

// ============================================================
// ModMenu
// Touch-friendly overlay UI rendered via ImGui (or a minimal
// custom touch widget if ImGui isn't available in the env).
//
// Sections:
//   1. Structure picker (file browser → /sdcard/)
//   2. Offset control (move ghost X/Y/Z, lock button)
//   3. Build controls (Manual trigger, Auto toggle, progress)
//   4. Ghost settings (opacity slider, enable toggle)
//   5. Status line (block count, current mode)
// ============================================================

class ModMenu {
public:
    static ModMenu& get();

    bool  visible = false;
    void  toggle() { visible = !visible; }

    // Call each frame if visible — renders the touch UI
    void  onFrame();

    // Called by the input hook when the trigger button is tapped
    // (we bind it to a floating HUD button always on screen)
    void  onTriggerButton();

private:
    ModMenu() = default;

    // ---- File browser state ----
    std::string              m_currentDir = "/sdcard/";
    std::vector<std::string> m_dirEntries;
    bool                     m_dirDirty   = true;
    void refreshDir();
    void drawFileBrowser();

    // ---- Offset nudge ----
    int m_nudgeStep = 1; // blocks per tap
    void drawOffsetControls();

    // ---- Build controls ----
    void drawBuildControls();

    // ---- Ghost settings ----
    void drawGhostSettings();

    // ---- Status ----
    void drawStatus();

    // ---- Touch-friendly slider helper ----
    // Returns true if value changed
    bool touchSlider(const char* label, float* val, float min, float max, float barW = 300.f);

    // ---- Minimal immediate-mode UI via OpenGL ----
    // If ImGui is linked, we use that. Otherwise fall back to
    // a minimal touch button/slider system drawn with the same
    // GL context as GhostRenderer.
    void beginPanel(float x, float y, float w, float h, const char* title);
    void endPanel();
    bool button(const char* label, float x, float y, float w = 120.f, float h = 48.f);
    void label(const char* text, float x, float y);
};
