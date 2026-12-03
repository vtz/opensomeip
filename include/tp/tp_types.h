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

#ifndef SOMEIP_TP_TYPES_H
#define SOMEIP_TP_TYPES_H

#include "common/export.h"

#include "platform/buffer_pool.h"
#include "platform/containers.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace someip::tp {

/**
 * @brief TP (Transport Protocol) result codes
 */
enum class TpResult : uint8_t {
    SUCCESS,
    MESSAGE_TOO_LARGE,
    SEGMENTATION_FAILED,
    REASSEMBLY_TIMEOUT,
    INVALID_SEGMENT,
    SEQUENCE_ERROR,
    NETWORK_ERROR,
    RESOURCE_EXHAUSTED,
    TIMEOUT
};

/**
 * @brief TP message types
 */
enum class TpMessageType : uint8_t {
    FIRST_SEGMENT = 0x20,    // First segment of a multi-segment message
    CONSECUTIVE_SEGMENT = 0x21, // Consecutive segments
    LAST_SEGMENT = 0x22,    // Last segment of a multi-segment message
    SINGLE_MESSAGE = 0x23   // Single message that fits in one segment
};

/**
 * @brief Default budget for one unsegmented SOME/IP message on UDP.
 *
 * This is the serialized message: the 16-byte SOME/IP header plus the
 * application payload. 1416 covers a 1400-byte payload. Segmentation
 * starts only when the serialized message is larger than this. A message
 * that still fits is not padded to a 16-byte boundary.
 */
inline constexpr uint32_t DEFAULT_SINGLE_DATAGRAM_SIZE = 1416;

/**
 * @brief Default TP segment payload. Already a multiple of 16.
 *
 * A TP datagram is the 16-byte SOME/IP header, the 4-byte TP header, and
 * this payload (1412 bytes). That fits in DEFAULT_SINGLE_DATAGRAM_SIZE.
 * The value is the chunk size for segments, not the single-message ceiling.
 */
inline constexpr uint32_t DEFAULT_MAX_SEGMENT_PAYLOAD = 1392;

/**
 * @brief TP segmentation configuration
 */
struct OPENSOMEIP_API TpConfig {
    /// TP payload bytes per segment. Non-final segments are rounded down
    /// to a multiple of 16. Not the single-datagram ceiling.
    uint32_t max_segment_size{DEFAULT_MAX_SEGMENT_PAYLOAD};
    /// Serialized SOME/IP message (header + payload) that still fits in
    /// one UDP datagram. The 16-byte header counts toward this budget.
    uint32_t max_single_datagram_size{DEFAULT_SINGLE_DATAGRAM_SIZE};
    uint32_t max_message_size{1000000};     // Maximum total message size (1MB default)
    uint8_t max_retries{3};                 // Maximum retransmission attempts
    std::chrono::milliseconds retry_timeout{500};      // Timeout between retries
    std::chrono::milliseconds reassembly_timeout{5000}; // Timeout for reassembly
    uint32_t max_concurrent_transfers{10}; // Maximum concurrent transfers
    bool enable_acknowledgments{true};     // Enable acknowledgment mechanism
};

/**
 * @brief TP segment header
 */
struct OPENSOMEIP_API TpSegmentHeader {
    uint32_t message_length{0};     // Total message length
    uint32_t segment_offset{0};     // Offset of this segment in the message
    uint16_t segment_length{0};     // Length of this segment's payload
    uint8_t sequence_number{0};     // Sequence number for ordering
    TpMessageType message_type{TpMessageType::SINGLE_MESSAGE};  // Type of TP message
    uint16_t service_id{0};         // For reassembly key
    uint16_t method_id{0};          // For reassembly key
    uint16_t client_id{0};          // For reassembly key
    uint16_t session_id{0};         // For reassembly key + stale detection
    uint8_t protocol_version{0};    // For reassembly key
    uint8_t interface_version{0};   // For reassembly key

    TpSegmentHeader() = default;
};

/**
 * @brief TP segment information
 */
struct OPENSOMEIP_API TpSegment {
    TpSegmentHeader header;
    platform::ByteBuffer payload;
    std::chrono::steady_clock::time_point timestamp{std::chrono::steady_clock::now()};
    uint32_t retransmit_count{0};
    uint32_t sender_ipv4{0};
    uint16_t sender_port{0};

