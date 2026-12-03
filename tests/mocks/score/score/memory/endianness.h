/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_MEMORY_ENDIANNESS_H
#define SOMEIP_TESTS_SCORE_MEMORY_ENDIANNESS_H

#include "score_pal_mock.h"

#include <cstdint>
#include <cstring>

namespace score::memory {

enum class Endianness : std::uint8_t { kLittleEndian, kBigEndian };

inline bool IsSystemBigEndian() noexcept {
    if (score_pal_mock().force_big_endian) {
        return true;
    }
    const std::uint16_t value = 0x0102;
    std::uint8_t first = 0;
    std::memcpy(&first, &value, 1);
    return first == 0x01;
}

inline bool IsSystemLittleEndian() noexcept { return !IsSystemBigEndian(); }

constexpr std::uint32_t ByteSwap(const std::uint32_t value) noexcept {
    return ((value >> 24U) & 0x000000FFU) | ((value >> 8U) & 0x0000FF00U) |
           ((value << 8U) & 0x00FF0000U) | ((value << 24U) & 0xFF000000U);
}

constexpr std::uint64_t ByteSwap(const std::uint64_t value) noexcept {
    return static_cast<std::uint64_t>((value >> 56U) & 0x00000000000000FFULL) |
           static_cast<std::uint64_t>((value >> 40U) & 0x000000000000FF00ULL) |
           static_cast<std::uint64_t>((value >> 24U) & 0x0000000000FF0000ULL) |
           static_cast<std::uint64_t>((value >> 8U) & 0x00000000FF000000ULL) |
           static_cast<std::uint64_t>((value << 8U) & 0x000000FF00000000ULL) |
           static_cast<std::uint64_t>((value << 24U) & 0x0000FF0000000000ULL) |
           static_cast<std::uint64_t>((value << 40U) & 0x00FF000000000000ULL) |
           static_cast<std::uint64_t>((value << 56U) & 0xFF00000000000000ULL);
}

template <typename ValueType>
auto BigEndianToHostEndianness(const ValueType value) noexcept -> ValueType {
    if (IsSystemLittleEndian()) {
        return ByteSwap(value);
    }
    return value;
}

}  // namespace score::memory

#endif // SOMEIP_TESTS_SCORE_MEMORY_ENDIANNESS_H
