#include "ModMenu.h"
#include "../build/BuildManager.h"
#include "../render/GhostRenderer.h"
#include <dirent.h>
#include <android/log.h>
#include <cstring>
#include <cstdio>

// If ImGui is available in the LeviLauncher mod environment, include it.
// LeviLamroid and BedrockTools both ship ImGui — use it if present.
// #include <imgui.h>
// #define HAS_IMGUI 1

#define LOG_TAG "CasaBuilder"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

ModMenu& ModMenu::get() {
    static ModMenu inst;
    return inst;
}

// ============================================================
// File browser
// ============================================================
void ModMenu::refreshDir() {
    m_dirEntries.clear();
    DIR* d = opendir(m_currentDir.c_str());
    if (!d) return;
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr) {
        std::string name = ent->d_name;
        if (name == ".") continue;
        bool isDir  = ent->d_type == DT_DIR;
        bool isMcs  = name.size() > 12 &&
                      name.substr(name.size()-12) == ".mcstructure";
        if (isDir || isMcs)
            m_dirEntries.push_back(name + (isDir ? "/" : ""));
    }
    closedir(d);
    m_dirDirty = false;
}

void ModMenu::drawFileBrowser() {
#ifdef HAS_IMGUI
    ImGui::Text("Structure: %s", m_currentDir.c_str());
    if (m_dirDirty) refreshDir();

    ImGui::BeginChild("files", ImVec2(0, 180), true);
    for (const auto& entry : m_dirEntries) {
        bool isDir = entry.back() == '/';
        if (ImGui::Selectable(entry.c_str())) {
            if (isDir) {
                m_currentDir += entry;
                m_dirDirty = true;
            } else {
                std::string fullPath = m_currentDir + entry;
                bool ok = BuildManager::get().loadStructure(fullPath);
                LOGI("Load %s: %s", fullPath.c_str(), ok ? "OK" : "FAIL");
            }
        }
    }
    ImGui::EndChild();

    if (ImGui::Button(".. (up)")) {
        // Pop last dir component
        if (m_currentDir.size() > 1) {
            auto pos = m_currentDir.rfind('/', m_currentDir.size()-2);
            if (pos != std::string::npos)
                m_currentDir = m_currentDir.substr(0, pos+1);
            m_dirDirty = true;
        }
    }
#endif
}

// ============================================================
// Offset controls
// ============================================================
void ModMenu::drawOffsetControls() {
    auto& bm = BuildManager::get();

#ifdef HAS_IMGUI
    ImGui::Separator();
    ImGui::Text("Ghost Position");

    bool locked = bm.isLocked();
    if (locked) {
        ImGui::TextDisabled("(locked)");
        return;
    }

    int step = m_nudgeStep;
    ImGui::Text("Step: ");
    ImGui::SameLine();
    if (ImGui::Button("1")) m_nudgeStep = 1;
    ImGui::SameLine();
    if (ImGui::Button("4")) m_nudgeStep = 4;
    ImGui::SameLine();
    if (ImGui::Button("8")) m_nudgeStep = 8;

    MCBlockPos off = bm.getOffset();
    ImGui::Text("Offset: (%d, %d, %d)", off.x, off.y, off.z);

    // X axis
    if (ImGui::Button("-X")) bm.shiftOffset(-m_nudgeStep, 0, 0);
    ImGui::SameLine();
    if (ImGui::Button("+X")) bm.shiftOffset( m_nudgeStep, 0, 0);
    ImGui::SameLine();
    // Y axis
    if (ImGui::Button("-Y")) bm.shiftOffset(0, -m_nudgeStep, 0);
    ImGui::SameLine();
    if (ImGui::Button("+Y")) bm.shiftOffset(0,  m_nudgeStep, 0);
    ImGui::SameLine();
    // Z axis
    if (ImGui::Button("-Z")) bm.shiftOffset(0, 0, -m_nudgeStep);
    ImGui::SameLine();
    if (ImGui::Button("+Z")) bm.shiftOffset(0, 0,  m_nudgeStep);

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.7f, 0.2f, 1.f));
    if (ImGui::Button("LOCK & CONFIRM", ImVec2(200, 40))) {
        bm.lockOffset();
    }
    ImGui::PopStyleColor();
#endif
}

