#pragma once
#include <memory>
#include <optional>
#include "mod/Config.h"
#include <pl/Mod.hpp>
#include <hybridlod/Config.hpp>
#include <hybridlod/LodManager.hpp>
#include <hybridlod/cache/WorldCache.hpp>
#include <hybridlod/lod/LodWorker.hpp>

namespace hybridlod_mod {

class HybridLODMod {
public:
    static HybridLODMod& instance();
    HybridLODMod();

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return self_; }

    bool load();
    bool enable();
    bool disable();
    bool unload();

private:
    void registerModMenu();
    void onMeshReady(hybridlod::LodMesh mesh);
    void onMeshUnload(hybridlod::ChunkPos pos);

    ll::mod::NativeMod& self_;
    ModConfig config_{};
    std::optional<pl::config::ConfigFile<ModConfig>> configFile_;

    std::unique_ptr<hybridlod::WorldCache> cache_;
    std::unique_ptr<hybridlod::LodWorker> worker_;
    std::unique_ptr<hybridlod::LodManager> manager_;
};

} // namespace hybridlod_mod
