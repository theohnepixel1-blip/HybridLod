#pragma once
#include <cstddef>
#include <cstdint>

namespace hybridlod {
struct Config {
    std::uint32_t lodDistanceChunks{32};
    std::size_t memoryCacheBytes{24u * 1024u * 1024u};
    std::size_t diskCacheBytes{256u * 1024u * 1024u};
    std::uint32_t workerCount{1};
    std::uint32_t targetFps{30};
    bool pauseGenerationWhenBusy{true};

    void clamp() noexcept {
        if (lodDistanceChunks < 4) lodDistanceChunks = 4;
        if (lodDistanceChunks > 128) lodDistanceChunks = 128;
        if (memoryCacheBytes < 4u * 1024u * 1024u) memoryCacheBytes = 4u * 1024u * 1024u;
        if (memoryCacheBytes > 48u * 1024u * 1024u) memoryCacheBytes = 48u * 1024u * 1024u;
        if (diskCacheBytes < 32u * 1024u * 1024u) diskCacheBytes = 32u * 1024u * 1024u;
        if (diskCacheBytes > 1024u * 1024u * 1024u) diskCacheBytes = 1024u * 1024u * 1024u;
        workerCount = 1;
        if (targetFps < 20) targetFps = 20;
        if (targetFps > 60) targetFps = 60;
    }
};
} // namespace hybridlod
