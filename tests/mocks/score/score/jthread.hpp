/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_JTHREAD_HPP
#define SOMEIP_TESTS_SCORE_JTHREAD_HPP

#include "score_pal_mock.h"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <memory>
#include <system_error>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>

namespace score::cpp {

class jthread {
public:
    using id = std::thread::id;

    jthread() noexcept = default;

    template <typename Fn, typename... Args,
              typename = std::enable_if_t<!std::is_same<std::decay_t<Fn>, jthread>::value>>
    explicit jthread(Fn&& fn, Args&&... args) {
        if (score_pal_mock().fail_jthread) {
            score_pal_mock().fail_jthread = false;
            throw std::system_error(EAGAIN, std::generic_category(), "pthread_create");
        }
        // The PAL destructor calls std::terminate() while joinable(). The
        // conformance suite destroys a thread only after its body has
        // returned, and expects that to return. A finished fake thread is
        // therefore not joinable. The std::thread is still joined below.
        auto finished = std::make_shared<std::atomic<bool>>(false);
        finished_ = finished;
        thread_ = std::thread([finished,
                               fn = std::decay_t<Fn>(std::forward<Fn>(fn)),
                               args = std::make_tuple(std::decay_t<Args>(std::forward<Args>(args))...)]() mutable {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            std::apply(std::move(fn), std::move(args));
            finished->store(true, std::memory_order_release);
        });
    }

    jthread(const jthread&) = delete;
    jthread& operator=(const jthread&) = delete;

    jthread(jthread&& other) noexcept
        : thread_(std::move(other.thread_)), finished_(std::move(other.finished_)) {}

    jthread& operator=(jthread&& other) noexcept {
        if (this != &other) {
            if (thread_.joinable()) {
                thread_.join();
            }
            thread_ = std::move(other.thread_);
            finished_ = std::move(other.finished_);
        }
        return *this;
    }

    ~jthread() {
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    bool joinable() const noexcept {
        return thread_.joinable() && finished_ &&
               !finished_->load(std::memory_order_acquire);
    }

    id get_id() const noexcept { return thread_.get_id(); }

    void join() {
        if (!thread_.joinable()) {
            throw std::system_error(EINVAL, std::generic_category(), "pthread_join");
        }
        thread_.join();
    }

private:
    std::thread thread_;
    std::shared_ptr<std::atomic<bool>> finished_;
};

namespace this_thread {

inline jthread::id get_id() noexcept { return std::this_thread::get_id(); }

template <typename Rep, typename Period>
void sleep_for(const std::chrono::duration<Rep, Period>& rel_time) {
    std::this_thread::sleep_for(rel_time);
}

}  // namespace this_thread

}  // namespace score::cpp

#endif // SOMEIP_TESTS_SCORE_JTHREAD_HPP
