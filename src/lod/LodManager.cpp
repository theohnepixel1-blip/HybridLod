#include "hybridlod/LodManager.hpp"
#include "hybridlod/lod/ChunkLod.hpp"
#include <algorithm>
#include <cmath>

namespace hybridlod {

LodManager::LodManager(Config config, WorldCache& cache, LodWorker& worker)
    : config_(std::move(config)), cache_(cache), worker_(worker) {
    config_.clamp();
}

void LodManager::setWorldKey(std::string worldKey) {
    std::lock_guard lock(mutex_);
    if (worldKey_ == worldKey) return;
    tracked_.clear();
    inFlight_.clear();
    worldKey_ = std::move(worldKey);
}

void LodManager::setCaptureFn(ChunkCaptureFn fn) {
    std::lock_guard lock(mutex_);
    capture_ = std::move(fn);
}

void LodManager::setMeshReadyFn(MeshReadyFn fn) {
    std::lock_guard lock(mutex_);
    onReady_ = std::move(fn);
}

void LodManager::setMeshUnloadFn(MeshUnloadFn fn) {
    std::lock_guard lock(mutex_);
    onUnload_ = std::move(fn);
}

std::uint32_t LodManager::chebyshev(ChunkPos a, ChunkPos b) noexcept {
    const auto dx = static_cast<std::uint32_t>(std::abs(a.x - b.x));
    const auto dz = static_cast<std::uint32_t>(std::abs(a.z - b.z));
    return std::max(dx, dz);
}

void LodManager::onPlayerTick(const PlayerView& view) {
    if (worldKey_.empty()) return;
    requestAround(view);
    unloadFar(view);
}

void LodManager::requestAround(const PlayerView& view) {
    ChunkCaptureFn capture;
    MeshReadyFn onReady;
    std::string world;
    Config cfg;
    {
        std::lock_guard lock(mutex_);
        capture = capture_;
        onReady = onReady_;
        world = worldKey_;
        cfg = config_;
    }
    if (!capture) return;

    const ChunkPos center{view.chunkX, view.chunkZ};
    const auto range = static_cast<std::int32_t>(cfg.lodDistanceChunks);
    // Skip near ring: vanilla already draws these. LODs only beyond typical mobile RD.
    constexpr std::int32_t kMinLodRing = 8;

    for (std::int32_t dz = -range; dz <= range; ++dz) {
        for (std::int32_t dx = -range; dx <= range; ++dx) {
            const ChunkPos pos{center.x + dx, center.z + dz};
            const auto dist = chebyshev(center, pos);
            if (dist < static_cast<std::uint32_t>(kMinLodRing)) continue;
            if (dist > cfg.lodDistanceChunks) continue;

            const auto step = chooseLodStep(dist, cfg.lodDistanceChunks);
            const auto key = pack(pos);

            {
                std::lock_guard lock(mutex_);
                auto it = tracked_.find(key);
                if (it != tracked_.end() && it->second.step == step) continue;
                if (inFlight_.count(key)) continue;
            }

            if (auto mesh = cache_.load(world, pos); mesh && mesh->step == step) {
                {
                    std::lock_guard lock(mutex_);
                    tracked_[key] = Tracked{step, true};
                }
                if (onReady) onReady(std::move(*mesh));
                continue;
            }

            auto snapshot = capture(pos);
            if (!snapshot) continue;

            {
                std::lock_guard lock(mutex_);
                if (inFlight_.count(key)) continue;
                if (!worker_.submit(std::move(*snapshot), step)) continue;
                inFlight_.insert(key);
                tracked_[key] = Tracked{step, true};
            }
        }
    }
}

void LodManager::unloadFar(const PlayerView& view) {
    MeshUnloadFn onUnload;
    Config cfg;
    std::vector<ChunkPos> toUnload;
    {
        std::lock_guard lock(mutex_);
        onUnload = onUnload_;
        cfg = config_;
        const ChunkPos center{view.chunkX, view.chunkZ};
        const auto maxDist = cfg.lodDistanceChunks + 2;
        for (auto it = tracked_.begin(); it != tracked_.end();) {
            const auto pos = unpack(it->first);
            if (chebyshev(center, pos) > maxDist) {
                toUnload.push_back(pos);
                inFlight_.erase(it->first);
                it = tracked_.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (onUnload) {
        for (const auto& p : toUnload) onUnload(p);
    }
}

void LodManager::pumpResults() {
    MeshReadyFn onReady;
    std::string world;
    {
        std::lock_guard lock(mutex_);
        onReady = onReady_;
        world = worldKey_;
    }
    if (world.empty()) return;

    LodMesh mesh;
    while (worker_.tryPop(mesh)) {
        const auto key = pack(mesh.position);
        {
            std::lock_guard lock(mutex_);
            inFlight_.erase(key);
            auto it = tracked_.find(key);
            if (it == tracked_.end() || it->second.step != mesh.step) {
                continue;
            }
        }
        cache_.save(world, mesh);
        if (onReady) onReady(std::move(mesh));
    }
}

void LodManager::clear() {
    std::lock_guard lock(mutex_);
    tracked_.clear();
    inFlight_.clear();
}

std::size_t LodManager::trackedMeshCount() const {
    std::lock_guard lock(mutex_);
    return tracked_.size();
}

std::size_t LodManager::pendingJobs() const {
    return worker_.pending();
}

} // namespace hybridlod
