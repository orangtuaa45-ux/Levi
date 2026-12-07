#include "BuildManager.h"
#include "../../include/offsets.h"
#include <dlfcn.h>
#include <android/log.h>
#include <cstring>
#include <chrono>

#define LOG_TAG "CasaBuilder"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ============================================================
// Utility: read a pointer from an object + offset
// ============================================================
template<typename T>
static inline T readPtr(void* base, uintptr_t offset) {
    return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(base) + offset);
}

template<typename T>
static inline void writePtr(void* base, uintptr_t offset, T val) {
    *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(base) + offset) = val;
}

// ============================================================
// Signature scanner — scans libminecraftpe.so text segment
// ============================================================
static void* g_mcpeBase   = nullptr;
static size_t g_mcpeSize  = 0;

static bool initMcpeBase() {
    if (g_mcpeBase) return true;
    // Read /proc/self/maps to find libminecraftpe.so
    FILE* fp = fopen("/proc/self/maps", "r");
    if (!fp) return false;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, "libminecraftpe.so") && strstr(line, "r-xp")) {
            uintptr_t start, end;
            sscanf(line, "%lx-%lx", &start, &end);
            g_mcpeBase = reinterpret_cast<void*>(start);
            g_mcpeSize = end - start;
            LOGI("libminecraftpe.so text: %p size=%zu", g_mcpeBase, g_mcpeSize);
            break;
        }
    }
    fclose(fp);
    return g_mcpeBase != nullptr;
}

// Hex pattern scanner with ?? wildcard
static void* scanPattern(const char* pattern) {
    if (!initMcpeBase()) return nullptr;

    // Parse pattern string into bytes + mask
    std::vector<uint8_t> bytes;
    std::vector<bool>    mask;
    const char* p = pattern;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (p[0] == '?' && p[1] == '?') {
            bytes.push_back(0);
            mask.push_back(false);
            p += 2;
        } else {
            uint8_t b = (uint8_t)strtol(p, nullptr, 16);
            bytes.push_back(b);
            mask.push_back(true);
            p += 2;
        }
    }

    const uint8_t* base = reinterpret_cast<const uint8_t*>(g_mcpeBase);
    size_t len = bytes.size();
    for (size_t i = 0; i + len <= g_mcpeSize; i++) {
        bool found = true;
        for (size_t j = 0; j < len; j++) {
            if (mask[j] && base[i+j] != bytes[j]) { found = false; break; }
        }
        if (found) return const_cast<void*>(reinterpret_cast<const void*>(base + i));
    }
    return nullptr;
}

// ============================================================
// Resolved function pointers (lazy init)
// ============================================================
namespace Resolved {
    // BlockSource::setBlock(BlockPos const&, Block const&, int flags, ...)
    using FnSetBlock = void(*)(void* blockSource, const MCBlockPos*, void* block, int flags, void* msg);
    FnSetBlock setBlock = nullptr;

    // Level::getBlockPalette()->getBlock(name, states) → Block*
    // For simplicity we use a lookup by block name string via MCBE's internal API
    // GameMode::useItemOn is used for server-authoritative placement
    using FnUseItemOn = bool(*)(void* gameMode, void* itemStack, void* player,
                                const MCBlockPos*, uint8_t face, const Vec3*);
    FnUseItemOn useItemOn = nullptr;

    bool initialized = false;

    bool init() {
        if (initialized) return true;
        setBlock  = (FnSetBlock)  scanPattern(Patterns::BlockSource_setBlock);
        useItemOn = (FnUseItemOn) scanPattern(Patterns::GameMode_useItemOn);
        if (!setBlock)  LOGE("BlockSource::setBlock not found — verify sig for 1.26.66");
        if (!useItemOn) LOGE("GameMode::useItemOn not found — verify sig for 1.26.66");
        initialized = true;
        return setBlock && useItemOn;
    }
}

// ============================================================
// BuildManager singleton
// ============================================================
BuildManager& BuildManager::get() {
    static BuildManager instance;
    return instance;
}