    TpSegment() = default;
};

// Capacity for the per-byte reception bitvector inside TpReassemblyBuffer.
// Under static alloc, etl::vector<bool> stores one byte per element (not
// bit-packed), so this directly controls the inline memory footprint of
// each reassembly entry.  Defaults are set in static_config.h; dynamic
// builds fall back to a generous value that std::vector ignores anyway.
#ifndef SOMEIP_MAX_TP_REASSEMBLY_SIZE          // NOLINT(cppcoreguidelines-macro-usage)
#define SOMEIP_MAX_TP_REASSEMBLY_SIZE 16384    // NOLINT(cppcoreguidelines-macro-usage)
#endif
inline constexpr size_t MAX_TP_REASSEMBLY_SIZE = SOMEIP_MAX_TP_REASSEMBLY_SIZE;

// feat_req_someiptp_782: on static-alloc builds the reassembly buffer capacity
// must be large enough to hold at least the minimum useful TP transfer (one
// 16-byte aligned payload chunk).  The runtime constructor clamps
// TpConfig::max_message_size to MAX_TP_REASSEMBLY_SIZE; this static_assert
// guards against a nonsensical build-time configuration.
static_assert(MAX_TP_REASSEMBLY_SIZE >= 16,
              "SOMEIP_MAX_TP_REASSEMBLY_SIZE must be at least 16 bytes");

#ifndef SOMEIP_MAX_TP_REASSEMBLY_BUFFERS  // NOLINT(cppcoreguidelines-macro-usage)
#define SOMEIP_MAX_TP_REASSEMBLY_BUFFERS 16  // NOLINT(cppcoreguidelines-macro-usage)
#endif

/**
 * @brief Composite key for TP reassembly per Open SOME/IP-TP spec
 * @satisfies feat_req_someiptp_781, feat_req_someiptp_794
 * @implements REQ_TP_031
 *
 * Key fields (per someip-tp.rst):
 *   Message ID + Protocol Version + Interface Version
 *   + Message Type (SOME/IP wire byte 14, TP-flag 0x20 masked off)
 *   + Request ID (Client ID << 16 | Session ID)
 *   + UDP sender IPv4 + port (two peers must not share a buffer)
 *
 * Session ID changes for the same Client ID trigger stale-buffer discard
 * in find_or_create_buffer (feat_req_someiptp_795).
 */
struct OPENSOMEIP_API TpReassemblyKey {
    uint32_t message_id{0};          // Service ID << 16 | Method ID
    uint8_t protocol_version{0};
    uint8_t interface_version{0};
    uint8_t message_type{0};         // Wire Message Type with TP-flag masked off
    uint32_t request_id{0};          // Client ID << 16 | Session ID
    uint32_t sender_ipv4{0};         // Host-order IPv4 of the UDP source
    uint16_t sender_port{0};

    bool operator==(const TpReassemblyKey& other) const {
        return message_id == other.message_id &&
               protocol_version == other.protocol_version &&
               interface_version == other.interface_version &&
               message_type == other.message_type &&
               request_id == other.request_id &&
               sender_ipv4 == other.sender_ipv4 &&
               sender_port == other.sender_port;
    }

    bool operator!=(const TpReassemblyKey& other) const {
        return !(*this == other);
    }
};

/**
 * @brief Hash function for TpReassemblyKey for use in unordered_map
 */
struct OPENSOMEIP_API TpReassemblyKeyHash {
    static void combine(size_t& h, size_t v) {
        h ^= v + static_cast<size_t>(0x9e3779b9U) + (h << 6U) + (h >> 2U);
    }

    size_t operator()(const TpReassemblyKey& k) const {
        size_t h = std::hash<uint32_t>{}(k.message_id);
        combine(h, std::hash<uint8_t>{}(k.protocol_version));
        combine(h, std::hash<uint8_t>{}(k.interface_version));
        combine(h, std::hash<uint8_t>{}(k.message_type));
        combine(h, std::hash<uint32_t>{}(k.request_id));
        combine(h, std::hash<uint32_t>{}(k.sender_ipv4));
        combine(h, std::hash<uint16_t>{}(k.sender_port));
        return h;
    }
};

/**
 * @brief TP message being reassembled
 */
