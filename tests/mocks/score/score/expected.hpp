/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_EXPECTED_HPP
#define SOMEIP_TESTS_SCORE_EXPECTED_HPP

#include <optional>
#include <utility>

namespace score::cpp {

struct blank {};

template <typename T, typename E>
class expected {
public:
    static expected success(T value) {
        expected out;
        out.has_ = true;
        out.value_ = std::move(value);
        return out;
    }

    static expected failure(E error) {
        expected out;
        out.has_ = false;
        out.error_ = std::move(error);
        return out;
    }

    bool has_value() const noexcept { return has_; }

    T& value() & { return *value_; }
    const T& value() const& { return *value_; }

    const E& error() const& { return *error_; }

private:
    expected() = default;
    bool has_{false};
    std::optional<T> value_;
    std::optional<E> error_;
};

template <typename E>
using expected_blank = expected<blank, E>;

}  // namespace score::cpp

#endif // SOMEIP_TESTS_SCORE_EXPECTED_HPP
