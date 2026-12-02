/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_OS_UNISTD_H
#define SOMEIP_TESTS_SCORE_OS_UNISTD_H

#include "score/expected.hpp"
#include "score/os/errno.h"
#include "score_pal_mock.h"

#include <cstdint>

namespace score::os {

class Unistd {
public:
    static Unistd& instance() noexcept {
        static Unistd unistd;
        return unistd;
    }

    score::cpp::expected_blank<Error> close(std::int32_t fd) const noexcept {
        auto& state = score_pal_mock();
        state.close_calls++;
        state.close_fd = fd;
        if (state.close_errno != 0) {
            return score::cpp::expected_blank<Error>::failure(Error::createFromErrno(state.close_errno));
        }
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }
};

}  // namespace score::os

#endif // SOMEIP_TESTS_SCORE_OS_UNISTD_H
