#pragma once
/**
 * GameBridge for Minecraft Bedrock 1.26.66 (Android arm64).
 * Captures heights, builds LOD, and draws terrain via Tessellator on RenderLevel.
 */
#include "hybridlod/Types.hpp"
#include "hybridlod/LodManager.hpp"
#include <cstdint>
#include <optional>
#include <string>

namespace hybridlod::bridge {

std::optional<ChunkSnapshot> tryCaptureChunk(ChunkPos pos);
std::string currentWorldKey();
std::optional<PlayerView> currentPlayerView();

bool installHooks(LodManager& manager);
void removeHooks();

/** Thread-safe mesh registry used by the render hook. */
void registerMesh(LodMesh mesh);
void unregisterMesh(ChunkPos pos);
void clearMeshes();

struct Resolved {
    std::uintptr_t clientInstanceUpdate{};
    std::uintptr_t clientInstanceGetLocalPlayer{};
    std::uintptr_t blockSourceGetBlock{};
    std::uintptr_t dimensionTick{};
    std::uintptr_t renderLevel{};
    std::uintptr_t tessBegin{};
    std::uintptr_t tessColor{};
    std::uintptr_t tessVertex{};
    std::uintptr_t renderMesh{};
};
Resolved const& resolvedSymbols();

} // namespace hybridlod::bridge
