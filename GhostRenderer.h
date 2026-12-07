#pragma once
#include "../structure/McStructureParser.h"
#include "../build/BuildManager.h"
#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <string>
#include <unordered_map>

// ============================================================
// GhostRenderer
// Hooks EGL swapbuffers, renders a semi-transparent preview
// of the structure at the current offset position.
//
// Each block is rendered as a textured cube with per-block
// texture lookup (via MCBE's own texture atlas) + alpha blend.
// ============================================================

class GhostRenderer {
public:
    static GhostRenderer& get();

    // Call once after mod loads
    bool  init();

    // 0.0 = invisible, 1.0 = fully opaque
    float opacity    = 0.35f;
    bool  enabled    = true;

    // Called from EGL swapbuffers hook — before the real swap
    void  onPreSwap();

    // Set view/projection matrices from MCBE (updated each frame)
    void  updateViewProj(const float* viewMat4x4, const float* projMat4x4);

private:
    GhostRenderer() = default;

    // ---- OpenGL state ----
    GLuint  m_shaderProgram = 0;
    GLuint  m_vbo           = 0;
    GLuint  m_vao           = 0;
    GLuint  m_ibo           = 0;

    // ---- Texture atlas (MCBE terrain.png) ----
    GLuint  m_atlasTexture  = 0;
    bool    m_atlasLoaded   = false;
    bool    loadAtlas();

    // UV lookup: blockName → {u0,v0,u1,v1} in atlas 0–1 coords
    std::unordered_map<std::string, std::array<float,4>> m_blockUVs;
    void    buildUVTable();
    std::array<float,4> getUV(const std::string& blockName);

    // ---- Shader ----
    GLuint  compileShader(GLenum type, const char* src);
    bool    buildShaderProgram();

    // ---- Camera matrices (column-major float[16]) ----
    float   m_view[16] = {};
    float   m_proj[16] = {};

    // ---- Cube geometry ----
    // 8 vertices × (pos3 + uv2 + faceId1) — built once per structure load,
    // rebuilt if structure or offset changes
    bool    m_geometryDirty = true;
    int     m_indexCount    = 0;
    void    buildGeometry();

    // Track last offset to detect changes
    MCBlockPos m_lastOffset = {INT32_MIN, 0, 0};

    // EGL hook
    static EGLBoolean hookedSwapBuffers(EGLDisplay dpy, EGLSurface surface);
    using FnSwapBuffers = EGLBoolean(*)(EGLDisplay, EGLSurface);
    static FnSwapBuffers s_origSwapBuffers;
};
