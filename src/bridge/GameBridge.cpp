#include "hybridlod/bridge/GameBridge.hpp"

#include <pl/Mod.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace hybridlod::bridge {
namespace {

constexpr std::string_view kModule = "libminecraftpe.so";

// Patterns verified UNIQUE on 1.26.66.01_RC0
constexpr std::string_view kSigClientInstanceUpdate =
    "? ? ? FC ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 59 D0 3B D5 ? ? ? 52 F5 03 02 2A";
constexpr std::string_view kSigClientInstanceGetLocalPlayer =
    "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? ? E0 03 1F AA ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 ? ? ? A9 ? ? ? F9 ? ? ? 91 C0 03 5F D6 ? ? ? ? C0 03 5F D6";
constexpr std::string_view kSigBlockSourceGetBlock =
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 ? ? ? F9 ? ? ? F9 ? ? ? B9 ? ? ? 79 1F 01 09 6B ? ? ? 54 ? ? ? 79 F3 03 00 AA 1F 01 09 6B ? ? ? 54 E0 03 00 91";
constexpr std::string_view kSigBlockSourceIsSolid =
    "? ? ? F9 ? ? ? B9 ? ? ? 29 ? ? ? F9 E1 03 08 2A 80 00 1F D6 ? ? ? D1 ? ? ? A9";
constexpr std::string_view kSigRenderLevel =
    "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5";
constexpr std::string_view kSigTessellatorBegin =
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? 39 ? ? ? 39 08 01 09 2A";
constexpr std::string_view kSigTessellatorColor =
    "? ? ? 52 ? ? ? 39 04 01 27 1E 00 08 24 1E 21 08 24 1E 42 08 24 1E 63 08 24 1E 08 00 38 1E";
constexpr std::string_view kSigTessellatorVertex =
    "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 5B D0 3B D5 ? ? ? F9 ? ? ? F9";
constexpr std::string_view kSigRenderMesh =
    "? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 58 D0 3B D5 F7 03 00 AA E0 03 01 AA ? ? ? F9 F4 03 04 AA";
constexpr std::string_view kSigRenderMesh2 =
    "? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 58 D0 3B D5 F7 03 00 AA";

namespace off {
constexpr std::size_t Actor_StateVector = 0x228;
constexpr std::size_t StateVector_Pos = 0x0;
constexpr std::size_t Actor_Dimension = 0x1E0;
constexpr std::size_t Dimension_BlockSource = 208;
constexpr std::size_t BlockSource_MaxHeight = 0x40;
constexpr std::size_t BlockSource_MinHeight = 0x42;
constexpr std::size_t VTable_ClientInstance_getRegion = 30;
constexpr std::size_t VTable_ClientInstance_getLocalPlayer = 31;
constexpr std::size_t ScreenContext_Tessellator = 0xB0;
constexpr std::size_t LevelRenderer_Player = 0x430;
constexpr std::size_t LevelRendererPlayer_CamPos = 0x614;
constexpr std::size_t LevelRendererPlayer_SelectionMat = 0x10A0;
}

struct Vec3 { float x{}, y{}, z{}; };
struct BlockPos { int x{}, y{}, z{}; };

using ClientInstanceUpdateFn = void (*)(void* self, int a, int b);
using GetLocalPlayerFn = void* (*)(void* clientInstance);
using GetBlockFn = void* (*)(void* blockSource, const BlockPos* pos);
using IsSolidFn = bool (*)(void* blockSource, const BlockPos* pos);
using RenderLevelFn = void (*)(void* self, void* screenContext, void* a3);
using TessBeginFn = void (*)(void* tess, void* debugCb, int mode, int vertexCount, int noIndices);
using TessColorFn = void (*)(void* tess, float r, float g, float b, float a);
using TessVertexFn = void (*)(void* tess, float x, float y, float z);
using RenderMeshFn = void (*)(void* screenContext, void* tess, void* material, char* pad);

ClientInstanceUpdateFn g_origCIUpdate = nullptr;
RenderLevelFn g_origRenderLevel = nullptr;
GetLocalPlayerFn g_getLocalPlayer = nullptr;
GetBlockFn g_getBlock = nullptr;
IsSolidFn g_isSolid = nullptr;
TessBeginFn g_tessBegin = nullptr;
TessColorFn g_tessColor = nullptr;
TessVertexFn g_tessVertex = nullptr;
RenderMeshFn g_renderMesh = nullptr;

pl::memory::HookHandle g_ciUpdateHook{};
pl::memory::HookHandle g_renderLevelHook{};
LodManager* g_manager = nullptr;
std::mutex g_viewMutex;
PlayerView g_lastView{};
bool g_haveView = false;
void* g_lastBlockSource = nullptr;
Resolved g_resolved{};
std::atomic<std::uint32_t> g_tickCounter{0};
std::atomic<std::uint32_t> g_captureOk{0};
std::atomic<std::uint32_t> g_captureFail{0};

struct ChunkKeyHash {
    std::size_t operator()(ChunkPos p) const noexcept {
        return (static_cast<std::size_t>(static_cast<std::uint32_t>(p.x)) << 32) ^
               static_cast<std::uint32_t>(p.z);
    }
};
std::mutex g_meshMutex;
std::unordered_map<ChunkPos, LodMesh, ChunkKeyHash> g_meshes;

void* vtableCall(void* obj, std::size_t index) {
    if (!obj) return nullptr;
    auto** vt = *reinterpret_cast<void***>(obj);
    return vt ? vt[index] : nullptr;
}

void* getLocalPlayer(void* ci) {
    if (g_getLocalPlayer) return g_getLocalPlayer(ci);
    using Fn = void* (*)(void*);
    auto* fn = reinterpret_cast<Fn>(vtableCall(ci, off::VTable_ClientInstance_getLocalPlayer));
    return fn ? fn(ci) : nullptr;
}

void* getRegion(void* ci) {
    using Fn = void* (*)(void*);
    auto* fn = reinterpret_cast<Fn>(vtableCall(ci, off::VTable_ClientInstance_getRegion));
    return fn ? fn(ci) : nullptr;
}

bool readPlayerPos(void* actor, Vec3& out) {
    if (!actor) return false;
    auto* ptr = *reinterpret_cast<std::uint8_t**>(
        reinterpret_cast<std::uint8_t*>(actor) + off::Actor_StateVector);
    if (!ptr) ptr = reinterpret_cast<std::uint8_t*>(actor) + off::Actor_StateVector;
    std::memcpy(&out, ptr + off::StateVector_Pos, sizeof(Vec3));
    if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z)) return false;
    if (std::fabs(out.x) > 3.0e7f || std::fabs(out.z) > 3.0e7f) return false;
    return true;
}

