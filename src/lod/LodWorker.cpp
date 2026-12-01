#include "hybridlod/lod/LodWorker.hpp"
#include "hybridlod/lod/ChunkLod.hpp"
#include <algorithm>
#include <utility>

namespace hybridlod {
LodWorker::LodWorker(std::size_t maxPending)
    : maxPending_(std::max<std::size_t>(1, maxPending)),
      thread_(&LodWorker::run, this) {}

LodWorker::~LodWorker() { stop(); }

bool LodWorker::submit(ChunkSnapshot snapshot, std::uint8_t step) {
    if (step != 1 && step != 2 && step != 4 && step != 8) return false;
    {
        std::lock_guard lock(mutex_);
        if (stopping_ || jobs_.size() >= maxPending_) return false;
        jobs_.push_back(Job{std::move(snapshot), step});
    }
    wake_.notify_one();
    return true;
}

bool LodWorker::tryPop(LodMesh& result) {
    std::lock_guard lock(mutex_);
    if (results_.empty()) return false;
    result = std::move(results_.front());
    results_.pop_front();
    return true;
}

void LodWorker::stop() {
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

std::size_t LodWorker::pending() const {
    std::lock_guard lock(mutex_);
    return jobs_.size();
}

void LodWorker::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
            if (stopping_ && jobs_.empty()) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }

        auto mesh = buildLodMesh(job.snapshot, job.step);
        {
            std::lock_guard lock(mutex_);
            if (results_.size() >= maxPending_) results_.pop_front();
            results_.push_back(std::move(mesh));
        }
    }
}
} // namespace hybridlod
