#include "McStructureParser.h"
#include <fstream>
#include <cstring>
#include <android/log.h>

#define LOG_TAG "CasaBuilder"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ============================================================
// NBTValue helpers
// ============================================================

const McStructureParser::NBTValue*
McStructureParser::NBTValue::get(const std::string& key) const {
    if (type != TAG_Compound) return nullptr;
    auto it = compound.find(key);
    return it != compound.end() ? &it->second : nullptr;
}

// ============================================================
// Primitives
// ============================================================

uint8_t McStructureParser::readByte(NBTContext& ctx) {
    if (ctx.pos >= ctx.size) return 0;
    return ctx.data[ctx.pos++];
}

int16_t McStructureParser::readShort(NBTContext& ctx) {
    if (ctx.pos + 2 > ctx.size) return 0;
    int16_t v;
    memcpy(&v, ctx.data + ctx.pos, 2);
    ctx.pos += 2;
    return v; // already little-endian on ARM
}

int32_t McStructureParser::readInt(NBTContext& ctx) {
    if (ctx.pos + 4 > ctx.size) return 0;
    int32_t v;
    memcpy(&v, ctx.data + ctx.pos, 4);
    ctx.pos += 4;
    return v;
}

int64_t McStructureParser::readLong(NBTContext& ctx) {
    if (ctx.pos + 8 > ctx.size) return 0;
    int64_t v;
    memcpy(&v, ctx.data + ctx.pos, 8);
    ctx.pos += 8;
    return v;
}

float McStructureParser::readFloat(NBTContext& ctx) {
    if (ctx.pos + 4 > ctx.size) return 0.f;
    float v;
    memcpy(&v, ctx.data + ctx.pos, 4);
    ctx.pos += 4;
    return v;
}

double McStructureParser::readDouble(NBTContext& ctx) {
    if (ctx.pos + 8 > ctx.size) return 0.0;
    double v;
    memcpy(&v, ctx.data + ctx.pos, 8);
    ctx.pos += 8;
    return v;
}

std::string McStructureParser::readString(NBTContext& ctx) {
    // LE-NBT strings: uint16 length, then UTF-8 bytes
    if (ctx.pos + 2 > ctx.size) return "";
    uint16_t len;
    memcpy(&len, ctx.data + ctx.pos, 2);
    ctx.pos += 2;
    if (ctx.pos + len > ctx.size) return "";
    std::string s(reinterpret_cast<const char*>(ctx.data + ctx.pos), len);
    ctx.pos += len;
    return s;
}

// ============================================================
// Skip a tag without storing it (used for depth > limit)
// ============================================================

void McStructureParser::skipTag(NBTContext& ctx, uint8_t tagType) {
    switch (tagType) {
        case TAG_Byte:      ctx.pos += 1; break;
        case TAG_Short:     ctx.pos += 2; break;
        case TAG_Int:       ctx.pos += 4; break;
        case TAG_Long:      ctx.pos += 8; break;
        case TAG_Float:     ctx.pos += 4; break;
        case TAG_Double:    ctx.pos += 8; break;
        case TAG_String: {
            uint16_t len; memcpy(&len, ctx.data + ctx.pos, 2); ctx.pos += 2 + len; break;
        }
        case TAG_ByteArray: {
            int32_t len = readInt(ctx); ctx.pos += len; break;
        }
        case TAG_IntArray: {
            int32_t len = readInt(ctx); ctx.pos += len * 4; break;
        }
        case TAG_LongArray: {
            int32_t len = readInt(ctx); ctx.pos += len * 8; break;
        }
        case TAG_List: {
            uint8_t itemType = readByte(ctx);
            int32_t count    = readInt(ctx);
            for (int i = 0; i < count; i++) skipTag(ctx, itemType);
            break;
        }
        case TAG_Compound: {
            while (true) {
                uint8_t ct = readByte(ctx);
                if (ct == TAG_End) break;
                readString(ctx); // name
                skipTag(ctx, ct);
            }
            break;
        }
        default: break;
    }
}

