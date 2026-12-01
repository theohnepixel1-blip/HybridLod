#pragma once
#include "hybridlod/Types.hpp"
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>

namespace hybridlod {
class LodWorker {
public:
    explicit LodWorker(std::size_t maxPending = 8);
    ~LodWorker();
    LodWorker(const LodWorker&) = delete;
    LodWorker& operator=(const LodWorker&) = delete;

    bool submit(ChunkSnapshot snapshot, std::uint8_t step);
    bool tryPop(LodMesh& result);
    void stop();
    std::size_t pending() const;

private:
    struct Job { ChunkSnapshot snapshot; std::uint8_t step; };
    void run();

    const std::size_t maxPending_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Job> jobs_;
    std::deque<LodMesh> results_;
    bool stopping_{false};
    std::thread thread_;
};
} // namespace hybridlod