void* blockSourceFromActor(void* actor) {
    if (!actor) return nullptr;
    auto* dim = *reinterpret_cast<void**>(
        reinterpret_cast<std::uint8_t*>(actor) + off::Actor_Dimension);
    if (!dim) return nullptr;
    return *reinterpret_cast<void**>(
        reinterpret_cast<std::uint8_t*>(dim) + off::Dimension_BlockSource);
}

int sampleHeight(void* bs, int bx, int bz, int minY, int maxY) {
    if (!bs) return minY;
    auto solid = [&](int y) -> bool {
        BlockPos p{bx, y, bz};
        if (g_isSolid) return g_isSolid(bs, &p);
        if (g_getBlock) return g_getBlock(bs, &p) != nullptr;
        return false;
    };
    int y = maxY;
    while (y > minY && !solid(y)) y -= 4;
    if (y < minY) return minY;
    while (y < maxY && solid(y + 1)) ++y;
    while (y > minY && !solid(y)) --y;
    return y;
}

std::uint32_t colourForHeight(float h, int minY, int maxY) {
    float t = 0.f;
    if (maxY > minY) t = (h - static_cast<float>(minY)) / static_cast<float>(maxY - minY);
    t = std::clamp(t, 0.f, 1.f);
    const auto r = static_cast<std::uint32_t>(30 + t * 120);
    const auto g = static_cast<std::uint32_t>(140 + t * 80);
    const auto b = static_cast<std::uint32_t>(50 + (1.f - t) * 60);
    return r | (g << 8) | (b << 16) | (0xffu << 24);
}