// ============================================================
// Full tag reader
// ============================================================

McStructureParser::NBTValue
McStructureParser::readTag(NBTContext& ctx, uint8_t tagType) {
    NBTValue v;
    v.type = tagType;

    switch (tagType) {
        case TAG_Byte:      v.byteVal   = (int8_t)readByte(ctx);   break;
        case TAG_Short:     v.shortVal  = readShort(ctx);            break;
        case TAG_Int:       v.intVal    = readInt(ctx);              break;
        case TAG_Long:      v.longVal   = readLong(ctx);             break;
        case TAG_Float:     v.floatVal  = readFloat(ctx);            break;
        case TAG_Double:    v.doubleVal = readDouble(ctx);           break;
        case TAG_String:    v.strVal    = readString(ctx);           break;
        case TAG_ByteArray: {
            int32_t len = readInt(ctx);
            v.byteArray.resize(len);
            memcpy(v.byteArray.data(), ctx.data + ctx.pos, len);
            ctx.pos += len;
            break;
        }
        case TAG_IntArray: {
            int32_t len = readInt(ctx);
            v.intArray.resize(len);
            memcpy(v.intArray.data(), ctx.data + ctx.pos, len * 4);
            ctx.pos += len * 4;
            break;
        }
        case TAG_LongArray: {
            int32_t len = readInt(ctx);
            v.longArray.resize(len);
            memcpy(v.longArray.data(), ctx.data + ctx.pos, len * 8);
            ctx.pos += len * 8;
            break;
        }
        case TAG_List: {
            v = readList(ctx);
            break;
        }
        case TAG_Compound: {
            v = readCompound(ctx);
            break;
        }
        default: break;
    }
    return v;
}

McStructureParser::NBTValue McStructureParser::readList(NBTContext& ctx) {
    NBTValue v;
    v.type = TAG_List;
    uint8_t itemType = readByte(ctx);
    int32_t count    = readInt(ctx);
    v.list.reserve(count);
    for (int i = 0; i < count; i++) {
        v.list.push_back(readTag(ctx, itemType));
    }
    return v;
}

McStructureParser::NBTValue McStructureParser::readCompound(NBTContext& ctx) {
    NBTValue v;
    v.type = TAG_Compound;
    while (true) {
        uint8_t ct = readByte(ctx);
        if (ct == TAG_End) break;
        std::string name = readString(ctx);
        v.compound[name] = readTag(ctx, ct);
    }
    return v;
}

// ============================================================
// Extract structure data from parsed NBT
// ============================================================

