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

#include "someip/message.h"

#include "common/result.h"
#include "e2e/e2e_header.h"
#include "someip/types.h"
// NOLINTNEXTLINE(misc-include-cleaner) - someip_hton*/someip_ntoh* macros from byteorder_impl.h
#include "platform/byteorder.h"
// NOLINTNEXTLINE(misc-include-cleaner) - release_message() resolved via memory_impl.h
#include "platform/memory.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace someip {
// NOLINTBEGIN(misc-include-cleaner) - someip_hton*/someip_ntoh* macros from platform/byteorder.h -> byteorder_impl.h

/**
 * @brief SOME/IP Message implementation
 * @satisfies feat_req_someip_538
 * @satisfies feat_req_someip_539
 * @satisfies feat_req_someip_540
 * @satisfies feat_req_someip_541
 * @satisfies feat_req_someip_45
 * @satisfies feat_req_someip_60
 * @satisfies feat_req_someip_67
 * @satisfies feat_req_someip_83
 * @satisfies feat_req_someip_100
 * @satisfies feat_req_someip_101
 * @satisfies feat_req_someip_103
 * @satisfies feat_req_someip_278
 */

/**
 * @brief Default constructor - initializes message with default values
 * @implements REQ_MSG_071, REQ_MSG_071_E01, REQ_MSG_071_E02
 */
Message::Message()
    : length_(8),  // Length from client_id to end (no payload)
      protocol_version_(SOMEIP_PROTOCOL_VERSION),
      interface_version_(SOMEIP_INTERFACE_VERSION),
      message_type_(MessageType::REQUEST),
      return_code_(ReturnCode::E_OK),
      timestamp_(std::chrono::steady_clock::now()) {
}

Message::Message(MessageId message_id, RequestId request_id, MessageType message_type,
                 ReturnCode return_code)
    : message_id_(message_id),
      length_(8),  // Will be updated by update_length()
      request_id_(request_id),
      protocol_version_(SOMEIP_PROTOCOL_VERSION),
      interface_version_(SOMEIP_INTERFACE_VERSION),
      message_type_(message_type),
      return_code_(return_code),
      timestamp_(std::chrono::steady_clock::now()) {
    update_length();
}

// std::atomic<uint16_t> ref_count_ is non-copyable, so the copy ctor must be
// explicit.  A fresh copy always starts with ref_count_ = 0 (value-init).
Message::Message(const Message& other)
    : message_id_(other.message_id_),
      length_(other.length_),
      request_id_(other.request_id_),
      protocol_version_(other.protocol_version_),
      interface_version_(other.interface_version_),
      message_type_(other.message_type_),
      return_code_(other.return_code_),
      payload_(other.payload_),
      timestamp_(other.timestamp_) {
    copy_e2e_from(other);
}

Message::Message(Message&& other) noexcept
    : message_id_(other.message_id_),
      length_(other.length_),
      request_id_(other.request_id_),
      protocol_version_(other.protocol_version_),
      interface_version_(other.interface_version_),
      message_type_(other.message_type_),
      return_code_(other.return_code_),
      payload_(std::move(other.payload_)),  // Move the payload
      timestamp_(other.timestamp_) {
    copy_e2e_from(other);
    // Invalidate the moved-from object (safety-critical design: moved-from messages are invalid).
    // Protocol Version is stored as received, so 0xFF no longer fails the header.
    // An unknown message type does. Interface Version is the service major.
    other.message_type_ = static_cast<MessageType>(0x03);
    other.reset_e2e();
    other.length_ = 8;  // Reset length for empty payload
}

Message& Message::operator=(const Message& other) {
    if (this != &other) {
        message_id_ = other.message_id_;
        length_ = other.length_;
        request_id_ = other.request_id_;
        protocol_version_ = other.protocol_version_;
        interface_version_ = other.interface_version_;
        message_type_ = other.message_type_;
        return_code_ = other.return_code_;
        payload_ = other.payload_;
        copy_e2e_from(other);
        timestamp_ = other.timestamp_;
    }
    return *this;
}

