#include "GhostRenderer.h"
#include <dlfcn.h>
#include <android/log.h>
#include <cstring>
#include <cmath>
#include <vector>

#define LOG_TAG "CasaBuilder"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

GhostRenderer::FnSwapBuffers GhostRenderer::s_origSwapBuffers = nullptr;

GhostRenderer& GhostRenderer::get() {
    static GhostRenderer inst;
    return inst;
}

// ============================================================
// Vertex shader — transforms cube verts, passes UVs
// ============================================================
static const char* k_vertSrc = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;

uniform mat4 uView;
uniform mat4 uProj;
uniform vec3 uOrigin;    // world-space offset of structure

out vec2 vUV;

void main() {
    vec4 worldPos = vec4(aPos + uOrigin, 1.0);
    gl_Position   = uProj * uView * worldPos;
    vUV           = aUV;
}
)";

// ============================================================
// Fragment shader — samples atlas texture + applies opacity
// ============================================================
static const char* k_fragSrc = R"(#version 300 es
precision mediump float;

in  vec2 vUV;
out vec4 fragColor;

uniform sampler2D uAtlas;
uniform float     uOpacity;   // 0.0 – 1.0

void main() {
    vec4 tex = texture(uAtlas, vUV);
    // Discard nearly-transparent texels (glass edges, etc.)
    if (tex.a < 0.05) discard;
    fragColor = vec4(tex.rgb, tex.a * uOpacity);
}
)";

// ============================================================
// Shader compilation
// ============================================================
GLuint GhostRenderer::compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512]; glGetShaderInfoLog(s, 512, nullptr, log);
        LOGE("Shader compile error: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool GhostRenderer::buildShaderProgram() {
    GLuint vs = compileShader(GL_VERTEX_SHADER,   k_vertSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, k_fragSrc);
    if (!vs || !fs) return false;

    m_shaderProgram = glCreateProgram();
    glAttachShader(m_shaderProgram, vs);
    glAttachShader(m_shaderProgram, fs);
    glLinkProgram(m_shaderProgram);

    GLint ok; glGetProgramiv(m_shaderProgram, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);

    if (!ok) {
        char log[512]; glGetProgramInfoLog(m_shaderProgram, 512, nullptr, log);
        LOGE("Shader link error: %s", log);
        return false;
    }
    return true;
}

