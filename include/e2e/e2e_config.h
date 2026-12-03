/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * See the NOTICE file(s) distributed with this work for additional
 * information regarding copyright ownership.
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef E2E_CONFIG_H
#define E2E_CONFIG_H

#include "common/export.h"

#include <cstdint>
#include "platform/containers.h"

namespace someip::e2e {

/**
 * @brief E2E protection configuration
 *
 * Configuration for End-to-End protection of SOME/IP messages.
 * Based on ISO 26262 functional safety concepts and public standards.
 */
struct OPENSOMEIP_API E2EConfig {
    /**
     * @brief Profile identifier (0 = basic profile, others for plugins)
     */
    uint32_t profile_id{0};

    /**
     * @brief Profile name (e.g., "standard", "autosar_c", etc.)
     */
    platform::String<> profile_name{"basic"};

    /**
     * @brief Data ID for identifying the protected data
     */
    uint16_t data_id{0};

    /**
     * @brief Spec Offset of the E2E header, stored in bits.
     *
     * Open SOME/IP feat_req_someip_102 names this field Offset and measures
     * it in bits from the start of the Length-covered region (Request ID).
     * Default 64 bits (8 bytes) places the header immediately after Return
     * Code (wire byte 16).
     *
     * Byte-aligned values of at least 64 are placed by Message: the header
     * starts at wire byte 8 + offset_bits/8, and the bytes between Return
     * Code and that index are an unprotected prefix (not application
     * payload). offset_bits < 64 or a non-multiple of 8 is
     * Result::INVALID_ARGUMENT. A prefix larger than
     * SOMEIP_MAX_E2E_PREFIX_SIZE is Result::NOT_IMPLEMENTED.
     */
    static constexpr uint32_t DEFAULT_OFFSET_BITS = 64;
    uint32_t offset_bits{DEFAULT_OFFSET_BITS};

    /**
     * @brief Enable CRC calculation
     */
    bool enable_crc{true};

    /**
     * @brief Enable counter mechanism for replay detection
     */
    bool enable_counter{true};

    /**
     * @brief Enable freshness value for stale data detection
     */
    bool enable_freshness{true};

    /**
     * @brief Maximum counter value before rollover
     */
    uint32_t max_counter_value{0xFFFFFFFF};

    /**
     * @brief Freshness timeout in milliseconds
     */
    uint32_t freshness_timeout_ms{1000};

    /**
     * @brief CRC type: 0 = SAE-J1850 (8-bit), 1 = ITU-T X.25 (16-bit), 2 = CRC32
     */
    uint8_t crc_type{1};  // Default to 16-bit ITU-T X.25

    /**
     * @brief Default constructor
     */
    E2EConfig() = default;

    /**
     * @brief Constructor with data ID
     */
    explicit E2EConfig(uint16_t data_id) : data_id(data_id) {}
};

}  // namespace someip::e2e

#endif // E2E_CONFIG_H
