#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

// ============================================================
// McStructureParser
// Reads .mcstructure (little-endian NBT) files and exposes
// per-block data ready for BuildManager to consume.
// ============================================================

struct BlockPos {
    int x, y, z;
    bool operator==(const BlockPos& o) const {
        return x == o.x && y == o.y && z == o.z;
    }
};

struct BlockPosHash {
    size_t operator()(const BlockPos& p) const {
        return std::hash<int>()(p.x) ^ (std::hash<int>()(p.y) << 16) ^ (std::hash<int>()(p.z) << 32);
    }
};

struct StructureBlock {
    BlockPos    localPos;   // position relative to structure origin (0,0,0)
    std::string blockName;  // e.g. "minecraft:spruce_planks"
    // State properties stored as key=value strings
    // e.g. {"pillar_axis":"y", "upside_down_bit":"0"}
    std::unordered_map<std::string, std::string> states;
};

struct StructureData {
    int sizeX = 0, sizeY = 0, sizeZ = 0;
    std::vector<StructureBlock> blocks; // non-air blocks only
    std::string sourcePath;
    bool valid = false;
    std::string errorMsg;
};

class McStructureParser {
public:
    // Parse a .mcstructure file from disk.
    // Returns populated StructureData; check .valid before use.
    static StructureData parse(const std::string& filePath);

private:
    // ---- NBT primitives ----
    struct NBTContext {
        const uint8_t* data;
        size_t         size;
        size_t         pos;
    };

    static uint8_t  readByte(NBTContext& ctx);
    static int16_t  readShort(NBTContext& ctx);
    static int32_t  readInt(NBTContext& ctx);
    static int64_t  readLong(NBTContext& ctx);
    static float    readFloat(NBTContext& ctx);
    static double   readDouble(NBTContext& ctx);
    static std::string readString(NBTContext& ctx); // length-prefixed UTF-8

    // ---- NBT tag readers ----
    // Returns false if unknown or malformed.
    struct NBTValue;
    static NBTValue readTag(NBTContext& ctx, uint8_t tagType);
    static NBTValue readCompound(NBTContext& ctx);
    static NBTValue readList(NBTContext& ctx);
    static void     skipTag(NBTContext& ctx, uint8_t tagType);

    // ---- Structure extraction ----
    static bool extractStructure(const NBTValue& root, StructureData& out);

    // NBT tag type constants (Bedrock LE-NBT)
    enum TagType : uint8_t {
        TAG_End       = 0,
        TAG_Byte      = 1,
        TAG_Short     = 2,
        TAG_Int       = 3,
        TAG_Long      = 4,
        TAG_Float     = 5,
        TAG_Double    = 6,
        TAG_ByteArray = 7,
        TAG_String    = 8,
        TAG_List      = 9,
        TAG_Compound  = 10,
        TAG_IntArray  = 11,
        TAG_LongArray = 12,
    };

    // Minimal variant-like NBT value
    struct NBTValue {
        uint8_t type = TAG_End;

        int8_t  byteVal  = 0;
        int16_t shortVal = 0;
        int32_t intVal   = 0;
        int64_t longVal  = 0;
        float   floatVal = 0.f;
        double  doubleVal= 0.0;
        std::string strVal;
        std::vector<int8_t>  byteArray;
        std::vector<int32_t> intArray;
        std::vector<int64_t> longArray;
        std::vector<NBTValue> list;
        std::unordered_map<std::string, NBTValue> compound;

        // helpers
        const NBTValue* get(const std::string& key) const;
        int32_t         asInt()    const { return intVal; }
        const std::string& asStr() const { return strVal; }
    };
};
