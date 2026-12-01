#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace hybridlod {
inline constexpr int kChunkWidth = 16;
inline constexpr std::size_t kSamplesPerChunk = kChunkWidth * kChunkWidth;

struct ChunkPos {
    std::int32_t x{};
    std::int32_t z{};
    friend bool operator==(const ChunkPos&, const ChunkPos&) = default;
};

struct ChunkSnapshot {
    ChunkPos position{};
    std::array<float, kSamplesPerChunk> heights{};
    std::array<std::uint32_t, kSamplesPerChunk> colors{};
};

struct Vertex {
    float x{}, y{}, z{};
    std::uint32_t color{};
};

struct LodMesh {
    ChunkPos position{};
    std::uint8_t step{1};
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};
} // namespace hybridlod
