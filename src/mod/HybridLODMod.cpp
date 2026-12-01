#include "mod/HybridLODMod.h"
#include "hybridlod/bridge/GameBridge.hpp"
#include <algorithm>
#include <filesystem>
#include <exception>

#if __has_include(<pl/ModMenu.hpp>)
#include <pl/ModMenu.hpp>
#define HYBRIDLOD_HAS_MODMENU 1
#endif

namespace hybridlod_mod {

HybridLODMod& HybridLODMod::instance() {
    static HybridLODMod mod;
    return mod;
}

HybridLODMod::HybridLODMod() : self_(*ll::mod::NativeMod::current()) {}

bool HybridLODMod::load() {
    try {
        std::error_code ec;
        std::filesystem::create_directories(self_.getDataDir(), ec);
        if (ec) return false;
        std::filesystem::create_directories(self_.getConfigDir(), ec);
        if (ec) return false;

        configFile_.emplace();
        if (!configFile_->load()) {
            self_.getLogger().error("Could not load HybridLOD config");
            return false;
        }
        config_ = configFile_->value();
        config_.lodDistanceChunks = std::clamp(config_.lodDistanceChunks, 4, 128);
        config_.memoryCacheMiB = std::clamp(config_.memoryCacheMiB, 4, 48);
        config_.diskCacheMiB = std::clamp(config_.diskCacheMiB, 32, 1024);

        const auto cacheRoot = self_.getDataDir() / "world-cache";
        cache_ = std::make_unique<hybridlod::WorldCache>(
            cacheRoot, static_cast<std::size_t>(config_.memoryCacheMiB) * 1024u * 1024u);

        self_.getLogger().info("HybridLOD {} loaded; cache root: {}",
                               self_.getVersion(), cacheRoot.string());
        return true;
    } catch (const std::exception& e) {
        self_.getLogger().error("HybridLOD load failed: {}", e.what());
        return false;
    }
}

bool HybridLODMod::enable() {
    if (!config_.enabled) {
        self_.getLogger().info("HybridLOD disabled in settings");
        registerModMenu();
        return true;
    }

    hybridlod::Config coreCfg;
    coreCfg.lodDistanceChunks = static_cast<std::uint32_t>(config_.lodDistanceChunks);
    coreCfg.memoryCacheBytes =
        static_cast<std::size_t>(config_.memoryCacheMiB) * 1024u * 1024u;
    coreCfg.diskCacheBytes =
        static_cast<std::size_t>(config_.diskCacheMiB) * 1024u * 1024u;
    coreCfg.pauseGenerationWhenBusy = config_.pauseWhenBusy;
    coreCfg.clamp();

    worker_ = std::make_unique<hybridlod::LodWorker>(8);
    manager_ = std::make_unique<hybridlod::LodManager>(coreCfg, *cache_, *worker_);

    manager_->setCaptureFn([](hybridlod::ChunkPos pos) {
        return hybridlod::bridge::tryCaptureChunk(pos);
    });
    manager_->setMeshReadyFn([this](hybridlod::LodMesh mesh) {
        onMeshReady(std::move(mesh));
    });
    manager_->setMeshUnloadFn([this](hybridlod::ChunkPos pos) {
        onMeshUnload(pos);
    });
    manager_->setWorldKey(hybridlod::bridge::currentWorldKey());

    if (!hybridlod::bridge::installHooks(*manager_)) {
        self_.getLogger().error(
            "HybridLOD: CRITICAL — ClientInstanceUpdate hook failed. "
            "No player ticks, no LOD generation. Check logcat for resolve lines.");
    } else {
        self_.getLogger().info(
            "HybridLOD enabled: LOD ring starts at 8 chunks, distance={}. "
            "Lower vanilla render distance to ~8 so far LODs are visible.",
            config_.lodDistanceChunks);
    }

    registerModMenu();
    return true;
}

bool HybridLODMod::disable() {
    hybridlod::bridge::removeHooks();
    if (manager_) {
        manager_->clear();
        manager_.reset();
    }
    if (worker_) {
        worker_->stop();
        worker_.reset();
    }
    self_.getLogger().info("HybridLOD worker stopped");
    return true;
}

bool HybridLODMod::unload() {
    manager_.reset();
    worker_.reset();
    cache_.reset();
    configFile_.reset();
    return true;
}

void HybridLODMod::registerModMenu() {
#if HYBRIDLOD_HAS_MODMENU
    try {
        (void)pl::modmenu::ModuleBuilder("hybridlod.core", "HybridLOD")
            .modId(self_.getId())
            .description("Distant terrain LOD. Set vanilla RD low (~8) so far LODs show.")
            .defaultEnabled(config_.enabled)
            .config("lodDistanceChunks", "LOD Distance (chunks)",
                    pl::modmenu::ConfigType::SliderInt,
                    std::to_string(config_.lodDistanceChunks), "4", "128")
            .config("memoryCacheMiB", "RAM Cache (MiB)",
                    pl::modmenu::ConfigType::SliderInt,
                    std::to_string(config_.memoryCacheMiB), "4", "48")
            .config("diskCacheMiB", "Disk Cache (MiB)",
                    pl::modmenu::ConfigType::SliderInt,
                    std::to_string(config_.diskCacheMiB), "32", "1024")
            .registerModule();
    } catch (const std::exception& e) {
        self_.getLogger().warn("Mod Menu registration skipped: {}", e.what());
    }
#else
    (void)0;
#endif
}

void HybridLODMod::onMeshReady(hybridlod::LodMesh mesh) {
    self_.getLogger().info(
        "HybridLOD mesh ready chunk ({}, {}) step={} verts={}",
        mesh.position.x, mesh.position.z, mesh.step, mesh.vertices.size());
    hybridlod::bridge::registerMesh(std::move(mesh));
}

void HybridLODMod::onMeshUnload(hybridlod::ChunkPos pos) {
    hybridlod::bridge::unregisterMesh(pos);
}

} // namespace hybridlod_mod
