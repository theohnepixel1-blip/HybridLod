#pragma once
#include "hybridlod/Types.hpp"
#include "hybridlod/Config.hpp"
#include "hybridlod/cache/WorldCache.hpp"
#include "hybridlod/lod/LodWorker.hpp"
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace hybridlod {

using ChunkCaptureFn = std::function<std::optional<ChunkSnapshot>(ChunkPos)>;
using MeshReadyFn = std::function<void(LodMesh)>;
using MeshUnloadFn = std::function<void(ChunkPos)>;

struct PlayerView {
    double x{};
    double z{};
    std::int32_t chunkX{};
    std::int32_t chunkZ{};
};

class LodManager {
public:
    LodManager(Config config, WorldCache& cache, LodWorker& worker);
    ~LodManager() = default;

    LodManager(const LodManager&) = delete;
    LodManager& operator=(const LodManager&) = delete;

    void setWorldKey(std::string worldKey);
    void setCaptureFn(ChunkCaptureFn fn);
    void setMeshReadyFn(MeshReadyFn fn);
    void setMeshUnloadFn(MeshUnloadFn fn);

    void onPlayerTick(const PlayerView& view);
    void pumpResults();
    void clear();

    std::size_t trackedMeshCount() const;
    std::size_t pendingJobs() const;

private:
    struct Tracked {
        std::uint8_t step{};
        bool submitted{};
    };

    void requestAround(const PlayerView& view);
    void unloadFar(const PlayerView& view);
    static std::uint32_t chebyshev(ChunkPos a, ChunkPos b) noexcept;

    Config config_;
    WorldCache& cache_;
    LodWorker& worker_;
    std::string worldKey_;
    ChunkCaptureFn capture_;
    MeshReadyFn onReady_;
    MeshUnloadFn onUnload_;

    mutable std::mutex mutex_;
    std::unordered_map<std::int64_t, Tracked> tracked_;
    std::unordered_set<std::int64_t> inFlight_;

    static std::int64_t pack(ChunkPos p) noexcept {
        return (static_cast<std::int64_t>(p.x) << 32) |
               (static_cast<std::uint32_t>(p.z));
    }
    static ChunkPos unpack(std::int64_t k) noexcept {
        return {static_cast<std::int32_t>(k >> 32),
                static_cast<std::int32_t>(k & 0xffffffffu)};
    }
};

} // namespace hybridlod