void hookedClientInstanceUpdate(void* self, int a, int b) {
    if (g_origCIUpdate) g_origCIUpdate(self, a, b);
    if (!g_manager || !self) return;

    void* player = getLocalPlayer(self);
    if (!player) return;
    Vec3 pos{};
    if (!readPlayerPos(player, pos)) return;

    PlayerView view;
    view.x = pos.x;
    view.z = pos.z;
    view.chunkX = static_cast<std::int32_t>(std::floor(pos.x / 16.0));
    view.chunkZ = static_cast<std::int32_t>(std::floor(pos.z / 16.0));
    {
        std::lock_guard lock(g_viewMutex);
        g_lastView = view;
        g_haveView = true;
    }

    void* bs = getRegion(self);
    if (!bs) bs = blockSourceFromActor(player);
    g_lastBlockSource = bs;

    const auto n = g_tickCounter.fetch_add(1);
    if ((n % 10u) == 0u) {
        g_manager->setWorldKey(currentWorldKey());
        g_manager->onPlayerTick(view);
    }
    g_manager->pumpResults();
    if ((n % 200u) == 0u) {
        auto* mod = ll::mod::NativeMod::current();
        if (mod) {
            std::size_t meshCount = 0;
            {
                std::lock_guard lock(g_meshMutex);
                meshCount = g_meshes.size();
            }
            mod->getLogger().info(
                "HybridLOD status: meshes={} pending={} playerChunk=({},{}) blockSource={} renderOk={} captureOk={} captureFail={}",
                meshCount,
                g_manager->pendingJobs(),
                view.chunkX, view.chunkZ,
                g_lastBlockSource != nullptr,
                g_tessBegin && g_tessVertex && g_renderMesh && g_origRenderLevel,
                g_captureOk.load(),
                g_captureFail.load());
        }
    }
}

void drawMeshes(void* levelRenderer, void* screenContext) {
    if (!g_tessBegin || !g_tessColor || !g_tessVertex || !g_renderMesh) return;
    if (!screenContext || !levelRenderer) return;

    auto* tessPtr = *reinterpret_cast<void**>(
        reinterpret_cast<std::uint8_t*>(screenContext) + off::ScreenContext_Tessellator);
    if (!tessPtr) return;

    auto* lrp = *reinterpret_cast<std::uint8_t**>(
        reinterpret_cast<std::uint8_t*>(levelRenderer) + off::LevelRenderer_Player);
    if (!lrp) return;

    float camX = 0, camY = 0, camZ = 0;
    std::memcpy(&camX, lrp + off::LevelRendererPlayer_CamPos, 4);
    std::memcpy(&camY, lrp + off::LevelRendererPlayer_CamPos + 4, 4);
    std::memcpy(&camZ, lrp + off::LevelRendererPlayer_CamPos + 8, 4);
    if (!std::isfinite(camX) || !std::isfinite(camY) || !std::isfinite(camZ)) return;

    void* matInner = reinterpret_cast<void*>(lrp + off::LevelRendererPlayer_SelectionMat);

    std::vector<LodMesh const*> batch;
    {
        std::lock_guard lock(g_meshMutex);
        batch.reserve(g_meshes.size());
        for (auto& [_, m] : g_meshes) batch.push_back(&m);
    }
    if (batch.empty()) return;

    constexpr std::size_t kMaxMeshesPerFrame = 64;
    const std::size_t count = std::min(batch.size(), kMaxMeshesPerFrame);

    for (std::size_t mi = 0; mi < count; ++mi) {
        const LodMesh& mesh = *batch[mi];
        if (mesh.indices.empty() || mesh.vertices.empty()) continue;

        const int vcount = static_cast<int>(mesh.indices.size());
        g_tessBegin(tessPtr, nullptr, 3, vcount, 0);

        for (std::uint32_t idx : mesh.indices) {
            if (idx >= mesh.vertices.size()) continue;
            const Vertex& v = mesh.vertices[idx];
            const float r = ((v.color) & 0xff) / 255.f;
            const float g = ((v.color >> 8) & 0xff) / 255.f;
            const float b = ((v.color >> 16) & 0xff) / 255.f;
            g_tessColor(tessPtr, r, g, b, 1.0f);
            g_tessVertex(tessPtr, v.x - camX, (v.y + 0.15f) - camY, v.z - camZ);
        }

        char pad[0x58];
        std::memset(pad, 0, sizeof(pad));
        g_renderMesh(screenContext, tessPtr, matInner, pad);
    }
}

