/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_OS_ERRNO_H
#define SOMEIP_TESTS_SCORE_OS_ERRNO_H

#include <cstdint>

namespace score::os {

class Error {
public:
    static Error createFromErrno(std::int32_t number) noexcept { return Error(number); }

    std::int32_t GetOsDependentErrorCode() const noexcept { return code_; }

private:
    explicit Error(std::int32_t code) noexcept : code_(code) {}
    std::int32_t code_;
};

}  // namespace score::os

#endif // SOMEIP_TESTS_SCORE_OS_ERRNO_H
