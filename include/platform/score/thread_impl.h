/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_PLATFORM_SCORE_THREAD_IMPL_H
#define SOMEIP_PLATFORM_SCORE_THREAD_IMPL_H

/**
 * @brief S-CORE / baselibs threading backend.
 *
 * SOMEIP_USE_SCORE selects this directory. The option defaults to off.
 * @implements REQ_PLATFORM_SCORE_001, REQ_PLATFORM_SCORE_005
 */

#include <thread>
#include <mutex>
#include <chrono>
#include <functional>
#include <utility>
#include <exception>
#ifdef __cpp_exceptions
#include <system_error>
#endif

#include <score/jthread.hpp>

#include "platform/host/host_condition_variable.h"

namespace someip::platform {

/** @implements REQ_PLATFORM_SCORE_001, REQ_PAL_MUTEX_LOCK, REQ_PAL_MUTEX_UNLOCK, REQ_PAL_MUTEX_TRYLOCK, REQ_PAL_MUTEX_NONCOPY */
using Mutex = std::mutex;

/** @brief Opaque identity of a thread, usable for per-thread reentrancy checks. */
using ThreadId = score::cpp::jthread::id;

/** @implements REQ_PAL_THREAD_CREATE, REQ_PAL_THREAD_JOINABLE, REQ_PAL_THREAD_JOIN, REQ_PAL_THREAD_NONCOPY, REQ_PAL_THREAD_CREATE_E01, REQ_PAL_THREAD_DTOR_E01 */
class Thread {
public:
    Thread() = default;

    /** @implements REQ_PAL_THREAD_CREATE, REQ_PAL_THREAD_CREATE_E01 */
    template <typename Fn, typename... Args>
    explicit Thread(Fn&& fn, Args&&... args) {
#ifdef __cpp_exceptions
        try {
            thread_ = score::cpp::jthread(std::forward<Fn>(fn), std::forward<Args>(args)...);
            started_ = true;
        } catch (const std::system_error&) { // NOLINT(bugprone-empty-catch)
            // Intentional: thread_ remains default-constructed (non-joinable)
            // and started() returns false — callers check this to detect failure.
        }
#else
        thread_ = score::cpp::jthread(std::forward<Fn>(fn), std::forward<Args>(args)...);
        started_ = true;
#endif
    }

    /**
     * @implements REQ_PAL_THREAD_DTOR_E01
     * Callers must explicitly join() before destruction.
     * A joinable thread at destruction is a fatal programming error.
     */
    ~Thread() {
        if (thread_.joinable()) {
            std::terminate();
        }
    }

    /** @implements REQ_PAL_THREAD_JOINABLE */
    bool joinable() const { return thread_.joinable(); }

    /** Returns true if the thread was successfully created and started. */
    bool started() const { return started_; }

    /** @implements REQ_PAL_THREAD_JOIN */
    void join() {
        if (thread_.joinable() &&
            thread_.get_id() != score::cpp::this_thread::get_id()) {
            thread_.join();
        }
    }

    // Copy and move are disabled to match RTOS non-transferable thread handles
    // (REQ_PAL_THREAD_NONCOPY) and prevent ownership transfer of the underlying
    // score::cpp::jthread.
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;
    Thread(Thread&&) = delete;
    Thread& operator=(Thread&&) = delete;

private:
    score::cpp::jthread thread_;
    bool started_{false};
};

namespace this_thread {
/** @implements REQ_PAL_SLEEP_DURATION, REQ_PAL_SLEEP_ZERO */
using std::this_thread::sleep_for;

/** @brief Identity of the calling thread.
 * @implements REQ_PAL_THREAD_ID */
inline ThreadId get_id() noexcept { return score::cpp::this_thread::get_id(); }
} // namespace this_thread

}  // namespace someip::platform

#endif // SOMEIP_PLATFORM_SCORE_THREAD_IMPL_H