void hookedRenderLevel(void* self, void* screenContext, void* a3) {
    if (g_origRenderLevel) g_origRenderLevel(self, screenContext, a3);
    try {
        drawMeshes(self, screenContext);
    } catch (...) {
    }
}

} // namespace

Resolved const& resolvedSymbols() { return g_resolved; }

void registerMesh(LodMesh mesh) {
    std::lock_guard lock(g_meshMutex);
    const auto key = mesh.position;
    g_meshes[key] = std::move(mesh);
}

void unregisterMesh(ChunkPos pos) {
    std::lock_guard lock(g_meshMutex);
    g_meshes.erase(pos);
}

void clearMeshes() {
    std::lock_guard lock(g_meshMutex);
    g_meshes.clear();
}

std::optional<PlayerView> currentPlayerView() {
    std::lock_guard lock(g_viewMutex);
    if (!g_haveView) return std::nullopt;
    return g_lastView;
}

std::string currentWorldKey() { return "world"; }

std::optional<ChunkSnapshot> tryCaptureChunk(ChunkPos pos) {
    void* bs = g_lastBlockSource;
    if (!bs || (!g_getBlock && !g_isSolid)) {
        g_captureFail.fetch_add(1);
        return std::nullopt;
    }

    short maxH = 320;
    short minH = -64;
    std::memcpy(&maxH, reinterpret_cast<std::uint8_t*>(bs) + off::BlockSource_MaxHeight, sizeof(short));
    std::memcpy(&minH, reinterpret_cast<std::uint8_t*>(bs) + off::BlockSource_MinHeight, sizeof(short));
    if (maxH <= minH || maxH > 2048 || minH < -2048) {
        maxH = 320;
        minH = -64;
    }

    ChunkSnapshot snap;
    snap.position = pos;
    const int baseX = pos.x * 16;
    const int baseZ = pos.z * 16;
    for (int lz = 0; lz < 16; ++lz) {
        for (int lx = 0; lx < 16; ++lx) {
            const int i = lz * 16 + lx;
            const int h = sampleHeight(bs, baseX + lx, baseZ + lz, minH, maxH);
            snap.heights[static_cast<std::size_t>(i)] = static_cast<float>(h);
            snap.colors[static_cast<std::size_t>(i)] =
                colourForHeight(static_cast<float>(h), minH, maxH);
        }
    }
    g_captureOk.fetch_add(1);
    return snap;
}