Message& Message::operator=(Message&& other) noexcept {
    if (this != &other) {
        message_id_ = other.message_id_;
        length_ = other.length_;
        request_id_ = other.request_id_;
        protocol_version_ = other.protocol_version_;
        interface_version_ = other.interface_version_;
        message_type_ = other.message_type_;
        return_code_ = other.return_code_;
        payload_ = std::move(other.payload_);  // Move the payload
        copy_e2e_from(other);
        timestamp_ = other.timestamp_;

        // Invalidate the moved-from object. Protocol Version is not a
        // header failure, so an unknown message type marks the source invalid.
        other.message_type_ = static_cast<MessageType>(0x03);
        other.reset_e2e();
        other.length_ = 8;  // Reset length for empty payload
    }
    return *this;
}

/**
 * @brief Serialize message to byte vector
 * @implements REQ_MSG_001, REQ_MSG_002, REQ_MSG_003
 * @implements REQ_MSG_010, REQ_MSG_011
 * @implements REQ_MSG_020, REQ_MSG_021, REQ_MSG_022
 * @implements REQ_MSG_030, REQ_MSG_040, REQ_MSG_050, REQ_MSG_070
 * @implements REQ_MSG_073, REQ_MSG_074, REQ_MSG_075, REQ_MSG_076, REQ_MSG_077, REQ_MSG_078, REQ_MSG_079, REQ_MSG_080
 * @implements REQ_MSG_090, REQ_MSG_091
 * @satisfies feat_req_someip_45
 */
platform::ByteBuffer Message::serialize() const {
    platform::ByteBuffer data;
    data.reserve(get_total_size());

    // Serialize header in big-endian format (network byte order)
    uint32_t message_id_be = someip_htonl(message_id_.to_uint32());
    data.insert(data.end(), reinterpret_cast<const uint8_t*>(&message_id_be),
                reinterpret_cast<const uint8_t*>(&message_id_be) + sizeof(uint32_t));

    uint32_t length_be = someip_htonl(length_);
    data.insert(data.end(), reinterpret_cast<const uint8_t*>(&length_be),
                reinterpret_cast<const uint8_t*>(&length_be) + sizeof(uint32_t));

    uint32_t request_id_be = someip_htonl(request_id_.to_uint32());
    data.insert(data.end(), reinterpret_cast<const uint8_t*>(&request_id_be),
                reinterpret_cast<const uint8_t*>(&request_id_be) + sizeof(uint32_t));

    data.push_back(protocol_version_);
    data.push_back(interface_version_);
    data.push_back(static_cast<uint8_t>(message_type_));
    data.push_back(static_cast<uint8_t>(return_code_));

    // Unprotected prefix, then profile header. Default Offset 64 has an
    // empty prefix, so the header still starts at wire byte 16.
    if (e2e_header_size_ > 0) {
        if (e2e_prefix_size_ > 0) {
            data.insert(data.end(), e2e_prefix_bytes_.data(),
                        e2e_prefix_bytes_.data() + e2e_prefix_size_);
        }
        data.insert(data.end(), e2e_header_bytes_.data(),
                    e2e_header_bytes_.data() + e2e_header_size_);
    }

    // Append payload
    data.insert(data.end(), payload_.begin(), payload_.end());

    return data;
}

/**
 * @brief Deserialize message from byte vector
 * @implements REQ_MSG_001, REQ_MSG_002, REQ_MSG_003
 * @implements REQ_MSG_010, REQ_MSG_010_E01, REQ_MSG_011, REQ_MSG_012, REQ_MSG_014, REQ_MSG_015
 * @implements REQ_MSG_020, REQ_MSG_020_E01, REQ_MSG_021, REQ_MSG_022
 * @implements REQ_MSG_030, REQ_MSG_031
 * @implements REQ_MSG_040, REQ_MSG_040_E01, REQ_MSG_050, REQ_MSG_070
 * @implements REQ_MSG_073, REQ_MSG_074, REQ_MSG_075, REQ_MSG_076, REQ_MSG_077, REQ_MSG_078, REQ_MSG_079, REQ_MSG_080
 * @implements REQ_MSG_090, REQ_MSG_092, REQ_MSG_093
 * @implements REQ_MSG_100, REQ_MSG_100_E02, REQ_MSG_100_E03
 * @implements REQ_MSG_012_E01, REQ_MSG_014_E01, REQ_MSG_014_E02
 * @implements REQ_MSG_150
 * @satisfies feat_req_someip_45, feat_req_someip_60, feat_req_someip_67
 */
