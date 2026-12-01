#include "hybridlod/cache/WorldCache.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>

namespace hybridlod {
namespace {
constexpr char kMagic[8] = {'H','L','O','D','M','0','1','\0'};
template<class T> bool writeValue(std::ofstream& out, const T& value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(T));
    return static_cast<bool>(out);
}
template<class T> bool readValue(std::ifstream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
    return static_cast<bool>(in);
}
std::string safeKey(const std::string& key) {
    std::string result;
    result.reserve(key.size());
    for (unsigned char c : key)
        result.push_back(std::isalnum(c) || c == '-' || c == '_' ? static_cast<char>(c) : '_');
    if (result.empty()) result = "default";
    return result;
}
}

WorldCache::WorldCache(std::filesystem::path root, std::size_t memoryBudgetBytes)
    : root_(std::move(root)), budget_(memoryBudgetBytes) {}

std::size_t WorldCache::KeyHash::operator()(const Key& k) const noexcept {
    std::size_t h = std::hash<std::string>{}(k.world);
    h ^= std::hash<std::int32_t>{}(k.x) + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= std::hash<std::int32_t>{}(k.z) + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
}
std::filesystem::path WorldCache::worldDirectory(const std::string& key) const {
    return root_ / safeKey(key);
}
std::filesystem::path WorldCache::meshPath(const std::string& key, ChunkPos p) const {
    return worldDirectory(key) / (std::to_string(p.x) + "_" + std::to_string(p.z) + ".hlod");
}
std::size_t WorldCache::meshBytes(const LodMesh& m) noexcept {
    return sizeof(LodMesh) + m.vertices.size() * sizeof(Vertex) + m.indices.size() * sizeof(std::uint32_t);
}
void WorldCache::remember(const Key& key, LodMesh mesh) {
    auto found = memory_.find(key);
    if (found != memory_.end()) {
        used_ -= found->second.entry.bytes;
        lru_.erase(found->second.age);
        memory_.erase(found);
    }
    const auto bytes = meshBytes(mesh);
    if (bytes > budget_ || budget_ == 0) return;
    lru_.push_front(key);
    memory_.emplace(key, Cached{Entry{std::move(mesh), bytes}, lru_.begin()});
    used_ += bytes;
    evict();
}
void WorldCache::evict() {
    while (used_ > budget_ && !lru_.empty()) {
        const Key key = lru_.back();
        auto it = memory_.find(key);
        if (it != memory_.end()) {
            used_ -= it->second.entry.bytes;
            memory_.erase(it);
        }
        lru_.pop_back();
    }
}
void WorldCache::setMemoryBudget(std::size_t bytes) { budget_ = bytes; evict(); }
void WorldCache::clearMemory() { memory_.clear(); lru_.clear(); used_ = 0; }

bool WorldCache::save(const std::string& worldKey, const LodMesh& mesh) {
    std::error_code ec;
    std::filesystem::create_directories(worldDirectory(worldKey), ec);
    if (ec) return false;

    const auto path = meshPath(worldKey, mesh.position);
    auto temp = path;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;

    const std::uint32_t vertexCount = static_cast<std::uint32_t>(mesh.vertices.size());
    const std::uint32_t indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    out.write(kMagic, sizeof(kMagic));
    if (!writeValue(out, mesh.position.x) || !writeValue(out, mesh.position.z) ||
        !writeValue(out, mesh.step) || !writeValue(out, vertexCount) ||
        !writeValue(out, indexCount)) return false;
    out.write(reinterpret_cast<const char*>(mesh.vertices.data()),
              static_cast<std::streamsize>(mesh.vertices.size() * sizeof(Vertex)));
    out.write(reinterpret_cast<const char*>(mesh.indices.data()),
              static_cast<std::streamsize>(mesh.indices.size() * sizeof(std::uint32_t)));
    out.close();
    if (!out) return false;

    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(temp, path, ec);
    }
    if (ec) { std::filesystem::remove(temp); return false; }

    remember(Key{safeKey(worldKey), mesh.position.x, mesh.position.z}, mesh);
    return true;
}

std::optional<LodMesh> WorldCache::load(const std::string& worldKey, ChunkPos pos) {
    const Key key{safeKey(worldKey), pos.x, pos.z};
    auto cached = memory_.find(key);
    if (cached != memory_.end()) {
        lru_.splice(lru_.begin(), lru_, cached->second.age);
        return cached->second.entry.mesh;
    }

    std::ifstream in(meshPath(worldKey, pos), std::ios::binary);
    if (!in) return std::nullopt;
    char magic[8]{};
    in.read(magic, sizeof(magic));
    if (!in || !std::equal(std::begin(magic), std::end(magic), std::begin(kMagic)))
        return std::nullopt;

    LodMesh mesh;
    std::uint32_t vertexCount{}, indexCount{};
    if (!readValue(in, mesh.position.x) || !readValue(in, mesh.position.z) ||
        !readValue(in, mesh.step) || !readValue(in, vertexCount) ||
        !readValue(in, indexCount)) return std::nullopt;

    if (mesh.position != pos || (mesh.step != 1 && mesh.step != 2 && mesh.step != 4 && mesh.step != 8) ||
        vertexCount > 289 || indexCount > 1536 || indexCount % 3 != 0)
        return std::nullopt;

    mesh.vertices.resize(vertexCount);
    mesh.indices.resize(indexCount);
    in.read(reinterpret_cast<char*>(mesh.vertices.data()),
            static_cast<std::streamsize>(mesh.vertices.size() * sizeof(Vertex)));
    in.read(reinterpret_cast<char*>(mesh.indices.data()),
            static_cast<std::streamsize>(mesh.indices.size() * sizeof(std::uint32_t)));
    if (!in) return std::nullopt;
    for (auto index : mesh.indices) if (index >= mesh.vertices.size()) return std::nullopt;

    remember(key, mesh);
    return mesh;
}
} // namespace hybridlod
