/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_OS_FCNTL_H
#define SOMEIP_TESTS_SCORE_OS_FCNTL_H

#include "score/expected.hpp"
#include "score/os/errno.h"
#include "score_pal_mock.h"

#include <cerrno>
#include <cstdint>
#include <type_traits>

namespace score::os {

class Fcntl {
public:
    static Fcntl& instance() noexcept {
        static Fcntl fcntl;
        return fcntl;
    }

    enum class Command : std::uint32_t {
        kInvalid = 0UL,
        kFileGetStatusFlags = 1UL,
        kFileSetStatusFlags = 2UL,
    };

    enum class Open : std::uint32_t {
        kReadOnly = 1UL,
        kWriteOnly = 2UL,
        kReadWrite = 4UL,
        kNonBlocking = 32UL,
    };

    score::cpp::expected<Open, Error> fcntl(std::int32_t /*fd*/, Command command) const noexcept {
        auto& state = score_pal_mock();
        state.fcntl_get_calls++;
        if (command != Command::kFileGetStatusFlags || state.fcntl_errno != 0) {
            const int number = state.fcntl_errno != 0 ? state.fcntl_errno : EINVAL;
            return score::cpp::expected<Open, Error>::failure(Error::createFromErrno(number));
        }
        return score::cpp::expected<Open, Error>::success(static_cast<Open>(state.fcntl_flags));
    }

    score::cpp::expected_blank<Error> fcntl(std::int32_t /*fd*/,
                                            Command command,
                                            Open flags) const noexcept {
        auto& state = score_pal_mock();
        state.fcntl_set_calls++;
        if (command != Command::kFileSetStatusFlags || state.fcntl_errno != 0) {
            const int number = state.fcntl_errno != 0 ? state.fcntl_errno : EINVAL;
            return score::cpp::expected_blank<Error>::failure(Error::createFromErrno(number));
        }
        state.fcntl_flags = static_cast<std::uint32_t>(flags);
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }
};

inline Fcntl::Open& operator|=(Fcntl::Open& lhs, Fcntl::Open rhs) {
    using Underlying = std::underlying_type_t<Fcntl::Open>;
    lhs = static_cast<Fcntl::Open>(
        static_cast<Underlying>(static_cast<Underlying>(lhs) | static_cast<Underlying>(rhs)));
    return lhs;
}

inline Fcntl::Open& operator&=(Fcntl::Open& lhs, Fcntl::Open rhs) {
    using Underlying = std::underlying_type_t<Fcntl::Open>;
    lhs = static_cast<Fcntl::Open>(
        static_cast<Underlying>(static_cast<Underlying>(lhs) & static_cast<Underlying>(rhs)));
    return lhs;
}

inline Fcntl::Open operator~(Fcntl::Open value) {
    using Underlying = std::underlying_type_t<Fcntl::Open>;
    return static_cast<Fcntl::Open>(static_cast<Underlying>(~static_cast<Underlying>(value)));
}

}  // namespace score::os

#endif // SOMEIP_TESTS_SCORE_OS_FCNTL_H
