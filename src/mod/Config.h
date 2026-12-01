#pragma once
#include <string_view>
#include <pl/Config.hpp>

namespace hybridlod_mod {
struct ModConfig {
    int version = 1;
    bool enabled = true;
    int lodDistanceChunks = 32;
    int memoryCacheMiB = 24;
    int diskCacheMiB = 256;
    bool pauseWhenBusy = true;
};
nlohmann::json makeDefaultConfigJson();
nlohmann::json makeConfigSchemaJson();
}

template <> struct pl::config::Schema<hybridlod_mod::ModConfig> {
    static constexpr std::string_view title = "HybridLOD Settings";
    static constexpr std::string_view description = "Low-overhead distant terrain settings.";
    static constexpr FieldSchema field(std::string_view name) {
        if (name == "version") return {.title = "Version", .readOnly = true};
        if (name == "enabled") return {.title = "Enable HybridLOD"};
        if (name == "lodDistanceChunks") return {.title = "LOD Distance (chunks)", .description = "4 to 128 chunks."};
        if (name == "memoryCacheMiB") return {.title = "RAM Cache (MiB)", .description = "4 to 48 MiB."};
        if (name == "diskCacheMiB") return {.title = "Disk Cache (MiB)", .description = "32 to 1024 MiB."};
        if (name == "pauseWhenBusy") return {.title = "Pause generation when busy"};
        return {};
    }
};
