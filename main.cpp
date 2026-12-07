#include <jni.h>
#include <dlfcn.h>
#include <android/log.h>
#include <pthread.h>
#include "build/BuildManager.h"
#include "render/GhostRenderer.h"
#include "ui/ModMenu.h"

#define LOG_TAG "CasaBuilder"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ============================================================
// LeviLauncher Preloader API
// A preload-native mod's .so is loaded before libminecraftpe.so
// starts its main loop. We get a single entry point:
//   leviModInit(LeviModContext*)
// and register tick/render hooks through the context.
//
// If the LeviLauncher SDK headers aren't available yet, the
// __attribute__((constructor)) fallback below works instead —
// it fires when the .so is dlopen'd by the launcher.
// ============================================================

// ---- Minimal stub for LeviLauncher context (replace with real SDK header) ----
struct LeviModContext {
    // Called once per game tick on the server thread
    void (*registerTickHook)(void (*fn)(void* localPlayer));
    // Called once per render frame (before swap) on the render thread
    void (*registerRenderHook)(void (*fn)());
    // Called when a touch event hits the trigger region
    void (*registerTouchHook)(void (*fn)(float x, float y, int action));
    // Log
    void (*log)(const char* tag, const char* msg);
};

// ============================================================
// Tick hook — BuildManager.onTick
// ============================================================
static void onGameTick(void* localPlayer) {
    BuildManager::get().onTick(localPlayer);
}

// ============================================================
// Render hook — GhostRenderer.onPreSwap + ModMenu.onFrame
// ============================================================
static void onRenderFrame() {
    // View/proj matrices need to be pulled from MCBE's renderer each frame.
    // Pattern for grabbing them: hook the render dispatch and read from
    // the camera uniform buffer. Placeholder: identity matrices for now.
    // TODO: wire up actual view+proj from MCBE LevelRenderer.
    static float ident[16] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    GhostRenderer::get().updateViewProj(ident, ident);
    ModMenu::get().onFrame();
}

// ============================================================
// Touch hook — menu toggle + trigger button
// action: 0=down, 1=up, 2=move
// ============================================================
static float g_touchStartX = 0.f, g_touchStartY = 0.f;
static bool  g_inTriggerZone = false;

static void onTouch(float x, float y, int action) {
    // Floating trigger button: bottom-right corner 80×80px
    // (adjust to screen resolution if needed)
    // For the menu toggle: two-finger tap detected by action == 5 (POINTER_DOWN)
    // These coords are in screen pixels — adjust to your resolution.

    const float screenW  = 1080.f; // Realme C75 width
    const float screenH  = 2400.f;
    const float btnSize  = 80.f;
    const float btnX     = screenW - btnSize - 20.f;
    const float btnY     = screenH - btnSize - 120.f;

    // Menu toggle zone: top-right 60×60
    const float menuBtnX = screenW - 60.f - 10.f;
    const float menuBtnY = 10.f;

    if (action == 0) { // DOWN
        if (x >= menuBtnX && y >= menuBtnY && x <= screenW && y <= menuBtnY + 60.f) {
            ModMenu::get().toggle();
            return;
        }
        if (x >= btnX && y >= btnY) {
            g_inTriggerZone = true;
        }
    } else if (action == 1 && g_inTriggerZone) { // UP inside trigger zone
        ModMenu::get().onTriggerButton();
        g_inTriggerZone = false;
    } else if (action == 2) { // MOVE — drag to shift ghost offset
        // If menu is closed and we're dragging in a valid area,
        // convert drag delta to offset shift
        // (fine-grained dragging for ghost position)
    }
}

// ============================================================
// Mod entry point — LeviLauncher SDK
// ============================================================
extern "C" __attribute__((visibility("default")))
void leviModInit(LeviModContext* ctx) {
    LOGI("CasaBuilder leviModInit");

    if (!GhostRenderer::get().init()) {
        LOGE("GhostRenderer init failed");
    }

    if (ctx) {
        ctx->registerTickHook(onGameTick);
        ctx->registerRenderHook(onRenderFrame);
        ctx->registerTouchHook(onTouch);
    }

    LOGI("CasaBuilder ready. Load a .mcstructure via the menu.");
}

// ============================================================
// Fallback constructor — fires if leviModInit isn't called
// (e.g. when loaded via manual dlopen or an older launcher)
// ============================================================
__attribute__((constructor))
static void modConstructor() {
    LOGI("CasaBuilder constructor — launcher did not call leviModInit");
    GhostRenderer::get().init();
}
