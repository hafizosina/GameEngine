#pragma once
#include <string>
#include <functional>
#include <any>
#include <atomic>

namespace Zhenzhu {

enum class JobPriority {
    HIGH,
    NORMAL,
    LOW
};

enum class JobStatus {
    PENDING,
    RUNNING,
    DONE,
    FAILED
};

struct AsyncJob {
    std::string id;
    std::function<std::any()> payload;
    JobPriority priority{JobPriority::NORMAL};
    // Written by a worker, read by the main thread (AsyncHandle). Atomic, and the worker stores it
    // only after writing result / error, so a reader that sees DONE or FAILED also sees those.
    std::atomic<JobStatus> status{JobStatus::PENDING};
    std::any result;
    std::string error;
};

} // namespace Zhenzhu
