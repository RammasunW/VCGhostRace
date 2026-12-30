#pragma once

#include <cstdint>
#include "addr_table.h"
#include "interpolation.h"

namespace vcgr {

// Phase 1 renders translucent 3D placeholder silhouettes via RenderWare Im3D.
// Phase 2/3 will swap in the private gta3.img RpClump loader behind this interface.
class GhostAssets {
public:
    void Bind(const AddrTable* addr);
    void RenderGhost(const GhostRenderState& ghost, uint8_t alpha, uint64_t nowMs) const;

private:
    struct RwV3d { float x, y, z; };
    struct RwIm3DVertex {
        RwV3d objVertex;
        RwV3d objNormal;
        uint32_t color; // D3DCOLOR: 0xAARRGGBB
        float u, v;
    };
    struct RwMatrix {
        RwV3d right; uint32_t flags;
        RwV3d up;    uint32_t pad1;
        RwV3d at;    uint32_t pad2;
        RwV3d pos;   uint32_t pad3;
    };

    void DrawBox(const RwMatrix& m, float hx, float hy, float hz,
        float ox, float oy, float oz, uint32_t color) const;

    const AddrTable* addr_ = nullptr;
};

} // namespace vcgr
