#include "hybridlod/cache/WorldCache.hpp"
#include "hybridlod/lod/ChunkLod.hpp"
#include "hybridlod/lod/LodWorker.hpp"
#include "hybridlod/LodManager.hpp"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

static hybridlod::ChunkSnapshot makeChunk(hybridlod::ChunkPos pos) {
    hybridlod::ChunkSnapshot chunk;
    chunk.position = pos;
    for (std::size_t i = 0; i < hybridlod::kSamplesPerChunk; ++i) {
        chunk.heights[i] = static_cast<float>((i % 16) + pos.x);
        chunk.colors[i] = 0xff00ff00u;
    }
    return chunk;
}

int main() {
    using namespace hybridlod;

    auto chunk = makeChunk({2, -1});
    const auto full = buildLodMesh(chunk, 1);
    const auto medium = buildLodMesh(chunk, 2);
    const auto coarse = buildLodMesh(chunk, 4);
    const auto far = buildLodMesh(chunk, 8);
    assert(full.vertices.size() == 289 && full.indices.size() == 1536);
    assert(medium.vertices.size() == 81 && medium.indices.size() == 384);
    assert(coarse.vertices.size() == 25 && coarse.indices.size() == 96);
    assert(far.vertices.size() == 9 && far.indices.size() == 24);

    bool rejected = false;
    try { (void)buildLodMesh(chunk, 3); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
    assert(chooseLodStep(2, 32) == 1);
    assert(chooseLodStep(8, 32) == 2);
    assert(chooseLodStep(16, 32) == 4);
    assert(chooseLodStep(24, 32) == 8);

    LodWorker worker(2);
    assert(worker.submit(chunk, 4));
    LodMesh asyncMesh;
    bool received = false;
    for (int i = 0; i < 100 && !received; ++i) {
        received = worker.tryPop(asyncMesh);
        if (!received) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(received && asyncMesh.step == 4 && asyncMesh.vertices.size() == 25);
    worker.stop();

    const auto dir = std::filesystem::temp_directory_path() / "hybridlod-test-cache";
    std::filesystem::remove_all(dir);
    WorldCache cache(dir, 1024 * 1024);
    assert(cache.save("world-one", medium));
    auto loaded = cache.load("world-one", {2, -1});
    assert(loaded.has_value());
    assert(loaded->vertices.size() == medium.vertices.size());
    assert(!cache.load("world-two", {2, -1}).has_value());

    Config cfg;
    cfg.lodDistanceChunks = 4;
    cfg.clamp();
    LodWorker managerWorker(8);
    WorldCache managerCache(dir / "mgr", 2 * 1024 * 1024);
    LodManager manager(cfg, managerCache, managerWorker);
    manager.setWorldKey("test-world");

    int readyCount = 0;
    manager.setMeshReadyFn([&](LodMesh) { ++readyCount; });
    manager.setCaptureFn([](ChunkPos pos) -> std::optional<ChunkSnapshot> {
        return makeChunk(pos);
    });

    PlayerView view{};
    view.chunkX = 0;
    view.chunkZ = 0;
    manager.onPlayerTick(view);

    for (int i = 0; i < 200; ++i) {
        manager.pumpResults();
        if (manager.pendingJobs() == 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    manager.pumpResults();
    assert(readyCount > 0);
    assert(manager.trackedMeshCount() > 0);

    managerWorker.stop();
    std::filesystem::remove_all(dir);
    std::cout << "HybridLOD core tests passed (meshes, worker, cache, manager)\n";
}