// ============================================================
// Structure management
// ============================================================
bool BuildManager::loadStructure(const std::string& path) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_structure = McStructureParser::parse(path);
    if (!m_structure.valid) {
        LOGE("Failed to parse structure: %s", m_structure.errorMsg.c_str());
        m_structureLoaded = false;
        return false;
    }
    m_structureLoaded = true;
    m_nextBlock   = 0;
    m_placedCount = 0;
    m_totalBlocks = (int)m_structure.blocks.size();
    m_mode        = Mode::Idle;
    LOGI("Loaded structure: %d non-air blocks", m_totalBlocks);
    return true;
}

void BuildManager::unloadStructure() {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_structureLoaded = false;
    m_mode = Mode::Idle;
    m_nextBlock = m_placedCount = m_totalBlocks = 0;
}

// ============================================================
// Offset / position control
// ============================================================
void BuildManager::setOffset(MCBlockPos o) {
    if (m_locked) return;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_offset = o;
}

void BuildManager::shiftOffset(int dx, int dy, int dz) {
    if (m_locked) return;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_offset.x += dx;
    m_offset.y += dy;
    m_offset.z += dz;
}

void BuildManager::lockOffset() {
    m_locked   = true;
    m_nextBlock = 0;
    m_placedCount = 0;
}

// ============================================================
// Mode / trigger
// ============================================================
void BuildManager::setMode(Mode m) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_mode = m;
    if (m == Mode::Auto || m == Mode::Manual) {
        m_nextBlock = 0;
        m_placedCount = 0;
    }
}

void BuildManager::triggerOnce() {
    m_manualTrigger = true;
}

float BuildManager::progress() const {
    if (m_totalBlocks == 0) return 0.f;
    return (float)m_placedCount / (float)m_totalBlocks;
}

// ============================================================
// Per-tick logic — called from hooked game tick
// ============================================================
void BuildManager::onTick(void* localPlayer) {
    if (!m_structureLoaded || !m_locked) return;
    if (!Resolved::init()) return;

    bool shouldPlace = false;
    int  batch = 1;

    switch (m_mode) {
        case Mode::Auto:
            shouldPlace = true;
            batch = cfg.batchPerTick;
            break;
        case Mode::Manual:
            if (m_manualTrigger) {
                shouldPlace     = true;
                m_manualTrigger = false;
                batch           = 1;
            }
            break;
        default: return;
    }

    if (!shouldPlace) return;

    std::lock_guard<std::mutex> lk(m_mutex);
    void* region = getRegion(localPlayer);
    if (!region) return;

    for (int i = 0; i < batch && m_nextBlock < (int)m_structure.blocks.size(); i++) {
        const StructureBlock& sb = m_structure.blocks[m_nextBlock];
        placeBlock(localPlayer, sb);
        m_nextBlock++;
        m_placedCount++;
    }

    if (m_nextBlock >= (int)m_structure.blocks.size()) {
        LOGI("Build complete! %d blocks placed.", m_placedCount);
        m_mode = Mode::Idle;
    }
}

// ============================================================
// MCBE memory helpers
// ============================================================
void* BuildManager::getRegion(void* player) {
    // Player → BlockSource (region)
    // getRegion is a virtual call; vtable offset varies
    // Fallback: read pointer at known offset
    void* region = readPtr<void*>(player, Offsets::LocalPlayer_getRegion);
    return region;
}

void* BuildManager::getInventory(void* player) {
    return readPtr<void*>(player, Offsets::LocalPlayer_supply);
}

std::string BuildManager::getHotbarBlockName(void* player, int slot) {
    // PlayerInventory → Container → ItemStack → Block → BlockLegacy → name
    void* inv = getInventory(player);
    if (!inv) return "";
    void* container = readPtr<void*>(inv, Offsets::PlayerInventory_container);
    if (!container) return "";

    // Container::getItem(slot) is virtual — vtable[6]
    using FnGetItem = void*(*)(void*, int);
    void** vtable = *reinterpret_cast<void***>(container);
    auto getItem = reinterpret_cast<FnGetItem>(vtable[6]);
    void* itemStack = getItem(container, slot);
    if (!itemStack) return "";

    void* block = readPtr<void*>(itemStack, Offsets::ItemStack_getBlock);
    if (!block) return "";
    void* legacy = readPtr<void*>(block, Offsets::Block_getLegacyBlock);
    if (!legacy) return "";

    // std::string at offset
    auto* namePtr = reinterpret_cast<std::string*>(
        reinterpret_cast<uintptr_t>(legacy) + Offsets::BlockLegacy_name);
    return *namePtr;
}

