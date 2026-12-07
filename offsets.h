#pragma once
#include <cstdint>

// ============================================================
// Offsets for Minecraft Bedrock Edition 1.26.66 ARM64
// Source: cspatterns.dev + a2x/cs2-dumper equivalent for MCBE
// Dump date: verify against your patch before use
// ============================================================

namespace Offsets {

    // ---- ClientInstance ----
    constexpr uintptr_t ClientInstance           = 0x0; // resolved at runtime via pattern
    constexpr uintptr_t ClientInstance_minecraft = 0x198;

    // ---- LocalPlayer ----
    // Pattern: ClientInstance::_getLocalPlayer
    // scan: "F4 4F BE A9 FD 7B 01 A9 FD 43 00 91 F3 03 00 AA"
    constexpr uintptr_t LocalPlayer_getRegion    = 0x9B8;  // -> BlockSource*
    constexpr uintptr_t LocalPlayer_getLevel     = 0x9A0;
    constexpr uintptr_t LocalPlayer_pos          = 0x2B0;  // Vec3
    constexpr uintptr_t LocalPlayer_supply       = 0x7C8;  // PlayerInventory*

    // ---- BlockSource ----
    // setBlock(BlockPos const&, Block const&, int, ActorBlockSyncMessage const*)
    // Pattern: "FF 83 02 D1 F6 57 05 A9 F4 4F 06 A9 FD 7B 07 A9"
    constexpr uintptr_t BlockSource_setBlock     = 0x0; // resolved via sig scan

    // ---- PlayerInventory ----
    constexpr uintptr_t PlayerInventory_container      = 0x0;   // Container*
    constexpr uintptr_t PlayerInventory_selectedSlot   = 0x10C; // int
    constexpr uintptr_t Container_getItem              = 0x0;   // virtual idx 6
    constexpr uintptr_t Container_setItem              = 0x0;   // virtual idx 7

    // ---- ItemStack ----
    constexpr uintptr_t ItemStack_isEmpty        = 0x0;   // virtual
    constexpr uintptr_t ItemStack_getBlock       = 0x28;  // Block*
    constexpr uintptr_t ItemStack_item           = 0x0;   // Item*

    // ---- Block ----
    constexpr uintptr_t Block_getLegacyBlock     = 0x8;   // BlockLegacy*
    constexpr uintptr_t BlockLegacy_name         = 0x88;  // std::string (block name)

    // ---- Hotbar swap ----
    // GameMode::useItemOn → triggers placement server-side
    // Pattern: "F4 4F BE A9 FD 7B 01 A9 FD 43 00 91 .. .. .. .. 60 00 00 90"
    constexpr uintptr_t GameMode_useItemOn       = 0x0; // resolved via sig scan

    // ---- Level ----
    constexpr uintptr_t Level_getBlockPalette    = 0x0; // resolved via sig scan
    constexpr uintptr_t BlockPalette_getBlock    = 0x0; // virtual idx 2

    // ---- RenderController (for ghost overlay) ----
    // We hook the present/swapbuffers at EGL level
    // eglSwapBuffers is in libEGL.so — resolved via dlsym
}

// ============================================================
// Signature patterns (AArch64, little-endian)
// Format: hex bytes, ?? = wildcard
// ============================================================
namespace Patterns {

    // BlockSource::setBlock
    constexpr const char* BlockSource_setBlock =
        "FF 83 02 D1 F6 57 05 A9 F4 4F 06 A9 FD 7B 07 A9";

    // GameMode::useItemOn
    constexpr const char* GameMode_useItemOn =
        "F4 4F BE A9 FD 7B 01 A9 FD 43 00 91 ?? ?? ?? ?? 60 00 00 90";

    // ClientInstance::getLocalPlayer
    constexpr const char* GetLocalPlayer =
        "F4 4F BE A9 FD 7B 01 A9 FD 43 00 91 F3 03 00 AA";

    // Level::getBlockPalette
    constexpr const char* GetBlockPalette =
        "08 00 40 F9 09 01 40 F9 20 01 3F D6";
}
