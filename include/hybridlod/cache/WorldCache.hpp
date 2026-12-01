#pragma once
#include "hybridlod/Types.hpp"
#include <filesystem>
#include <list>
#include <optional>
#include <unordered_map>

namespace hybridlod {
class WorldCache {
public:
    explicit WorldCache(std::filesystem::path root, std::size_t memoryBudgetBytes);

    bool save(const std::string& worldKey, const LodMesh& mesh);
    std::optional<LodMesh> load(const std::string& worldKey, ChunkPos pos);
    void setMemoryBudget(std::size_t bytes);
    void clearMemory();

private:
    struct Entry {
        LodMesh mesh;
        std::size_t bytes{};
    };
    struct Key {
        std::string world;
        std::int32_t x{}, z{};
        friend bool operator==(const Key&, const Key&) = default;
    };
    struct KeyHash {
        std::size_t operator()(const Key& k) const noexcept;
    };

    std::filesystem::path worldDirectory(const std::string& worldKey) const;
    std::filesystem::path meshPath(const std::string& worldKey, ChunkPos pos) const;
    static std::size_t meshBytes(const LodMesh& mesh) noexcept;
    void remember(const Key& key, LodMesh mesh);
    void evict();

    std::filesystem::path root_;
    std::size_t budget_{};
    std::size_t used_{};
    std::list<Key> lru_;
    struct Cached { Entry entry; std::list<Key>::iterator age; };
    std::unordered_map<Key, Cached, KeyHash> memory_;
};
} // namespace hybridlod