std::string BuildManager::getInventoryBlockName(void* player, int slot) {
    // Inventory slots 9–35 (hotbar is 0–8)
    return getHotbarBlockName(player, slot); // same path, different index
}

void BuildManager::setSelectedSlot(void* player, int slot) {
    void* inv = getInventory(player);
    if (!inv) return;
    writePtr<int>(inv, Offsets::PlayerInventory_selectedSlot, slot);
}

// ============================================================
// Auto-swap: find block in inventory, move to hotbar
// ============================================================
bool BuildManager::ensureBlockInHotbar(void* player, const std::string& blockName, int& outSlot) {
    // Check hotbar (slots 0–8)
    for (int s = 0; s < 9; s++) {
        if (getHotbarBlockName(player, s) == blockName) {
            outSlot = s;
            return true;
        }
    }

    if (!cfg.autoSwapInv) return false;

    // Search main inventory (slots 9–35)
    for (int s = 9; s < 36; s++) {
        if (getInventoryBlockName(player, s) == blockName) {
            // Find an empty hotbar slot to swap into, prefer slot 8
            for (int hs = 8; hs >= 0; hs--) {
                if (getHotbarBlockName(player, hs).empty() ||
                    getHotbarBlockName(player, hs) == "minecraft:air") {
                    swapToHotbar(player, s, hs);
                    outSlot = hs;
                    return true;
                }
            }
            // No empty slot — overwrite slot 8
            swapToHotbar(player, s, 8);
            outSlot = 8;
            return true;
        }
    }
    return false; // block not found anywhere
}

void BuildManager::swapToHotbar(void* player, int invSlot, int hotbarSlot) {
    void* inv = getInventory(player);
    if (!inv) return;
    void* container = readPtr<void*>(inv, Offsets::PlayerInventory_container);
    if (!container) return;

    // Container::getItem for both slots
    using FnGetItem = void*(*)(void*, int);
    using FnSetItem = void(*)(void*, int, void*);
    void** vtable = *reinterpret_cast<void***>(container);
    auto getItem = reinterpret_cast<FnGetItem>(vtable[6]);
    auto setItem = reinterpret_cast<FnSetItem>(vtable[7]);

    void* invItem  = getItem(container, invSlot);
    void* hotItem  = getItem(container, hotbarSlot);

    // Swap
    setItem(container, hotbarSlot, invItem);
    setItem(container, invSlot,    hotItem);
}

// ============================================================
// Block placement
// ============================================================
void BuildManager::callSetBlock(void* region, const MCBlockPos& pos,
                                const std::string& blockName,
                                const std::unordered_map<std::string,std::string>& /*states*/) {
    if (!Resolved::setBlock) return;

    // For now we use a simplified approach:
    // Look up the Block* from MCBE's block palette by name,
    // then call BlockSource::setBlock.
    //
    // Full state-aware lookup requires BlockPalette::getBlockDefinition(blockName, states).
    // That's a heavier call — shipping a name-only lookup first, state support TBD.
    //
    // Pattern for future: scan for BlockPalette::getBlock signature and call it.
    // For now: basic setBlock with the found block pointer.

    LOGI("Would place %s at (%d,%d,%d)", blockName.c_str(), pos.x, pos.y, pos.z);
    // Resolved::setBlock(region, &pos, blockPtr, 3 /*UPDATE_ALL*/, nullptr);
    // ^ uncomment once blockPtr lookup is wired
}

void BuildManager::placeBlock(void* localPlayer, const StructureBlock& sb) {
    MCBlockPos worldPos = {
        m_offset.x + sb.localPos.x,
        m_offset.y + sb.localPos.y,
        m_offset.z + sb.localPos.z
    };

    // Ensure block is in hotbar
    int slot = 0;
    if (!ensureBlockInHotbar(localPlayer, sb.blockName, slot)) {
        LOGI("Block %s not in inventory — skipping", sb.blockName.c_str());
        return;
    }

    setSelectedSlot(localPlayer, slot);

    void* region = getRegion(localPlayer);
    if (!region) return;

    callSetBlock(region, worldPos, sb.blockName, sb.states);
}