bool McStructureParser::extractStructure(const NBTValue& root, StructureData& out) {
    // size[]
    const NBTValue* sizeNode = root.get("size");
    if (!sizeNode || sizeNode->type != TAG_List || sizeNode->list.size() < 3) {
        out.errorMsg = "Missing or malformed 'size' tag";
        return false;
    }
    out.sizeX = sizeNode->list[0].intVal;
    out.sizeY = sizeNode->list[1].intVal;
    out.sizeZ = sizeNode->list[2].intVal;
    LOGI("Structure size: %d x %d x %d", out.sizeX, out.sizeY, out.sizeZ);

    // structure compound
    const NBTValue* structNode = root.get("structure");
    if (!structNode || structNode->type != TAG_Compound) {
        out.errorMsg = "Missing 'structure' compound";
        return false;
    }

    // block_indices: list of 2 lists (layer 0 = blocks, layer 1 = waterlogged)
    const NBTValue* biNode = structNode->get("block_indices");
    if (!biNode || biNode->type != TAG_List || biNode->list.size() < 1) {
        out.errorMsg = "Missing 'block_indices'";
        return false;
    }
    const NBTValue& layer0 = biNode->list[0]; // primary block layer
    if (layer0.type != TAG_List) {
        out.errorMsg = "Layer 0 is not a list";
        return false;
    }

    // palette.default.block_palette
    const NBTValue* paletteNode = structNode->get("palette");
    if (!paletteNode || paletteNode->type != TAG_Compound) {
        out.errorMsg = "Missing 'palette'";
        return false;
    }
    const NBTValue* defaultPalette = paletteNode->get("default");
    if (!defaultPalette || defaultPalette->type != TAG_Compound) {
        out.errorMsg = "Missing 'palette.default'";
        return false;
    }
    const NBTValue* blockPaletteNode = defaultPalette->get("block_palette");
    if (!blockPaletteNode || blockPaletteNode->type != TAG_List) {
        out.errorMsg = "Missing 'block_palette'";
        return false;
    }

    // Build palette lookup: index -> StructureBlock template
    std::vector<std::string> paletteNames;
    std::vector<std::unordered_map<std::string, std::string>> paletteStates;

    for (const auto& entry : blockPaletteNode->list) {
        const NBTValue* nameNode = entry.get("name");
        std::string blockName = nameNode ? nameNode->strVal : "minecraft:air";
        paletteNames.push_back(blockName);

        std::unordered_map<std::string, std::string> states;
        const NBTValue* statesNode = entry.get("states");
        if (statesNode && statesNode->type == TAG_Compound) {
            for (const auto& [k, sv] : statesNode->compound) {
                // Convert NBT value to string regardless of type
                switch (sv.type) {
                    case TAG_Byte:   states[k] = std::to_string(sv.byteVal);  break;
                    case TAG_Int:    states[k] = std::to_string(sv.intVal);   break;
                    case TAG_String: states[k] = sv.strVal;                   break;
                    default:         states[k] = "?";                         break;
                }
            }
        }
        paletteStates.push_back(std::move(states));
    }

    LOGI("Palette size: %zu", paletteNames.size());

    // Map flat block_indices → 3D positions
    // Bedrock stores in YZX order
    int total = (int)layer0.list.size();
    out.blocks.reserve(total / 2); // rough estimate, most are air

    for (int i = 0; i < total; i++) {
        int paletteIdx = layer0.list[i].intVal;
        if (paletteIdx < 0 || paletteIdx >= (int)paletteNames.size()) continue;

        const std::string& name = paletteNames[paletteIdx];
        if (name == "minecraft:air" || name == "minecraft:structure_void") continue;

        // YZX order
        int y = i / (out.sizeZ * out.sizeX);
        int rem = i % (out.sizeZ * out.sizeX);
        int z = rem / out.sizeX;
        int x = rem % out.sizeX;

        StructureBlock sb;
        sb.localPos  = {x, y, z};
        sb.blockName = name;
        sb.states    = paletteStates[paletteIdx];
        out.blocks.push_back(std::move(sb));
    }

    LOGI("Non-air blocks: %zu", out.blocks.size());
    return true;
}

// ============================================================
// Public entry point
// ============================================================

StructureData McStructureParser::parse(const std::string& filePath) {
    StructureData out;
    out.sourcePath = filePath;

    std::ifstream file(filePath, std::ios::binary | std::ios::ate);
    if (!file) {
        out.errorMsg = "Cannot open file: " + filePath;
        LOGE("%s", out.errorMsg.c_str());
        return out;
    }

    size_t fileSize = (size_t)file.tellg();
    file.seekg(0);
    std::vector<uint8_t> buf(fileSize);
    file.read(reinterpret_cast<char*>(buf.data()), fileSize);
    file.close();

    NBTContext ctx{buf.data(), fileSize, 0};

    // Root compound: tag type byte, name (empty), then compound body
    uint8_t rootType = readByte(ctx);
    if (rootType != TAG_Compound) {
        out.errorMsg = "Root is not a compound tag";
        LOGE("%s", out.errorMsg.c_str());
        return out;
    }
    readString(ctx); // root name (empty string in mcstructure)

    NBTValue root = readCompound(ctx);

    if (!extractStructure(root, out)) {
        LOGE("extractStructure failed: %s", out.errorMsg.c_str());
        return out;
    }

    out.valid = true;
    return out;
}