// ============================================================
// Build controls
// ============================================================
void ModMenu::drawBuildControls() {
    auto& bm = BuildManager::get();

#ifdef HAS_IMGUI
    ImGui::Separator();
    ImGui::Text("Build");

    if (!bm.hasStructure()) {
        ImGui::TextDisabled("No structure loaded");
        return;
    }
    if (!bm.isLocked()) {
        ImGui::TextDisabled("Lock position first");
        return;
    }

    // Progress bar
    float prog = bm.progress();
    char progLabel[64];
    snprintf(progLabel, sizeof(progLabel), "%d / %d", bm.blocksPlaced(), bm.blocksTotal());
    ImGui::ProgressBar(prog, ImVec2(-1, 20), progLabel);

    ImGui::Spacing();

    // Manual trigger button — big, easy to tap
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.4f, 0.9f, 1.f));
    if (ImGui::Button("PLACE ONE", ImVec2(140, 50))) {
        bm.setMode(BuildManager::Mode::Manual);
        bm.triggerOnce();
    }
    ImGui::PopStyleColor();

    ImGui::SameLine();

    // Auto toggle
    bool isAuto = (bm.getMode() == BuildManager::Mode::Auto);
    ImGui::PushStyleColor(ImGuiCol_Button,
        isAuto ? ImVec4(0.9f, 0.3f, 0.1f, 1.f) : ImVec4(0.1f, 0.7f, 0.1f, 1.f));
    if (ImGui::Button(isAuto ? "STOP AUTO" : "AUTO BUILD", ImVec2(140, 50))) {
        if (isAuto) {
            bm.setMode(BuildManager::Mode::Idle);
        } else {
            bm.setMode(BuildManager::Mode::Auto);
        }
    }
    ImGui::PopStyleColor();

    ImGui::Spacing();

    // Batch size slider
    int batch = bm.cfg.batchPerTick;
    if (ImGui::SliderInt("Blocks/tick", &batch, 1, 256)) {
        bm.cfg.batchPerTick = batch;
    }

    // Auto swap toggle
    bool swap = bm.cfg.autoSwapInv;
    if (ImGui::Checkbox("Auto-swap inventory", &swap)) {
        bm.cfg.autoSwapInv = swap;
    }
#endif
}

// ============================================================
// Ghost settings
// ============================================================
void ModMenu::drawGhostSettings() {
#ifdef HAS_IMGUI
    auto& gr = GhostRenderer::get();
    ImGui::Separator();
    ImGui::Text("Ghost Preview");
    ImGui::Checkbox("Show ghost", &gr.enabled);
    if (gr.enabled) {
        float op = gr.opacity;
        if (ImGui::SliderFloat("Opacity", &op, 0.05f, 1.0f, "%.2f")) {
            gr.opacity = op;
        }
    }
#endif
}

// ============================================================
// Status
// ============================================================
void ModMenu::drawStatus() {
#ifdef HAS_IMGUI
    auto& bm = BuildManager::get();
    ImGui::Separator();
    ImGui::Text("Mode: %s",
        bm.getMode() == BuildManager::Mode::Auto   ? "AUTO" :
        bm.getMode() == BuildManager::Mode::Manual ? "MANUAL" : "IDLE");
    if (bm.hasStructure()) {
        const auto& s = bm.getStructure();
        ImGui::Text("Structure: %dx%dx%d, %d blocks",
            s.sizeX, s.sizeY, s.sizeZ, (int)s.blocks.size());
    }
#endif
}

// ============================================================
// onTriggerButton — called by floating HUD button
// Places one block in manual mode
// ============================================================
void ModMenu::onTriggerButton() {
    auto& bm = BuildManager::get();
    if (bm.getMode() == BuildManager::Mode::Idle)
        bm.setMode(BuildManager::Mode::Manual);
    bm.triggerOnce();
}

// ============================================================
// Main frame render
// ============================================================
void ModMenu::onFrame() {
    if (!visible) return;

#ifdef HAS_IMGUI
    ImGui::SetNextWindowSize(ImVec2(340, 580), ImGuiCond_Once);
    ImGui::SetNextWindowPos(ImVec2(20, 60),   ImGuiCond_Once);
    ImGui::Begin("Casa Builder", &visible,
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);

    drawFileBrowser();
    drawOffsetControls();
    drawBuildControls();
    drawGhostSettings();
    drawStatus();

    ImGui::End();
#else
    // No ImGui: log a reminder. In a real build you'd link ImGui from
    // LeviLamroid's headers or implement a minimal touch overlay.
    LOGI("ModMenu: ImGui not linked — UI unavailable");
#endif
}
