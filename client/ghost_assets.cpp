#include "ghost_assets.h"

namespace vcgr {

namespace {

// RenderWare constants verified from plugin-sdk rwplcore.h / rwcore.h.
constexpr int kRwRenderStateTextureRaster = 1;
constexpr int kRwRenderStateZTestEnable = 6;
constexpr int kRwRenderStateShadeMode = 7;
constexpr int kRwRenderStateZWriteEnable = 8;
constexpr int kRwRenderStateSrcBlend = 10;
constexpr int kRwRenderStateDestBlend = 11;
constexpr int kRwRenderStateVertexAlphaEnable = 12;
constexpr int kRwRenderStateFogEnable = 14;
constexpr int kRwRenderStateCullMode = 20;

constexpr int kRwShadeModeGouraud = 2;
constexpr int kRwBlendOne = 2;
constexpr int kRwBlendSrcAlpha = 5;
constexpr int kRwBlendInvSrcAlpha = 6;
constexpr int kRwCullModeNone = 1;
constexpr int kRwPrimTypeTriList = 3;
constexpr uint32_t kRwIm3DVertexRgba = 16;

using RwRenderStateSetFn = int(__cdecl*)(int, void*);
using RwRenderStateGetFn = int(__cdecl*)(int, void*);
using RwIm3DTransformFn = void*(__cdecl*)(void*, uint32_t, void*, uint32_t);
using RwIm3DEndFn = int(__cdecl*)();
using RwIm3DRenderIndexedPrimitiveFn = int(__cdecl*)(int, uint16_t*, int);

uint32_t MakeColor(uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(b);
}

bool IsLikelyBike(uint16_t modelId) {
    // VC bikes: faggio(192), pizzaboy(178), pcj600(191), freeway(193), sanchez(198), angel(166)
    return modelId == 166 || modelId == 178 || modelId == 191 ||
           modelId == 192 || modelId == 193 || modelId == 198;
}

} // namespace

void GhostAssets::Bind(const AddrTable* addr) {
    addr_ = addr;
}

void GhostAssets::DrawBox(const RwMatrix& m, float hx, float hy, float hz,
    float ox, float oy, float oz, uint32_t color) const {
    auto xform = reinterpret_cast<RwIm3DTransformFn>(addr_->rwIm3DTransform);
    auto end3d = reinterpret_cast<RwIm3DEndFn>(addr_->rwIm3DEnd);
    auto drawIdx = reinterpret_cast<RwIm3DRenderIndexedPrimitiveFn>(addr_->rwIm3DRenderIndexedPrimitive);

    RwIm3DVertex verts[8] = {};
    const float x0 = ox - hx, x1 = ox + hx;
    const float y0 = oy - hy, y1 = oy + hy;
    const float z0 = oz - hz, z1 = oz + hz;

    const RwV3d corners[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 },
        { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 },
    };
    for (int i = 0; i < 8; ++i) {
        verts[i].objVertex = corners[i];
        verts[i].color = color;
    }

    static uint16_t kIndices[36] = {
        0, 2, 1, 0, 3, 2, // bottom
        4, 5, 6, 4, 6, 7, // top
        0, 1, 5, 0, 5, 4, // back
        2, 3, 7, 2, 7, 6, // front
        1, 2, 6, 1, 6, 5, // right
        3, 0, 4, 3, 4, 7, // left
    };

    RwMatrix mat = m;
    if (xform(verts, 8, &mat, kRwIm3DVertexRgba)) {
        drawIdx(kRwPrimTypeTriList, kIndices, 36);
        end3d();
    }
}