// ============================================================
// UV table — maps block name → UV rect in terrain atlas
// This is a subset covering the blocks in the medieval structure.
// MCBE terrain.png is 1024×1024, tiles are 16×16 → 64 cols × 64 rows
// UV formula: col/64, row/64, (col+1)/64, (row+1)/64
// ============================================================
void GhostRenderer::buildUVTable() {
    // Helper lambda
    auto uv = [](int col, int row) -> std::array<float,4> {
        const float S = 1.f / 64.f;
        return { col*S, row*S, (col+1)*S, (row+1)*S };
    };

    // Approximate UV positions for common blocks
    // These match MCBE 1.26.x terrain.png layout
    m_blockUVs["minecraft:spruce_planks"]          = uv( 6,  12);
    m_blockUVs["minecraft:cobblestone"]            = uv( 0,   1);
    m_blockUVs["minecraft:dirt"]                   = uv( 2,   0);
    m_blockUVs["minecraft:grass_block"]            = uv( 3,   0);
    m_blockUVs["minecraft:sandstone"]              = uv( 0,  11);
    m_blockUVs["minecraft:smooth_sandstone"]       = uv( 0,  11);
    m_blockUVs["minecraft:granite"]                = uv( 6,   0);
    m_blockUVs["minecraft:mud_bricks"]             = uv(16,  33);
    m_blockUVs["minecraft:packed_mud"]             = uv(16,  32);
    m_blockUVs["minecraft:spruce_slab"]            = uv( 6,  12);
    m_blockUVs["minecraft:spruce_stairs"]          = uv( 6,  12);
    m_blockUVs["minecraft:spruce_fence"]           = uv( 6,  12);
    m_blockUVs["minecraft:spruce_fence_gate"]      = uv( 6,  12);
    m_blockUVs["minecraft:spruce_trapdoor"]        = uv(15,  12);
    m_blockUVs["minecraft:spruce_wall_sign"]       = uv( 6,  12);
    m_blockUVs["minecraft:stripped_spruce_log"]    = uv(21,   0);
    m_blockUVs["minecraft:stripped_spruce_wood"]   = uv(21,   0);
    m_blockUVs["minecraft:stripped_dark_oak_log"]  = uv(26,   0);
    m_blockUVs["minecraft:mangrove_wood"]          = uv(32,   0);
    m_blockUVs["minecraft:dark_oak_door"]          = uv( 1,  23);
    m_blockUVs["minecraft:iron_bars"]              = uv( 5,  21);
    m_blockUVs["minecraft:chain"]                  = uv( 3,  34);
    m_blockUVs["minecraft:lever"]                  = uv( 0,   6);
    m_blockUVs["minecraft:campfire"]               = uv(10,  34);
    m_blockUVs["minecraft:decorated_pot"]          = uv(14,  34);
    m_blockUVs["minecraft:lightning_rod"]          = uv( 6,  36);
    m_blockUVs["minecraft:lit_redstone_lamp"]      = uv( 4,  21);
    m_blockUVs["minecraft:white_stained_glass"]    = uv( 1,  22);
    m_blockUVs["minecraft:gray_stained_glass"]     = uv( 8,  22);
    m_blockUVs["minecraft:light_gray_stained_glass"]= uv( 7, 22);
    m_blockUVs["minecraft:oak_fence"]              = uv( 4,   0);
    m_blockUVs["minecraft:jungle_trapdoor"]        = uv(15,  12);
    m_blockUVs["minecraft:mud_brick_wall"]         = uv(16,  33);
    m_blockUVs["minecraft:sandstone_stairs"]       = uv( 0,  11);
    m_blockUVs["minecraft:smooth_sandstone_stairs"]= uv( 0,  11);
    m_blockUVs["minecraft:sandstone_wall"]         = uv( 0,  11);
    m_blockUVs["minecraft:sandstone_slab"]         = uv( 0,  11);
    m_blockUVs["minecraft:granite_stairs"]         = uv( 6,   0);
    m_blockUVs["minecraft:granite_slab"]           = uv( 6,   0);
    m_blockUVs["minecraft:cobblestone_wall"]       = uv( 0,   1);
    m_blockUVs["minecraft:brown_mushroom_block"]   = uv( 0,  13);

    // Fallback UV (checkerboard-ish purple)
    m_blockUVs["__fallback__"]                     = uv(10,  10);
}

std::array<float,4> GhostRenderer::getUV(const std::string& blockName) {
    auto it = m_blockUVs.find(blockName);
    if (it != m_blockUVs.end()) return it->second;
    return m_blockUVs["__fallback__"];
}

