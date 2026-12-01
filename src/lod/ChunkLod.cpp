#include "hybridlod/lod/ChunkLod.hpp"
#include <algorithm>
#include <stdexcept>

namespace hybridlod {
namespace {
struct Sample { float height{}; std::uint32_t color{}; };

Sample filteredSample(const ChunkSnapshot& chunk, int x, int z, int step) {
    const int radius = step / 2;
    const int minX = std::clamp(x - radius, 0, kChunkWidth - 1);
    const int minZ = std::clamp(z - radius, 0, kChunkWidth - 1);
    const int maxX = std::clamp(x + radius, 0, kChunkWidth - 1);
    const int maxZ = std::clamp(z + radius, 0, kChunkWidth - 1);

    double heights = 0.0;
    std::uint64_t r = 0, g = 0, b = 0, a = 0, count = 0;
    for (int sz = minZ; sz <= maxZ; ++sz) {
        for (int sx = minX; sx <= maxX; ++sx) {
            const auto i = static_cast<std::size_t>(sz * kChunkWidth + sx);
            heights += chunk.heights[i];
            const auto c = chunk.colors[i];
            r += c & 0xffu; g += (c >> 8) & 0xffu;
            b += (c >> 16) & 0xffu; a += (c >> 24) & 0xffu;
            ++count;
        }
    }
    const auto avg = [count](std::uint64_t v) {
        return static_cast<std::uint32_t>(v / count);
    };
    return {static_cast<float>(heights / static_cast<double>(count)),
            avg(r) | (avg(g) << 8) | (avg(b) << 16) | (avg(a) << 24)};
}
}

LodMesh buildLodMesh(const ChunkSnapshot& chunk, std::uint8_t step) {
    if (step != 1 && step != 2 && step != 4 && step != 8)
        throw std::invalid_argument("LOD step must be 1, 2, 4, or 8");

    LodMesh mesh;
    mesh.position = chunk.position;
    mesh.step = step;
    const int cells = kChunkWidth / step;
    const int side = cells + 1;
    mesh.vertices.reserve(static_cast<std::size_t>(side * side));

    for (int z = 0; z <= kChunkWidth; z += step) {
        for (int x = 0; x <= kChunkWidth; x += step) {
            const auto sample = filteredSample(chunk, x, z, step);
            mesh.vertices.push_back(Vertex{
                static_cast<float>(chunk.position.x * kChunkWidth + x),
                sample.height,
                static_cast<float>(chunk.position.z * kChunkWidth + z),
                sample.color
            });
        }
    }

    mesh.indices.reserve(static_cast<std::size_t>(cells * cells * 6));
    for (int z = 0; z < cells; ++z) {
        for (int x = 0; x < cells; ++x) {
            const auto a = static_cast<std::uint32_t>(z * side + x);
            const auto b = a + 1;
            const auto c = a + static_cast<std::uint32_t>(side);
            const auto d = c + 1;
            mesh.indices.insert(mesh.indices.end(), {a, c, b, b, c, d});
        }
    }
    return mesh;
}

std::uint8_t chooseLodStep(std::uint32_t distanceChunks,
                           std::uint32_t lodDistanceChunks) noexcept {
    if (lodDistanceChunks == 0) return 8;
    const auto quarter = std::max(1u, lodDistanceChunks / 4u);
    if (distanceChunks < quarter) return 1;
    if (distanceChunks < quarter * 2u) return 2;
    if (distanceChunks < quarter * 3u) return 4;
    return 8;
}
} // namespace hybridlod
