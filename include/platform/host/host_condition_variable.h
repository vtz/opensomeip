/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_PLATFORM_HOST_CONDITION_VARIABLE_H
#define SOMEIP_PLATFORM_HOST_CONDITION_VARIABLE_H

/**
 * @brief Host ConditionVariable backend.
 */

#include "common/export.h"

#include <mutex>
#include <condition_variable>

namespace someip::platform {

/** @implements REQ_PAL_CV_WAIT, REQ_PAL_CV_WAIT_PRED, REQ_PAL_CV_NOTIFY_ONE, REQ_PAL_CV_NOTIFY_ALL, REQ_PAL_CV_OWNERSHIP, REQ_PAL_CV_EXCEPT_E01 */
class OPENSOMEIP_API ConditionVariable {
public:
    /** @implements REQ_PAL_CV_NOTIFY_ONE */
    void notify_one() { cv_.notify_one(); }
    /** @implements REQ_PAL_CV_NOTIFY_ALL */
    void notify_all() { cv_.notify_all(); }

    /** @implements REQ_PAL_CV_WAIT, REQ_PAL_CV_OWNERSHIP, REQ_PAL_CV_EXCEPT_E01 */
    void wait(std::mutex& m) {
        std::unique_lock<std::mutex> lk(m, std::adopt_lock);
        ReleaseOnExit guard(lk);
        cv_.wait(lk);
        lk.release();    // transfer ownership back to caller without unlocking
        guard.dismiss(); // guard's destructor must not call release() again
    }

    /** @implements REQ_PAL_CV_WAIT_PRED, REQ_PAL_CV_OWNERSHIP, REQ_PAL_CV_EXCEPT_E01 */
    template <typename Pred>
    void wait(std::mutex& m, Pred pred) {
        std::unique_lock<std::mutex> lk(m, std::adopt_lock);
        ReleaseOnExit guard(lk);
        cv_.wait(lk, pred);
        lk.release();    // transfer ownership back to caller without unlocking
        guard.dismiss(); // guard's destructor must not call release() again
    }

    ConditionVariable() = default;
    ~ConditionVariable() = default;
    ConditionVariable(const ConditionVariable&) = delete;
    ConditionVariable& operator=(const ConditionVariable&) = delete;
    ConditionVariable(ConditionVariable&&) = delete;
    ConditionVariable& operator=(ConditionVariable&&) = delete;

private:
    // On the normal path, wait() calls lk.release() then guard.dismiss():
    //   lk.release() hands mutex ownership back to the caller without unlocking;
    //   dismiss() prevents the destructor from calling release() a second time.
    // On the exception path (cv_.wait or predicate throws), dismiss() is never
    //   reached so the destructor calls lk.release(), which also hands ownership
    //   back to the caller — preventing unique_lock's destructor from unlocking
    //   the caller-owned mutex.
    struct OPENSOMEIP_API ReleaseOnExit {
    public:
        explicit ReleaseOnExit(std::unique_lock<std::mutex>& lk) : lk_(lk) {}
        ~ReleaseOnExit() {
            if (!dismissed_) {
                lk_.release();
            }
        }
        void dismiss() { dismissed_ = true; }

        ReleaseOnExit(const ReleaseOnExit&) = delete;
        ReleaseOnExit& operator=(const ReleaseOnExit&) = delete;
        ReleaseOnExit(ReleaseOnExit&&) = delete;
        ReleaseOnExit& operator=(ReleaseOnExit&&) = delete;

    private:
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
        std::unique_lock<std::mutex>& lk_;
        bool dismissed_{false};
    };

    std::condition_variable cv_;
};

}  // namespace someip::platform

#endif // SOMEIP_PLATFORM_HOST_CONDITION_VARIABLE_H