void GhostAssets::RenderGhost(const GhostRenderState& ghost, uint8_t alpha, uint64_t nowMs) const {
    if (!addr_ || alpha == 0)
        return;

    auto setState = reinterpret_cast<RwRenderStateSetFn>(addr_->rwRenderStateSet);
    auto getState = reinterpret_cast<RwRenderStateGetFn>(addr_->rwRenderStateGet);

    // Save RenderWare states cleanly.
    void* prevTex = nullptr;
    void* prevZTest = nullptr;
    void* prevZWrite = nullptr;
    void* prevShade = nullptr;
    void* prevSrc = nullptr;
    void* prevDst = nullptr;
    void* prevVertAlpha = nullptr;
    void* prevFog = nullptr;
    void* prevCull = nullptr;
    getState(kRwRenderStateTextureRaster, &prevTex);
    getState(kRwRenderStateZTestEnable, &prevZTest);
    getState(kRwRenderStateZWriteEnable, &prevZWrite);
    getState(kRwRenderStateShadeMode, &prevShade);
    getState(kRwRenderStateSrcBlend, &prevSrc);
    getState(kRwRenderStateDestBlend, &prevDst);
    getState(kRwRenderStateVertexAlphaEnable, &prevVertAlpha);
    getState(kRwRenderStateFogEnable, &prevFog);
    getState(kRwRenderStateCullMode, &prevCull);

    setState(kRwRenderStateTextureRaster, nullptr);
    setState(kRwRenderStateZTestEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(0));
    setState(kRwRenderStateShadeMode, reinterpret_cast<void*>(kRwShadeModeGouraud));
    setState(kRwRenderStateVertexAlphaEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateSrcBlend, reinterpret_cast<void*>(kRwBlendSrcAlpha));
    setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendInvSrcAlpha));
    setState(kRwRenderStateFogEnable, reinterpret_cast<void*>(0));
    setState(kRwRenderStateCullMode, reinterpret_cast<void*>(kRwCullModeNone));

    Vec3 right{}, up{}, at{};
    QuatToBasis(ghost.rot, right, up, at);
    RwMatrix m{};
    m.right = { right.x, right.y, right.z };
    m.up    = { up.x, up.y, up.z };
    m.at    = { at.x, at.y, at.z };
    m.pos   = { ghost.pos.x, ghost.pos.y, ghost.pos.z };

    const uint8_t rBase = ghost.isFrozenReplay ? 180 : 100;
    const uint8_t gBase = ghost.isFrozenReplay ? 200 : 210;
    const uint8_t bBase = 255;

    if (ghost.inVehicle) {
        const bool bike = IsLikelyBike(ghost.modelId);
        const uint32_t bodyCol = MakeColor(alpha, rBase, gBase, bBase);
        const uint32_t cabinCol = MakeColor(alpha, 200, 235, 255);
        if (bike) {
            DrawBox(m, 0.30f, 1.00f, 0.40f, 0.0f, 0.0f, -0.05f, bodyCol);
            // Rider silhouette
            DrawBox(m, 0.22f, 0.18f, 0.36f, 0.0f, -0.10f, 0.55f, cabinCol);
            DrawBox(m, 0.16f, 0.16f, 0.16f, 0.0f, -0.02f, 1.05f, cabinCol);
        } else {
            DrawBox(m, 0.90f, 2.05f, 0.42f, 0.0f, 0.0f, 0.00f, bodyCol);
            DrawBox(m, 0.78f, 1.05f, 0.32f, 0.0f, -0.15f, 0.65f, cabinCol);
        }

        // Visual-only additive headlights & flashing sirens (zero game corona/pool writes).
        setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendOne));
        const uint8_t glowA = static_cast<uint8_t>((alpha * 180u) / 255u);
        if ((ghost.lightSirenFlags & kVehLightHeadlightsOn) != 0) {
            const uint32_t hlCol = MakeColor(glowA, 255, 245, 200);
            if (bike) {
                DrawBox(m, 0.14f, 0.20f, 0.14f, 0.0f, 1.08f, 0.25f, hlCol);
            } else {
                if ((ghost.lightSirenFlags & kVehLightFrontLeftBroken) == 0)
                    DrawBox(m, 0.18f, 0.22f, 0.12f, -0.62f, 2.15f, 0.06f, hlCol);
                if ((ghost.lightSirenFlags & kVehLightFrontRightBroken) == 0)
                    DrawBox(m, 0.18f, 0.22f, 0.12f, 0.62f, 2.15f, 0.06f, hlCol);
            }
        }
        if ((ghost.lightSirenFlags & kVehLightSirenActive) != 0) {
            const bool redPhase = ((nowMs / 180u) & 1u) == 0;
            const uint32_t redCol = MakeColor(redPhase ? glowA : (glowA / 4), 255, 45, 45);
            const uint32_t blueCol = MakeColor(redPhase ? (glowA / 4) : glowA, 60, 140, 255);
            DrawBox(m, 0.20f, 0.18f, 0.14f, -0.28f, -0.05f, 1.12f, redCol);
            DrawBox(m, 0.20f, 0.18f, 0.14f, 0.28f, -0.05f, 1.12f, blueCol);
        }
    } else {
        const uint32_t bodyCol = MakeColor(alpha, rBase, gBase, bBase);
        const uint32_t headCol = MakeColor(alpha, 235, 245, 255);
        const uint32_t noseCol = MakeColor(alpha, 255, 190, 90);
        // Legs + torso + head + facing indicator
        DrawBox(m, 0.22f, 0.16f, 0.42f, 0.0f, 0.0f, -0.52f, bodyCol);
        DrawBox(m, 0.26f, 0.16f, 0.36f, 0.0f, 0.0f, 0.20f, bodyCol);
        DrawBox(m, 0.16f, 0.16f, 0.16f, 0.0f, 0.0f, 0.72f, headCol);
        DrawBox(m, 0.06f, 0.14f, 0.05f, 0.0f, 0.22f, 0.72f, noseCol);
    }

    setState(kRwRenderStateTextureRaster, prevTex);
    setState(kRwRenderStateZTestEnable, prevZTest);
    setState(kRwRenderStateZWriteEnable, prevZWrite);
    setState(kRwRenderStateShadeMode, prevShade);
    setState(kRwRenderStateSrcBlend, prevSrc);
    setState(kRwRenderStateDestBlend, prevDst);
    setState(kRwRenderStateVertexAlphaEnable, prevVertAlpha);
    setState(kRwRenderStateFogEnable, prevFog);
    setState(kRwRenderStateCullMode, prevCull);
}

} // namespace vcgr
