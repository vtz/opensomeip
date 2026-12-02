/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_PLATFORM_SCORE_BYTEORDER_IMPL_H
#define SOMEIP_PLATFORM_SCORE_BYTEORDER_IMPL_H

/**
 * @brief S-CORE / baselibs byte-order backend.
 *
 * score::memory::ByteSwap covers 32-bit and 64-bit values. The 16-bit
 * overload below sits beside those. Big-endian hosts do not swap.
 */

#include <score/memory/endianness.h>

#include <cstdint>

namespace score::memory {

constexpr std::uint16_t ByteSwap(const std::uint16_t value) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(value >> 8U) & 0x00FFU) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(value << 8U) & 0xFF00U));
}

}  // namespace score::memory

namespace someip::platform::detail {

template <typename T>
inline std::uint16_t score_htons(T value) noexcept {
    // Same branch as BigEndianToHostEndianness. That template only sees the
    // 32-bit and 64-bit ByteSwap overloads published by endianness.h.
    const auto bits = static_cast<std::uint16_t>(value);
    if (score::memory::IsSystemLittleEndian()) {
        return score::memory::ByteSwap(bits);
    }
    return bits;
}

template <typename T>
inline std::uint32_t score_htonl(T value) noexcept {
    return score::memory::BigEndianToHostEndianness(static_cast<std::uint32_t>(value));
}

}  // namespace someip::platform::detail

/** @implements REQ_PLATFORM_SCORE_004, REQ_PAL_BYTE_HTONS */
#define someip_htons(value) ::someip::platform::detail::score_htons(value)
/** @implements REQ_PAL_BYTE_NTOHS */
#define someip_ntohs(value) ::someip::platform::detail::score_htons(value)
/** @implements REQ_PAL_BYTE_HTONL */
#define someip_htonl(value) ::someip::platform::detail::score_htonl(value)
/** @implements REQ_PAL_BYTE_NTOHL */
#define someip_ntohl(value) ::someip::platform::detail::score_htonl(value)

#endif // SOMEIP_PLATFORM_SCORE_BYTEORDER_IMPL_H