struct OPENSOMEIP_API TpReassemblyBuffer {
    uint32_t message_id{0};
    uint32_t total_length{0};
    platform::ByteBuffer received_data;
    platform::Vector<bool, MAX_TP_REASSEMBLY_SIZE> received_segments;
    std::chrono::steady_clock::time_point start_time{std::chrono::steady_clock::now()};
    uint8_t last_sequence_number{0};
    uint16_t session_id{0};  // Track Session ID for stale detection (feat_req_someiptp_795)
    bool complete{false};
    bool last_segment_seen{false};
    bool known_total{false};
    uint32_t finalized_length{0};
    std::array<uint8_t, 16> someip_header{};
    bool has_someip_header{false};

    TpReassemblyBuffer(uint32_t msg_id, uint32_t length, uint16_t sess_id = 0)
        : message_id(msg_id), total_length(length), session_id(sess_id),
          known_total(length > 0) {
        if (length > 0) {
            received_data.resize(length);
        }
        start_time = std::chrono::steady_clock::now();
    }

    bool is_segment_received(uint32_t offset, uint32_t length) const;
    void mark_segment_received(uint32_t offset, uint32_t length);
    bool is_complete() const;
    platform::ByteBuffer get_complete_message() const;
    bool ensure_size(uint32_t needed, uint32_t max_message_size);
};

/**
 * @brief TP transfer state
 */
enum class TpTransferState : uint8_t {
    IDLE,
    SEGMENTING,      // Sender: breaking message into segments
    SENDING,         // Sender: sending segments
    WAITING_ACK,     // Sender: waiting for acknowledgments
    RECEIVING,       // Receiver: receiving segments
    REASSEMBLING,    // Receiver: reassembling message
    COMPLETE,        // Transfer completed successfully
    FAILED,          // Transfer failed
    TIMEOUT          // Transfer timed out
};

/**
 * @brief TP transfer information
 */
/// Capacity for TP segment vectors.  Under static alloc this is
/// capped by SOMEIP_MAX_TP_SEGMENTS from static_config.h.
#ifdef SOMEIP_MAX_TP_SEGMENTS
inline constexpr size_t MAX_TP_SEGMENTS = SOMEIP_MAX_TP_SEGMENTS;
#else
inline constexpr size_t MAX_TP_SEGMENTS = 64;
#endif

#ifndef SOMEIP_MAX_TP_REASSEMBLY_BUFFERS  // NOLINT(cppcoreguidelines-macro-usage)
#define SOMEIP_MAX_TP_REASSEMBLY_BUFFERS 16  // NOLINT(cppcoreguidelines-macro-usage)
#endif

using TpSegmentVector = platform::Vector<TpSegment, MAX_TP_SEGMENTS>;

struct OPENSOMEIP_API TpTransfer {
    uint32_t transfer_id{0};
    uint32_t message_id{0};
    TpTransferState state{TpTransferState::IDLE};
    TpSegmentVector segments;
    size_t next_segment_to_send{0};
    std::chrono::steady_clock::time_point start_time{std::chrono::steady_clock::now()};
    std::chrono::steady_clock::time_point last_activity{std::chrono::steady_clock::now()};
    uint32_t retry_count{0};

    TpTransfer() = default;

    TpTransfer(uint32_t id, uint32_t msg_id)
        : transfer_id(id),
          message_id(msg_id),
          start_time(std::chrono::steady_clock::now()),
          last_activity(start_time) {}
};

/**
 * @brief TP callback types
 */
using TpCompletionCallback = platform::Function<void(uint32_t transfer_id, TpResult result)>;
using TpProgressCallback = platform::Function<void(uint32_t transfer_id, uint32_t bytes_transferred, uint32_t total_bytes)>;
using TpMessageCallback = platform::Function<void(uint32_t message_id, const platform::ByteBuffer& data)>;

/**
 * @brief TP statistics
 */
struct OPENSOMEIP_API TpStatistics {
    uint32_t messages_segmented{0};
    uint32_t messages_reassembled{0};
    uint32_t segments_sent{0};
    uint32_t segments_received{0};
    uint32_t retransmissions{0};
    uint32_t timeouts{0};
    uint32_t errors{0};
};

}  // namespace someip::tp

#endif // SOMEIP_TP_TYPES_H
