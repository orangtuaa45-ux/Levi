#pragma once
#include "../structure/McStructureParser.h"
#include <atomic>
#include <thread>
#include <mutex>
#include <functional>

// ============================================================
// BuildManager
// Owns the loaded structure, placement offset, and the
// auto-build loop. Talks to the game via raw memory ops.
// ============================================================

// Forward decls for MCBE types (resolved at runtime)
struct Vec3   { float x, y, z; };
struct MCBlockPos { int x, y, z; };

class BuildManager {
public:
    // ---- State ----
    enum class Mode { Idle, Manual, Auto };

    // ---- Config (written from UI) ----
    struct Config {
        float   buildDelayMs   = 0.f;    // 0 = max speed
        bool    autoSwapInv    = true;   // pull from inventory if not on hotbar
        int     batchPerTick   = 64;     // blocks placed per game tick in Auto mode
    };

    static BuildManager& get();

    // ---- Structure management ----
    bool        loadStructure(const std::string& path);
    void        unloadStructure();
    bool        hasStructure() const { return m_structureLoaded; }
    const StructureData& getStructure() const { return m_structure; }

    // ---- Placement offset (ghost position) ----
    MCBlockPos  getOffset()   const { return m_offset; }
    void        setOffset(MCBlockPos o);
    void        shiftOffset(int dx, int dy, int dz);
    void        lockOffset();   // freeze — no more dragging
    bool        isLocked() const { return m_locked; }

    // ---- Mode control ----
    Mode        getMode()     const { return m_mode; }
    void        setMode(Mode m);
    void        triggerOnce();  // place one block manually

    // ---- Progress ----
    int         blocksTotal()  const { return m_totalBlocks; }
    int         blocksPlaced() const { return m_placedCount; }
    float       progress()     const;

    // ---- Tick hook — call from game thread each tick ----
    void        onTick(void* localPlayer);

    Config      cfg;

private:
    BuildManager() = default;

    // ---- Structure data ----
    StructureData   m_structure;
    bool            m_structureLoaded = false;

    // ---- Placement state ----
    MCBlockPos      m_offset    = {0, 0, 0};
    bool            m_locked    = false;
    Mode            m_mode      = Mode::Idle;
    int             m_nextBlock = 0;   // index into m_structure.blocks
    int             m_placedCount = 0;
    int             m_totalBlocks = 0;
    bool            m_manualTrigger = false;

    // ---- Internal ----
    void        placeBlock(void* localPlayer, const StructureBlock& sb);
    bool        ensureBlockInHotbar(void* localPlayer, const std::string& blockName, int& outSlot);
    void        swapToHotbar(void* localPlayer, int invSlot, int hotbarSlot);

    // ---- MCBE memory helpers ----
    void*       getRegion(void* player);
    void*       getInventory(void* player);
    std::string getHotbarBlockName(void* player, int slot);
    std::string getInventoryBlockName(void* player, int slot);
    void        setSelectedSlot(void* player, int slot);
    void        callSetBlock(void* region, const MCBlockPos& pos, const std::string& blockName,
                             const std::unordered_map<std::string,std::string>& states);

    mutable std::mutex m_mutex;
};