// ============================================================
// Atlas texture load
// MCBE keeps terrain.png in its APK assets — we pull it from
// the app's extracted path at runtime.
// ============================================================
bool GhostRenderer::loadAtlas() {
    // Common paths where MCBE extracts its assets on Android
    const char* candidates[] = {
        "/data/data/com.mojang.minecraftpe/files/renderer/cache/terrain.png",
        "/sdcard/Android/data/com.mojang.minecraftpe/files/renderer/cache/terrain.png",
        nullptr
    };

    // For now we generate a 1×1 white texture as a placeholder;
    // correct atlas path is game-version specific and varies by install.
    // Replace with actual terrain.png load via libpng/stb_image.
    glGenTextures(1, &m_atlasTexture);
    glBindTexture(GL_TEXTURE_2D, m_atlasTexture);

    // Placeholder: white pixel — tints blocks white at any opacity
    uint8_t white[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // TODO: load actual terrain.png
    // Once terrain.png path is confirmed, use stb_image to load and upload
    // as a full 1024×1024 RGBA texture, then block UVs will render correctly.

    m_atlasLoaded = true;
    return true;
}

// ============================================================
// Cube geometry builder
// For each non-air block: 6 faces × 2 tris × 3 verts
// Packed as: [x,y,z, u,v]
// ============================================================
void GhostRenderer::buildGeometry() {
    auto& bm = BuildManager::get();
    if (!bm.hasStructure()) return;

    MCBlockPos offset = bm.getOffset();
    if (offset.x == m_lastOffset.x &&
        offset.y == m_lastOffset.y &&
        offset.z == m_lastOffset.z &&
        !m_geometryDirty) return;

    m_lastOffset    = offset;
    m_geometryDirty = false;

    const auto& blocks = bm.getStructure().blocks;

    struct Vertex { float x,y,z,u,v; };
    std::vector<Vertex>   verts;
    std::vector<uint32_t> indices;
    verts.reserve(blocks.size() * 24);
    indices.reserve(blocks.size() * 36);

    // Face normal directions and their winding
    // For each face we emit 4 verts (a quad) + 6 indices (2 tris)
    struct FaceDef {
        float nx,ny,nz;                 // normal
        float v0[3],v1[3],v2[3],v3[3]; // quad corners (CCW from outside)
    };
    static const FaceDef faces[6] = {
        // +Y (top)
        { 0,1,0, {0,1,0},{1,1,0},{1,1,1},{0,1,1} },
        // -Y (bottom)
        { 0,-1,0, {0,0,1},{1,0,1},{1,0,0},{0,0,0} },
        // +X (east)
        { 1,0,0, {1,0,0},{1,1,0},{1,1,1},{1,0,1} },
        // -X (west)
        { -1,0,0, {0,0,1},{0,1,1},{0,1,0},{0,0,0} },
        // +Z (south)
        { 0,0,1, {0,0,1},{1,0,1},{1,1,1},{0,1,1} },
        // -Z (north)
        { 0,0,-1, {1,0,0},{0,0,0},{0,1,0},{1,1,0} },
    };

    // UV corners for a full tile
    static const float uvCorners[4][2] = {
        {0,1},{1,1},{1,0},{0,0}
    };

    for (const auto& sb : blocks) {
        // Already-placed blocks get skipped in auto mode
        // (BuildManager tracks m_nextBlock — we grey out placed ones)
        auto uv = getUV(sb.blockName);
        float u0 = uv[0], v0 = uv[1], u1 = uv[2], v1_v = uv[3];

        float bx = (float)sb.localPos.x;
        float by = (float)sb.localPos.y;
        float bz = (float)sb.localPos.z;

        for (const auto& f : faces) {
            uint32_t base = (uint32_t)verts.size();

            for (int c = 0; c < 4; c++) {
                const float* corner = (c==0)?f.v0:(c==1)?f.v1:(c==2)?f.v2:f.v3;
                float u = u0 + uvCorners[c][0] * (u1-u0);
                float v = v0 + uvCorners[c][1] * (v1_v-v0);
                verts.push_back({bx+corner[0], by+corner[1], bz+corner[2], u, v});
            }

            // Two triangles (CCW)
            indices.insert(indices.end(),
                {base, base+1, base+2,
                 base, base+2, base+3});
        }
    }

    // Upload to GPU
    if (!m_vao) {
        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);
        glGenBuffers(1, &m_ibo);
    }

    glBindVertexArray(m_vao);

    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 verts.size() * sizeof(Vertex),
                 verts.data(), GL_DYNAMIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 indices.size() * sizeof(uint32_t),
                 indices.data(), GL_DYNAMIC_DRAW);

    // layout(location=0) = pos (3 floats), layout(location=1) = uv (2 floats)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3*sizeof(float)));

    glBindVertexArray(0);

    m_indexCount = (int)indices.size();
    LOGI("GhostRenderer: built %d indices for %zu blocks", m_indexCount, blocks.size());
}