bool installHooks(LodManager& manager) {
    g_manager = &manager;

    auto* mod = ll::mod::NativeMod::current();
    if (!mod) return false;
    auto& log = mod->getLogger();

    auto resolve = [&](std::string_view sig) {
        return pl::memory::resolveSignature(sig, kModule);
    };

    g_resolved.clientInstanceUpdate = resolve(kSigClientInstanceUpdate);
    g_resolved.clientInstanceGetLocalPlayer = resolve(kSigClientInstanceGetLocalPlayer);
    g_resolved.blockSourceGetBlock = resolve(kSigBlockSourceGetBlock);
    g_resolved.renderLevel = resolve(kSigRenderLevel);
    g_resolved.tessBegin = resolve(kSigTessellatorBegin);
    g_resolved.tessColor = resolve(kSigTessellatorColor);
    g_resolved.tessVertex = resolve(kSigTessellatorVertex);

    auto mesh2 = resolve(kSigRenderMesh2);
    auto mesh1 = resolve(kSigRenderMesh);
    g_resolved.renderMesh = mesh2 ? mesh2 : mesh1;

    auto solidAddr = resolve(kSigBlockSourceIsSolid);

    log.info(
        "HybridLOD resolve: CIUpdate={} GetLP={} GetBlock={} IsSolid={} RenderLevel={} TessB/C/V={}/{}/{} RenderMesh={}",
        g_resolved.clientInstanceUpdate != 0,
        g_resolved.clientInstanceGetLocalPlayer != 0,
        g_resolved.blockSourceGetBlock != 0,
        solidAddr != 0,
        g_resolved.renderLevel != 0,
        g_resolved.tessBegin != 0,
        g_resolved.tessColor != 0,
        g_resolved.tessVertex != 0,
        g_resolved.renderMesh != 0);

    if (g_resolved.clientInstanceGetLocalPlayer)
        g_getLocalPlayer = reinterpret_cast<GetLocalPlayerFn>(g_resolved.clientInstanceGetLocalPlayer);
    if (g_resolved.blockSourceGetBlock)
        g_getBlock = reinterpret_cast<GetBlockFn>(g_resolved.blockSourceGetBlock);
    if (solidAddr) g_isSolid = reinterpret_cast<IsSolidFn>(solidAddr);
    if (g_resolved.tessBegin) g_tessBegin = reinterpret_cast<TessBeginFn>(g_resolved.tessBegin);
    if (g_resolved.tessColor) g_tessColor = reinterpret_cast<TessColorFn>(g_resolved.tessColor);
    if (g_resolved.tessVertex) g_tessVertex = reinterpret_cast<TessVertexFn>(g_resolved.tessVertex);
    if (g_resolved.renderMesh) g_renderMesh = reinterpret_cast<RenderMeshFn>(g_resolved.renderMesh);

    bool ok = false;
    if (g_resolved.clientInstanceUpdate) {
        g_ciUpdateHook = pl::memory::HookHandle(
            reinterpret_cast<pl::memory::FuncPtr>(g_resolved.clientInstanceUpdate),
            reinterpret_cast<pl::memory::FuncPtr>(&hookedClientInstanceUpdate),
            reinterpret_cast<pl::memory::FuncPtr*>(&g_origCIUpdate));
        ok = g_ciUpdateHook.installed();
        log.info("HybridLOD: ClientInstanceUpdate hook {}", ok ? "OK" : "FAILED");
    } else {
        log.error("HybridLOD: ClientInstanceUpdate signature NOT FOUND — wrong MC version?");
    }

    if (g_resolved.renderLevel && g_tessBegin && g_tessVertex && g_renderMesh) {
        g_renderLevelHook = pl::memory::HookHandle(
            reinterpret_cast<pl::memory::FuncPtr>(g_resolved.renderLevel),
            reinterpret_cast<pl::memory::FuncPtr>(&hookedRenderLevel),
            reinterpret_cast<pl::memory::FuncPtr*>(&g_origRenderLevel));
        log.info("HybridLOD: RenderLevel terrain hook {}",
                 g_renderLevelHook.installed() ? "OK" : "FAILED");
    } else {
        log.warn("HybridLOD: render path incomplete — meshes may generate but will not draw");
    }

    return ok;
}

void removeHooks() {
    g_renderLevelHook.reset();
    g_ciUpdateHook.reset();
    clearMeshes();
    g_manager = nullptr;
    g_getLocalPlayer = nullptr;
    g_getBlock = nullptr;
    g_isSolid = nullptr;
    g_tessBegin = nullptr;
    g_tessColor = nullptr;
    g_tessVertex = nullptr;
    g_renderMesh = nullptr;
    g_origCIUpdate = nullptr;
    g_origRenderLevel = nullptr;
    g_lastBlockSource = nullptr;
    std::lock_guard lock(g_viewMutex);
    g_haveView = false;
}

} // namespace hybridlod::bridge
