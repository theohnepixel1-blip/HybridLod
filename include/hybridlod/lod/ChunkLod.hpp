#pragma once
#include "hybridlod/Types.hpp"
#include <cstdint>

namespace hybridlod {
LodMesh buildLodMesh(const ChunkSnapshot& chunk, std::uint8_t step);
std::uint8_t chooseLodStep(std::uint32_t distanceChunks,
                           std::uint32_t lodDistanceChunks) noexcept;
} // namespace hybridlod