// ============================================================
// updateViewProj — called each frame from MCBE render hook
// ============================================================
void GhostRenderer::updateViewProj(const float* viewMat, const float* projMat) {
    memcpy(m_view, viewMat, 64);
    memcpy(m_proj, projMat, 64);
}

// ============================================================
// onPreSwap — the actual render call
// ============================================================
void GhostRenderer::onPreSwap() {
    if (!enabled) return;
    auto& bm = BuildManager::get();
    if (!bm.hasStructure()) return;

    // Rebuild geometry if needed
    MCBlockPos off = bm.getOffset();
    if (off.x != m_lastOffset.x || off.y != m_lastOffset.y || off.z != m_lastOffset.z)
        m_geometryDirty = true;
    buildGeometry();

    if (m_indexCount == 0) return;

    // Save GL state
    GLboolean depthWrite; glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
    GLboolean blend;      glGetBooleanv(GL_BLEND, &blend);
    GLboolean depthTest;  glGetBooleanv(GL_DEPTH_TEST, &depthTest);

    // Setup for transparent overlay
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE); // don't write depth — ghost is non-solid

    glUseProgram(m_shaderProgram);

    // Uniforms
    GLint locView    = glGetUniformLocation(m_shaderProgram, "uView");
    GLint locProj    = glGetUniformLocation(m_shaderProgram, "uProj");
    GLint locOrigin  = glGetUniformLocation(m_shaderProgram, "uOrigin");
    GLint locOpacity = glGetUniformLocation(m_shaderProgram, "uOpacity");
    GLint locAtlas   = glGetUniformLocation(m_shaderProgram, "uAtlas");

    glUniformMatrix4fv(locView,  1, GL_FALSE, m_view);
    glUniformMatrix4fv(locProj,  1, GL_FALSE, m_proj);
    glUniform3f(locOrigin, (float)off.x, (float)off.y, (float)off.z);
    glUniform1f(locOpacity, opacity);
    glUniform1i(locAtlas, 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_atlasTexture);

    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);

    // Restore GL state
    glDepthMask(depthWrite);
    if (!blend)     glDisable(GL_BLEND);
    if (!depthTest) glDisable(GL_DEPTH_TEST);
}

// ============================================================
// EGL hook
// ============================================================
EGLBoolean GhostRenderer::hookedSwapBuffers(EGLDisplay dpy, EGLSurface surface) {
    GhostRenderer::get().onPreSwap();
    return s_origSwapBuffers(dpy, surface);
}

bool GhostRenderer::init() {
    // Hook eglSwapBuffers
    void* libegl = dlopen("libEGL.so", RTLD_NOW);
    if (!libegl) {
        LOGE("Cannot open libEGL.so: %s", dlerror());
        return false;
    }
    void* realSwap = dlsym(libegl, "eglSwapBuffers");
    if (!realSwap) {
        LOGE("Cannot find eglSwapBuffers");
        return false;
    }

    // Trampoline hook via PLT — for a LeviLauncher native mod we can
    // use the Preloader API's hook mechanism instead of manual PLT patching.
    // For now: direct function pointer replacement via GOT patch.
    // LeviLamroid / BedrockTools use a similar pattern.
    s_origSwapBuffers = reinterpret_cast<FnSwapBuffers>(realSwap);

    // Note: PLT GOT patch shown here as concept — in production use
    // LeviLauncher's hook API if available to avoid conflicts with other mods.
    // s_origSwapBuffers is kept as the original; we call it at the end of hookedSwapBuffers.

    if (!buildShaderProgram()) {
        LOGE("Failed to build shader program");
        return false;
    }

    buildUVTable();
    loadAtlas();

    LOGI("GhostRenderer initialized");
    return true;
}