bool Message::deserialize(const uint8_t* data_ptr, size_t data_size, bool expect_e2e) {
    return someip::is_success(try_deserialize(data_ptr, data_size, expect_e2e));
}

bool Message::deserialize(const platform::ByteBuffer& data, bool expect_e2e) {
    return someip::is_success(try_deserialize(data, expect_e2e));
}

Result Message::try_deserialize(const uint8_t* data_ptr, size_t data_size, bool expect_e2e) {
    e2e::E2EParseOptions options;
    options.present = expect_e2e;
    return try_deserialize(data_ptr, data_size, options);
}

Result Message::try_deserialize(const platform::ByteBuffer& data, bool expect_e2e) {
    e2e::E2EParseOptions options;
    options.present = expect_e2e;
    return try_deserialize(data, options);
}

Result Message::try_deserialize(const uint8_t* data_ptr, size_t data_size,
                                const e2e::E2EParseOptions& options) {
    if (data_size > 0 && data_ptr == nullptr) {
        return Result::INVALID_ARGUMENT;
    }
    platform::ByteBuffer tmp(data_size);
    if (data_ptr != nullptr && data_size > 0) {
        std::memcpy(tmp.data(), data_ptr, data_size);
    }
    return try_deserialize(tmp, options);
}

Result Message::try_deserialize(const platform::ByteBuffer& data,
                                const e2e::E2EParseOptions& options) {
    if (data.size() < MIN_MESSAGE_SIZE) {
        return Result::MALFORMED_MESSAGE;
    }

    size_t offset = 0;

    if (offset + sizeof(uint32_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    uint32_t message_id_be = 0;
    std::memcpy(&message_id_be, &data[offset], sizeof(uint32_t));
    message_id_ = MessageId::from_uint32(someip_ntohl(message_id_be));
    offset += sizeof(uint32_t);

    if (offset + sizeof(uint32_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    uint32_t length_be = 0;
    std::memcpy(&length_be, &data[offset], sizeof(uint32_t));
    length_ = someip_ntohl(length_be);
    offset += sizeof(uint32_t);

    if (offset + sizeof(uint32_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    uint32_t request_id_be = 0;
    std::memcpy(&request_id_be, &data[offset], sizeof(uint32_t));
    request_id_ = RequestId::from_uint32(someip_ntohl(request_id_be));
    offset += sizeof(uint32_t);

    if (offset + sizeof(uint8_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    protocol_version_ = data[offset++];

    if (offset + sizeof(uint8_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    interface_version_ = data[offset++];

    if (offset + sizeof(uint8_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    message_type_ = static_cast<MessageType>(data[offset++]);

    if (offset + sizeof(uint8_t) > data.size()) {
        return Result::MALFORMED_MESSAGE;
    }
    return_code_ = static_cast<ReturnCode>(data[offset++]);

    // E2E headers are NOT auto-detected from wire bytes — heuristic detection
    // is unreliable and produces platform-dependent results. Offset and header
    // size come from E2EParseOptions (configuration). expect_e2e == true is
    // only the default layout: Offset 64 bits, 12-byte header at wire byte 16.
    reset_e2e();
    if (options.present) {
        size_t prefix_bytes = 0;
        Result const layout =
            e2e::check_e2e_layout(options.offset_bits, options.header_size, prefix_bytes);
        if (layout != Result::SUCCESS) {
            return layout;
        }
        const size_t header_index = e2e::e2e_header_wire_index(options.offset_bits);
        if (data.size() < header_index + options.header_size ||
            length_ < 8U + prefix_bytes + options.header_size) {
            return Result::MALFORMED_MESSAGE;
        }
        if (prefix_bytes > 0) {
            std::memcpy(e2e_prefix_bytes_.data(), data.data() + 16, prefix_bytes);
        }
        std::memcpy(e2e_header_bytes_.data(), data.data() + header_index, options.header_size);
        e2e_prefix_size_ = prefix_bytes;
        e2e_header_size_ = options.header_size;
        e2e_offset_bits_ = options.offset_bits;
        offset = header_index + options.header_size;
    }

    // Calculate expected payload size based on whether we found an E2E header
    if (length_ < 8) {
        return Result::MALFORMED_MESSAGE;
    }
    size_t const e2e_size = e2e_on_wire_size();
    size_t const expected_payload_size = length_ - 8 - e2e_size;
    size_t const actual_payload_size = data.size() - offset;

    if (actual_payload_size != expected_payload_size) {
        return Result::MALFORMED_MESSAGE;
    }

    // Copy payload
    size_t const payload_len = data.size() - offset;
    payload_.resize(payload_len);
    if (payload_len > 0) {
        std::memcpy(payload_.data(), data.data() + offset, payload_len);
    }

    // Update timestamp
    update_timestamp();

    return validation_result();
}

/**
 * @brief Check if message is valid
 * @implements REQ_MSG_100, REQ_MSG_100_E01
 */
bool Message::is_valid() const { return validation_result() == Result::SUCCESS; }

/**
 * @brief Validate Service ID according to SOME/IP specification
 * @implements REQ_MSG_004, REQ_MSG_005
 * @implements REQ_MSG_004_E01, REQ_MSG_004_E02
 */
bool Message::has_valid_service_id() const { return get_service_id() != 0x0000; }

/**
 * @brief Validate Method ID according to SOME/IP specification
 * @implements REQ_MSG_006, REQ_MSG_007, REQ_MSG_008
 */
bool Message::has_valid_method_id() const {
    uint16_t const method_id = get_method_id();

    // REQ_MSG_008: Reserved Method ID 0xFFFF is invalid
    // REQ_MSG_006: Method IDs for methods (0x0001-0x7FFF) are valid
    // REQ_MSG_007: Method IDs for events (0x8001-0x8FFF) are valid
    // Allow 0x0000 for default/uninitialized messages
    return method_id != 0xFFFF;
}

/**
 * @brief Validate Message ID components
 * @implements REQ_MSG_002, REQ_MSG_003
 */
bool Message::has_valid_message_id() const { return has_valid_service_id() && has_valid_method_id(); }

/**
 * @brief Validate length field
 * @implements REQ_MSG_012, REQ_MSG_015
 * @implements REQ_MSG_012_E02
 */
bool Message::has_valid_length() const {
    // REQ_MSG_012: Minimum length value
    // REQ_MSG_015: Length must be at least minimum header size
    // Additional validation happens in has_valid_header()
    return length_ >= 8;
}

/**
 * @brief Validate Client ID
 * @implements REQ_MSG_025
 */
bool Message::has_valid_client_id() const {
    [[maybe_unused]] uint16_t const client_id = get_client_id();

    // REQ_MSG_025: Client ID 0 is reserved for SD
    // But allow it for default/uninitialized messages
    return true;  // Allow all client IDs for now
}

/**
 * @brief Validate Session ID
 * @implements REQ_MSG_023, REQ_MSG_024
 * @implements REQ_MSG_024_E01, REQ_MSG_024_E02
 */
bool Message::has_valid_session_id() const {
    [[maybe_unused]] uint16_t const session_id = get_session_id();

    // REQ_MSG_023: Session ID 0 is disabled session handling
    // This is valid but indicates no session management

    // REQ_MSG_024: Session ID wrap-around handling
    // Session IDs are 16-bit and can wrap around, this is normal

    return true;  // All session IDs are technically valid
}

/**
 * @brief Validate Request ID components
 * @implements REQ_MSG_021, REQ_MSG_022, REQ_MSG_041
 */
bool Message::has_valid_request_id() const { return has_valid_client_id() && has_valid_session_id(); }

/**
 * @brief Validate message type according to SOME/IP specification
 * @implements REQ_MSG_042, REQ_MSG_042_E01
 * @implements REQ_MSG_051, REQ_MSG_052, REQ_MSG_053, REQ_MSG_053_E01, REQ_MSG_054, REQ_MSG_054_E01, REQ_MSG_055
 * @implements REQ_MSG_056, REQ_MSG_057, REQ_MSG_058, REQ_MSG_059
 * @implements REQ_MSG_060_TP, REQ_MSG_061_TP, REQ_MSG_062_TP, REQ_MSG_060_TP_RESPONSE
 * @implements REQ_MSG_063
 * @satisfies feat_req_someip_761
 */
bool Message::has_valid_message_type() const {
    // Unknown means unknown after masking TP flag bit 5 (REQ_MSG_063).
    // 0xA0 (RESPONSE|TP) and 0xA1 (ERROR|TP) are valid, not unknown.
    switch (without_tp_flag(message_type_)) {
        case MessageType::REQUEST:            // REQ_MSG_051, TP 0x20
        case MessageType::REQUEST_NO_RETURN:  // REQ_MSG_052, TP 0x21
        case MessageType::NOTIFICATION:       // REQ_MSG_053, TP 0x22
        case MessageType::REQUEST_ACK:        // REQ_MSG_057, TP 0x60
        case MessageType::RESPONSE:           // REQ_MSG_054, TP 0xA0
        case MessageType::ERROR:              // REQ_MSG_055, TP 0xA1
        case MessageType::RESPONSE_ACK:       // REQ_MSG_058, TP 0xE0
        case MessageType::ERROR_ACK:          // REQ_MSG_059, TP 0xE1
            return true;
        default:
            return false;
    }
}

/**
 * @brief Check if message has TP flag set
 * @implements REQ_MSG_056, REQ_MSG_060_TP, REQ_MSG_061_TP, REQ_MSG_062_TP
 */
bool Message::has_tp_flag() const { return someip::uses_tp(message_type_); }

/**
 * @brief Validate message header fields
 * @implements REQ_MSG_031, REQ_MSG_032_E01
 * @implements REQ_MSG_063, REQ_MSG_064, REQ_MSG_063_E01, REQ_MSG_063_E02
 * @implements REQ_MSG_072, REQ_MSG_072_E01
 * @implements REQ_MSG_041, REQ_MSG_090_E01, REQ_MSG_093
 * @implements REQ_MSG_150
 * @implements REQ_COMPAT_001, REQ_COMPAT_001_E01, REQ_COMPAT_002, REQ_COMPAT_003_E01, REQ_COMPAT_004
 * @implements REQ_COMPAT_005, REQ_COMPAT_010, REQ_COMPAT_010_E01, REQ_COMPAT_011
 * @implements REQ_COMPAT_020, REQ_COMPAT_020_E01, REQ_COMPAT_021, REQ_COMPAT_022, REQ_COMPAT_023, REQ_COMPAT_024
 * @satisfies feat_req_someip_92, feat_req_someip_100, feat_req_someip_103, feat_req_someip_278
 */
bool Message::has_valid_header() const { return header_validation_result() == Result::SUCCESS; }

Result Message::validation_result() const {
    Result const header = header_validation_result();
    if (header != Result::SUCCESS) {
        return header;
    }
    if (!has_valid_payload()) {
        return Result::BUFFER_OVERFLOW;
    }
    return Result::SUCCESS;
}

Result Message::header_validation_result() const {
    // Check Message ID components (REQ_MSG_002-008)
    if (!has_valid_service_id()) {
        return Result::INVALID_SERVICE_ID;
    }

    if (!has_valid_method_id()) {
        return Result::INVALID_METHOD_ID;
    }

    // Check Request ID components (REQ_MSG_021-025)
    if (!has_valid_request_id()) {
        return Result::INVALID_MESSAGE;
    }

    // Check length field (REQ_MSG_012-015)
    if (!has_valid_length()) {
        return Result::MALFORMED_MESSAGE;
    }

    // Check message type (REQ_MSG_051-059)
    if (!has_valid_message_type()) {
        return Result::INVALID_MESSAGE_TYPE;
    }

    // Protocol Version is stored as received. A value other than 0x01 is not a
    // deserialize failure: vsomeip's header deserializer accepts the byte, and
    // the request and service-discovery paths apply the same decision vsomeip
    // does (REQ_MSG_031, REQ_MSG_032_E01). Interface Version is the service
    // major (feat_req_someip_92 / REQ_MSG_041): any uint8_t is valid at the
    // header layer. RPC/application code validates per service.

    // SD SOME/IP wrappers (service 0xFFFF, method 0x8100) keep Interface Version 0x01.
    if (get_service_id() == SOMEIP_SD_SERVICE_ID && get_method_id() == SOMEIP_SD_METHOD_ID &&
        interface_version_ != SOMEIP_SD_INTERFACE_VERSION) {
        return Result::INVALID_INTERFACE_VERSION;
    }

    // Check length consistency (Request ID through end, including E2E prefix and header)
    size_t const e2e_size = e2e_on_wire_size();
    const auto expected_length = static_cast<uint32_t>(8 + e2e_size + payload_.size());
    if (length_ != expected_length) {
        return Result::MALFORMED_MESSAGE;
    }

    // REQ_MSG_053_E01: NOTIFICATION / TP_NOTIFICATION must carry return code E_OK
    if ((message_type_ == MessageType::NOTIFICATION ||
         message_type_ == MessageType::TP_NOTIFICATION) &&
        return_code_ != ReturnCode::E_OK) {
        return Result::INVALID_MESSAGE;
    }

    // Check return code validity
    switch (return_code_) {
        case ReturnCode::E_OK:
        case ReturnCode::E_NOT_OK:
        case ReturnCode::E_UNKNOWN_SERVICE:
        case ReturnCode::E_UNKNOWN_METHOD:
        case ReturnCode::E_NOT_READY:
        case ReturnCode::E_NOT_REACHABLE:
        case ReturnCode::E_TIMEOUT:
        case ReturnCode::E_WRONG_PROTOCOL_VERSION:
        case ReturnCode::E_WRONG_INTERFACE_VERSION:
        case ReturnCode::E_MALFORMED_MESSAGE:
        case ReturnCode::E_WRONG_MESSAGE_TYPE:
        case ReturnCode::E_E2E_REPEATED:
        case ReturnCode::E_E2E_WRONG_SEQUENCE:
        case ReturnCode::E_E2E:
        case ReturnCode::E_E2E_NOT_AVAILABLE:
        case ReturnCode::E_E2E_NO_NEW_DATA:
            break;
        default:
            return Result::INVALID_MESSAGE;
    }

    return Result::SUCCESS;
}

/**
 * @brief Validate message payload
 * @implements REQ_MSG_013
 * @satisfies feat_req_someiptp_760
 */
bool Message::has_valid_payload() const {
    // Payload plus the 8 Length-covered header bytes and any E2E region must
    // still fit in the 32-bit Length field. Static builds also enforce
    // SOMEIP_MAX_TCP_PAYLOAD_SIZE via MAX_TCP_PAYLOAD_SIZE.
    if (payload_.size() > MAX_TCP_PAYLOAD_SIZE) {
        return false;
    }
    const uint64_t counted = static_cast<uint64_t>(8) +
                             static_cast<uint64_t>(e2e_on_wire_size()) +
                             static_cast<uint64_t>(payload_.size());
    return counted <= 0xFFFFFFFFULL;
}

/**
 * @brief Update length field based on payload and E2E header size
 * @implements REQ_MSG_011
 * @satisfies feat_req_someip_67
 */
void Message::update_length() {
    // SOME/IP length field contains length from client_id to end of message
    // client_id(2) + session_id(2) + protocol_version(1) + interface_version(1) +
    // message_type(1) + return_code(1) + unprotected prefix + e2e header + payload
    length_ = static_cast<uint32_t>(8 + e2e_on_wire_size() + payload_.size());
}

void Message::copy_e2e_from(const Message& other) {
    e2e_offset_bits_ = other.e2e_offset_bits_;
    e2e_header_size_ = other.e2e_header_size_;
    e2e_prefix_size_ = other.e2e_prefix_size_;
    if (other.e2e_header_size_ > 0) {
        std::memcpy(e2e_header_bytes_.data(), other.e2e_header_bytes_.data(),
                    other.e2e_header_size_);
    }
    if (other.e2e_prefix_size_ > 0) {
        std::memcpy(e2e_prefix_bytes_.data(), other.e2e_prefix_bytes_.data(),
                    other.e2e_prefix_size_);
    }
}

void Message::reset_e2e() {
    e2e_offset_bits_ = e2e::E2EConfig::DEFAULT_OFFSET_BITS;
    e2e_header_size_ = 0;
    e2e_prefix_size_ = 0;
}

void Message::set_e2e_header(const e2e::E2EHeader& header) {
    header.write_to(e2e_header_bytes_.data());
    e2e_header_size_ = e2e::E2EHeader::get_header_size();
    e2e_prefix_size_ = 0;
    e2e_offset_bits_ = e2e::E2EConfig::DEFAULT_OFFSET_BITS;
    update_length();
}

std::optional<e2e::E2EHeader> Message::get_e2e_header() const {
    if (e2e_header_size_ != e2e::E2EHeader::get_header_size()) {
        return std::nullopt;
    }
    e2e::E2EHeader header;
    if (!header.read_from(e2e_header_bytes_.data(), e2e_header_size_)) {
        return std::nullopt;
    }
    return header;
}

void Message::clear_e2e_header() {
    reset_e2e();
    update_length();
}

Result Message::set_e2e_unprotected_prefix(uint32_t offset_bits, const uint8_t* data, size_t size) {
    if (offset_bits < e2e::E2EConfig::DEFAULT_OFFSET_BITS || (offset_bits % 8U) != 0U) {
        return Result::INVALID_ARGUMENT;
    }
    const auto expected =
        static_cast<size_t>(offset_bits - e2e::E2EConfig::DEFAULT_OFFSET_BITS) / 8U;
    if (expected > e2e::MAX_E2E_PREFIX_SIZE) {
        return Result::NOT_IMPLEMENTED;
    }
    if (size != expected || (size > 0 && data == nullptr)) {
        return Result::INVALID_ARGUMENT;
    }
    if (size > 0) {
        // memmove: the caller may pass this message's own prefix storage.
        std::memmove(e2e_prefix_bytes_.data(), data, size);
    }
    e2e_prefix_size_ = size;
    e2e_offset_bits_ = offset_bits;
    if (e2e_header_size_ > 0) {
        update_length();
    }
    return Result::SUCCESS;
}

Result Message::set_e2e_profile_bytes(uint32_t offset_bits, const uint8_t* header,
                                      size_t header_size, const uint8_t* prefix, size_t prefix_size) {
    size_t expected_prefix = 0;
    Result const layout = e2e::check_e2e_layout(offset_bits, header_size, expected_prefix);
    if (layout != Result::SUCCESS) {
        return layout;
    }
    if (prefix_size != expected_prefix || header == nullptr ||
        (prefix_size > 0 && prefix == nullptr)) {
        return Result::INVALID_ARGUMENT;
    }

    // Copy through locals so a caller may pass this message's own prefix storage.
    std::array<uint8_t, e2e::MAX_E2E_HEADER_SIZE> header_tmp{};
    std::array<uint8_t, e2e::MAX_E2E_PREFIX_SIZE> prefix_tmp{};
    std::memcpy(header_tmp.data(), header, header_size);
    if (prefix_size > 0) {
        std::memcpy(prefix_tmp.data(), prefix, prefix_size);
    }
    std::memcpy(e2e_header_bytes_.data(), header_tmp.data(), header_size);
    if (prefix_size > 0) {
        std::memcpy(e2e_prefix_bytes_.data(), prefix_tmp.data(), prefix_size);
    }
    e2e_header_size_ = header_size;
    e2e_prefix_size_ = prefix_size;
    e2e_offset_bits_ = offset_bits;
    update_length();
    return Result::SUCCESS;
}

std::string Message::to_string() const {
    std::stringstream ss;
    ss << "Message{"
       << "service_id=0x" << std::hex << std::setw(4) << std::setfill('0') << get_service_id()
       << ", method_id=0x" << std::hex << std::setw(4) << std::setfill('0') << get_method_id()
       << ", client_id=0x" << std::hex << std::setw(4) << std::setfill('0') << get_client_id()
       << ", session_id=0x" << std::hex << std::setw(4) << std::setfill('0') << get_session_id()
       << ", type=" << someip::to_string(message_type_)
       << ", return_code=" << someip::to_string(return_code_) << ", length=" << std::dec << length_
       << ", payload_size=" << payload_.size() << "}";

    return ss.str();
}

// NOLINTEND(misc-include-cleaner)

// NOLINTBEGIN(misc-include-cleaner) - memory_order_* from <atomic>, release_message from
// memory_impl.h

void intrusive_ptr_add_ref(const Message* p) {
    if (p != nullptr) {
        [[maybe_unused]] auto prev = p->ref_count_.fetch_add(1, std::memory_order_relaxed);
        assert(prev < UINT16_MAX && "ref_count_ saturated — likely a reference leak");
    }
}

void intrusive_ptr_release(const Message* p) {
    if (p != nullptr && p->ref_count_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        platform::release_message(
            const_cast<Message*>(p));  // NOLINT(cppcoreguidelines-pro-type-const-cast)
    }
}

// NOLINTEND(misc-include-cleaner)

}  // namespace someip
