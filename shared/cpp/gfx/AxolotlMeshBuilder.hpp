#pragma once

#include "../math/Math3D.hpp"
#include <cstdint>
#include <vector>

namespace axolotl {

struct StaticMeshData {
    // 7 floats per vertex: x, y, z, nx, ny, nz, packed_abgr (alpha encodes tint channel)
    std::vector<float> vertices;
    std::vector<uint16_t> indices;
};

class AxolotlMeshBuilder {
public:
    static void buildUnitBox(StaticMeshData& out, float sx, float sy, float sz,
                             float r = 1.0f, float g = 1.0f, float b = 1.0f, float tintWeight = 1.0f);

    static void buildCylinder(StaticMeshData& out, float diameterX, float heightY, float diameterZ,
                              int segments, float r = 1.0f, float g = 1.0f, float b = 1.0f, float tintWeight = 1.0f);

    // Merged tray (rim + inner + board backing) = 1 draw call
    static void buildMergedTray(StaticMeshData& out, float boardW, float boardD);

    // Merged despawn hole (rim + dark pit core) = 1 draw call
    static void buildHole(StaticMeshData& out);

    // Ground-level notched lily pad waiting dock = 1 draw call
    static void buildLilyPad(StaticMeshData& out);

    // Complete unified axolotl (head, eyes, smile, 6 gills, 4 legs, front+rear body, and tail) = 1 draw call
    static void buildAxolotl(StaticMeshData& out);
};

}  // namespace axolotl
