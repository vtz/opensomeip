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

#include "sd/sd_message.h"

#include "sd/sd_types.h"
// NOLINTNEXTLINE(misc-include-cleaner) - someip_hton*/someip_ntoh* macros from byteorder_impl.h
#include "platform/byteorder.h"
// NOLINTNEXTLINE(misc-include-cleaner) - someip_inet_*/AF_INET/in_addr via net_impl.h
#include "platform/net.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <utility>
#include <variant>

namespace someip::sd {

// NOLINTBEGIN(misc-include-cleaner) - someip_hton*/someip_ntoh*/someip_inet_*/AF_INET/in_addr/
// INET_ADDRSTRLEN are macros and types from platform/byteorder.h and platform/net.h that
// misc-include-cleaner cannot trace through the abstraction layer.

/**
 * @brief Service Discovery message serialization
 * @satisfies feat_req_someipsd_300
 * @satisfies feat_req_someipsd_301
 */

// SdEntry serialization/deserialization
/** @implements REQ_ARCH_001, REQ_SD_001, REQ_SD_002, REQ_SD_003, REQ_SD_004, REQ_SD_005, REQ_SD_006, REQ_SD_007, REQ_SD_010, REQ_SD_011, REQ_SD_012, REQ_SD_013, REQ_SD_014, REQ_SD_020, REQ_SD_021, REQ_SD_022, REQ_SD_023, REQ_SD_024, REQ_SD_025, REQ_SD_026, REQ_SD_030, REQ_SD_031, REQ_SD_032, REQ_SD_033, REQ_SD_034, REQ_SD_035 */
platform::ByteBuffer SdEntry::serialize() const {
    platform::ByteBuffer data;
    data.reserve(16);  // SD entry is exactly 16 bytes per SOME/IP-SD spec

    // Byte 0: Type
    data.push_back(static_cast<uint8_t>(type_));

    // Byte 1: Index 1st options run
    data.push_back(index1_);

    // Byte 2: Index 2nd options run
    data.push_back(index2_);

    // Byte 3: #Opt1 (upper 4 bits) | #Opt2 (lower 4 bits)
    data.push_back(static_cast<uint8_t>((static_cast<uint32_t>(num_opts1_) << 4U) |
                                        (static_cast<uint32_t>(num_opts2_) & 0x0FU)));

    // Bytes 4-5: Service ID — derived classes override
    data.push_back(0);
    data.push_back(0);

    // Bytes 6-7: Instance ID — derived classes override
    data.push_back(0);
    data.push_back(0);

    // Byte 8: Major Version — derived classes override
    data.push_back(0);

    // Bytes 9-11: TTL (24-bit)
    data.push_back(static_cast<uint8_t>((ttl_ >> 16U) & 0xFFU));
    data.push_back(static_cast<uint8_t>((ttl_ >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(ttl_ & 0xFFU));

    // Bytes 12-15: Minor Version or EventGroup fields — derived classes override
    data.push_back(0);
    data.push_back(0);
    data.push_back(0);
    data.push_back(0);

    return data;
}

/** @implements REQ_SD_001_E01, REQ_SD_001_E02, REQ_SD_010_E01, REQ_SD_010_E02, REQ_SD_020_E01, REQ_SD_020_E02, REQ_SD_021_E01, REQ_SD_022_E01 */
bool SdEntry::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (offset + 16 > data.size()) {
        return false;
    }

    type_ = static_cast<EntryType>(data[offset++]);   // byte 0
    index1_ = data[offset++];                          // byte 1
    index2_ = data[offset++];                          // byte 2
    const uint8_t opts_byte = data[offset++];          // byte 3
    num_opts1_ = static_cast<uint8_t>((static_cast<uint32_t>(opts_byte) >> 4U) & 0x0FU);
    num_opts2_ = static_cast<uint8_t>(static_cast<uint32_t>(opts_byte) & 0x0FU);

    // Bytes 4-15 handled by derived classes
    return true;
}

// ServiceEntry implementation
/** @implements REQ_SD_040, REQ_SD_041, REQ_SD_042, REQ_SD_043, REQ_SD_044, REQ_SD_045, REQ_SD_046, REQ_SD_050, REQ_SD_051, REQ_SD_052, REQ_SD_053, REQ_SD_054, REQ_SD_055, REQ_SD_056 */
platform::ByteBuffer ServiceEntry::serialize() const {
    platform::ByteBuffer data = SdEntry::serialize();

    // Bytes 4-5: Service ID
    data[4] = static_cast<uint8_t>((static_cast<uint32_t>(service_id_) >> 8U) & 0xFFU);
    data[5] = static_cast<uint8_t>(service_id_ & 0xFFU);

    // Bytes 6-7: Instance ID
    data[6] = static_cast<uint8_t>((static_cast<uint32_t>(instance_id_) >> 8U) & 0xFFU);
    data[7] = static_cast<uint8_t>(instance_id_ & 0xFFU);

    // Byte 8: Major Version
    data[8] = major_version_;

    // Bytes 12-15: Minor Version (32-bit per SOME/IP-SD spec)
    data[12] = static_cast<uint8_t>((minor_version_ >> 24U) & 0xFFU);
    data[13] = static_cast<uint8_t>((minor_version_ >> 16U) & 0xFFU);
    data[14] = static_cast<uint8_t>((minor_version_ >> 8U) & 0xFFU);
    data[15] = static_cast<uint8_t>(minor_version_ & 0xFFU);

    return data;
}

/** @implements REQ_SD_040_E01, REQ_SD_041_E01, REQ_SD_044_E01, REQ_SD_050_E01, REQ_SD_052_E01 */
bool ServiceEntry::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdEntry::deserialize(data, offset)) {
        return false;
    }

    if (offset + 12 > data.size()) {
        return false;
    }

    // SdEntry::deserialize consumed bytes 0-4 (type, idx1, idx2, opts, skip).
    // We're now at byte 5 within the 16-byte entry.
    service_id_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset]) << 8U) |
                                        static_cast<uint32_t>(data[offset + 1]));
    instance_id_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset + 2]) << 8U) |
                                         static_cast<uint32_t>(data[offset + 3]));
    major_version_ = data[offset + 4];
    ttl_ = (static_cast<uint32_t>(data[offset + 5]) << 16U) | (static_cast<uint32_t>(data[offset + 6]) << 8U) |
           static_cast<uint32_t>(data[offset + 7]);
    minor_version_ = (static_cast<uint32_t>(data[offset + 8]) << 24U) |
                     (static_cast<uint32_t>(data[offset + 9]) << 16U) |
                     (static_cast<uint32_t>(data[offset + 10]) << 8U) |
                     static_cast<uint32_t>(data[offset + 11]);

    offset += 12;
    return true;
}

// EventGroupEntry implementation
/** @implements REQ_SD_060, REQ_SD_061, REQ_SD_062, REQ_SD_063, REQ_SD_064, REQ_SD_065, REQ_SD_066, REQ_SD_071, REQ_SD_072, REQ_SD_073, REQ_SD_075, REQ_SD_076, REQ_SD_077 */
platform::ByteBuffer EventGroupEntry::serialize() const {
    platform::ByteBuffer data = SdEntry::serialize();

    // Bytes 4-5: Service ID
    data[4] = static_cast<uint8_t>((static_cast<uint32_t>(service_id_) >> 8U) & 0xFFU);
    data[5] = static_cast<uint8_t>(service_id_ & 0xFFU);

    // Bytes 6-7: Instance ID
    data[6] = static_cast<uint8_t>((static_cast<uint32_t>(instance_id_) >> 8U) & 0xFFU);
    data[7] = static_cast<uint8_t>(instance_id_ & 0xFFU);

    // Byte 8: Major Version
    data[8] = major_version_;

    // Bytes 12-13: reserved (12 bit) + counter (4 bit), big-endian
    const auto packed = static_cast<uint16_t>(
        (static_cast<uint32_t>(reserved_12bit_ & 0x0FFFU) << 4U) |
        (static_cast<uint32_t>(counter_) & 0x0FU));
    data[12] = static_cast<uint8_t>((static_cast<uint32_t>(packed) >> 8U) & 0xFFU);
    data[13] = static_cast<uint8_t>(static_cast<uint32_t>(packed) & 0xFFU);

    // Bytes 14-15: EventGroup ID
    data[14] = static_cast<uint8_t>((static_cast<uint32_t>(eventgroup_id_) >> 8U) & 0xFFU);
    data[15] = static_cast<uint8_t>(eventgroup_id_ & 0xFFU);

    return data;
}

/** @implements REQ_SD_060_E01, REQ_SD_060_E02, REQ_SD_061_E01, REQ_SD_062_E01, REQ_SD_064_E01, REQ_SD_070_E01, REQ_SD_075_E01 */
bool EventGroupEntry::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdEntry::deserialize(data, offset)) {
        return false;
    }

    if (offset + 12 > data.size()) {
        return false;
    }

    service_id_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset]) << 8U) |
                                        static_cast<uint32_t>(data[offset + 1]));
    instance_id_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset + 2]) << 8U) |
                                         static_cast<uint32_t>(data[offset + 3]));
    major_version_ = data[offset + 4];
    ttl_ = (static_cast<uint32_t>(data[offset + 5]) << 16U) | (static_cast<uint32_t>(data[offset + 6]) << 8U) |
           static_cast<uint32_t>(data[offset + 7]);
    const auto packed = static_cast<uint16_t>(
        (static_cast<uint32_t>(data[offset + 8]) << 8U) |
        static_cast<uint32_t>(data[offset + 9]));
    reserved_12bit_ = static_cast<uint16_t>((static_cast<uint32_t>(packed) >> 4U) & 0x0FFFU);
    counter_ = static_cast<uint8_t>(static_cast<uint32_t>(packed) & 0x0FU);
    eventgroup_id_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset + 10]) << 8U) |
                                           static_cast<uint32_t>(data[offset + 11]));

    offset += 12;
    return true;
}

// SdOption serialization/deserialization
platform::ByteBuffer SdOption::serialize() const {
    platform::ByteBuffer data;

    // Length (2 bytes)
    data.push_back(static_cast<uint8_t>((static_cast<uint32_t>(length_) >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(length_ & 0xFFU));

    // Type (1 byte)
    data.push_back(static_cast<uint8_t>(type_));

    // Reserved (1 byte)
    data.push_back(0);

    return data;
}

bool SdOption::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (offset + 4 > data.size()) {
        return false;
    }

    length_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset]) << 8U) |
                                    static_cast<uint32_t>(data[offset + 1]));
    offset += 2;

    type_ = static_cast<OptionType>(data[offset++]);
    offset++;  // Skip reserved byte

    return true;
}

// IPv4EndpointOption implementation
/** @implements REQ_SD_120 */
platform::ByteBuffer IPv4EndpointOption::serialize() const {
    platform::ByteBuffer data = SdOption::serialize();

    // IPv4 Address (4 bytes, network byte order on the wire)
    // ipv4_address_ stores addr.s_addr (NBO in memory); convert to host order
    // so that MSB-first shifts produce correct NBO wire bytes.
    uint32_t const host_addr = someip_ntohl(ipv4_address_);
    data.push_back(static_cast<uint8_t>((host_addr >> 24U) & 0xFFU));
    data.push_back(static_cast<uint8_t>((host_addr >> 16U) & 0xFFU));
    data.push_back(static_cast<uint8_t>((host_addr >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(host_addr & 0xFFU));

    // Reserved (1 byte)
    data.push_back(0);

    // Protocol (1 byte)
    data.push_back(protocol_);

    // Port (2 bytes) — shifts produce big-endian (NBO) wire bytes directly
    data.push_back(static_cast<uint8_t>((static_cast<uint32_t>(port_) >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(port_ & 0xFFU));

    // Length covers everything except Length(2) and Type(1) fields:
    // Reserved(1) + IPv4(4) + Reserved(1) + Proto(1) + Port(2) = 9
    uint16_t const length = 9;
    data[0] = static_cast<uint8_t>((static_cast<uint32_t>(length) >> 8U) & 0xFFU);
    data[1] = static_cast<uint8_t>(length & 0xFFU);

    return data;
}

/** @implements REQ_SD_064_E01 */
bool IPv4EndpointOption::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdOption::deserialize(data, offset)) {
        return false;
    }

    if (length_ != 9) {
        return false;
    }

    constexpr size_t payload_bytes = 8;
    if (offset + payload_bytes > data.size()) {
        return false;
    }

    // IPv4 Address (4 wire bytes in NBO → host-order uint32 → s_addr via htonl)
    uint32_t const host_addr =
        (static_cast<uint32_t>(data[offset]) << 24U) |
        (static_cast<uint32_t>(data[offset + 1]) << 16U) |
        (static_cast<uint32_t>(data[offset + 2]) << 8U) |
        static_cast<uint32_t>(data[offset + 3]);
    ipv4_address_ = someip_htonl(host_addr);
    offset += 4;

    // Validate IP address (REQ_SD_064_E01)
    if (ipv4_address_ == 0 || ipv4_address_ == 0xFFFFFFFFU) {
        std::cout << "Warning: Invalid IP address in endpoint option: "
                  << ((ipv4_address_ >> 24U) & 0xFFU) << "."
                  << ((ipv4_address_ >> 16U) & 0xFFU) << "."
                  << ((ipv4_address_ >> 8U) & 0xFFU) << "."
                  << (ipv4_address_ & 0xFFU) << '\n';
        // Continue processing despite invalid address
    }

    // Skip reserved byte
    offset++;

    // Protocol (1 byte)
    protocol_ = data[offset++];

    // Port (2 bytes) — shifts reconstruct host-order value directly from NBO wire bytes
    port_ = static_cast<uint16_t>((static_cast<uint32_t>(data[offset]) << 8U) |
                                  static_cast<uint32_t>(data[offset + 1]));
    offset += 2;

    return true;
}

void IPv4EndpointOption::set_ipv4_address_from_string(const platform::String<>& ip_address) {
    struct in_addr addr{};
    if (someip_inet_pton(AF_INET, ip_address.c_str(), &addr) == 1) {
        ipv4_address_ = addr.s_addr;
    } else {
        ipv4_address_ = 0;
    }
}

platform::String<> IPv4EndpointOption::get_ipv4_address_string() const {
    std::array<char, INET_ADDRSTRLEN> buffer{};
    struct in_addr addr{};
    addr.s_addr = ipv4_address_;  // Already in network byte order
    someip_inet_ntop(AF_INET, &addr, buffer.data(), buffer.size());
    return platform::String<>(buffer.data());
}

// IPv4MulticastOption implementation
/** @implements REQ_SD_132, REQ_SD_160 */
platform::ByteBuffer IPv4MulticastOption::serialize() const {
    platform::ByteBuffer data = SdOption::serialize();

    // IPv4 Address (4 bytes, NBO on wire)
    uint32_t const host_addr = someip_ntohl(ipv4_address_);
    data.push_back(static_cast<uint8_t>((host_addr >> 24U) & 0xFFU));
    data.push_back(static_cast<uint8_t>((host_addr >> 16U) & 0xFFU));
    data.push_back(static_cast<uint8_t>((host_addr >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(host_addr & 0xFFU));

    // Reserved (1 byte)
    data.push_back(0);

    // Protocol (1 byte)
    data.push_back(protocol_);

    // Port (2 bytes) — shifts produce big-endian (NBO) wire bytes directly
    data.push_back(static_cast<uint8_t>((static_cast<uint32_t>(port_) >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(port_ & 0xFFU));

    // Length covers everything except Length(2) and Type(1):
    // Reserved(1) + IPv4(4) + Reserved(1) + Proto(1) + Port(2) = 9
    uint16_t const length = 9;
    data[0] = static_cast<uint8_t>((static_cast<uint32_t>(length) >> 8U) & 0xFFU);
    data[1] = static_cast<uint8_t>(length & 0xFFU);

    return data;
}

/** @implements REQ_SD_064_E01 */
bool IPv4MulticastOption::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdOption::deserialize(data, offset)) {
        return false;
    }

    if (length_ != 9) {
        return false;
    }

    constexpr size_t payload_bytes = 8;
    if (offset + payload_bytes > data.size()) {
        return false;
    }

    uint32_t const host_addr =
        (static_cast<uint32_t>(data[offset]) << 24U) |
        (static_cast<uint32_t>(data[offset + 1]) << 16U) |
        (static_cast<uint32_t>(data[offset + 2]) << 8U) |
        static_cast<uint32_t>(data[offset + 3]);
    ipv4_address_ = someip_htonl(host_addr);
    offset += 4;

    // Validate IP address (REQ_SD_064_E01)
    if (ipv4_address_ == 0 || ipv4_address_ == 0xFFFFFFFFU) {
        std::cout << "Warning: Invalid IP address in multicast option: "
                  << ((host_addr >> 24U) & 0xFFU) << "."
                  << ((host_addr >> 16U) & 0xFFU) << "."
                  << ((host_addr >> 8U) & 0xFFU) << "."
                  << (host_addr & 0xFFU) << '\n';
    }

    // Skip reserved byte
    offset++;

    // Protocol (1 byte)
    protocol_ = data[offset++];

    // Port (2 bytes) — shifts reconstruct host-order value from NBO wire bytes
    port_ = static_cast<uint16_t>(
        (static_cast<uint32_t>(data[offset]) << 8U) |
        static_cast<uint32_t>(data[offset + 1]));
    offset += 2;

    return true;
}

void IPv4MulticastOption::set_ipv4_address_from_string(const platform::String<>& ip_address) {
    struct in_addr addr{};
    if (someip_inet_pton(AF_INET, ip_address.c_str(), &addr) == 1) {
        ipv4_address_ = addr.s_addr;
    } else {
        ipv4_address_ = 0;
    }
}

platform::String<> IPv4MulticastOption::get_ipv4_address_string() const {
    std::array<char, INET_ADDRSTRLEN> buffer{};
    struct in_addr addr{};
    addr.s_addr = ipv4_address_;
    someip_inet_ntop(AF_INET, &addr, buffer.data(), buffer.size());
    return platform::String<>(buffer.data());
}

namespace {

constexpr uint16_t IPV6_OPTION_LENGTH = 0x0015;
constexpr size_t IPV6_ADDRESS_BYTES = 16;
constexpr size_t IPV6_OPTION_TAIL_BYTES = 20;  // address + reserved + proto + port

char hex_digit(uint8_t nibble) {
    nibble = static_cast<uint8_t>(nibble & 0x0FU);
    if (nibble < 10U) {
        return static_cast<char>(static_cast<unsigned>('0') + nibble);
    }
    return static_cast<char>(static_cast<unsigned>('a') + (nibble - 10U));
}

void append_ipv6_option_tail(platform::ByteBuffer& data,
                             const std::array<uint8_t, 16>& address,
                             uint8_t protocol,
                             uint16_t port) {
    for (uint8_t const byte : address) {
        data.push_back(byte);
    }
    data.push_back(0);  // reserved
    data.push_back(protocol);
    data.push_back(static_cast<uint8_t>((static_cast<uint32_t>(port) >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(port & 0xFFU));
    data[0] = static_cast<uint8_t>((static_cast<uint32_t>(IPV6_OPTION_LENGTH) >> 8U) & 0xFFU);
    data[1] = static_cast<uint8_t>(IPV6_OPTION_LENGTH & 0xFFU);
}

bool read_ipv6_option_tail(const platform::ByteBuffer& data, size_t& offset,
                           std::array<uint8_t, 16>& address,
                           uint8_t& protocol,
                           uint16_t& port) {
    if (offset + IPV6_OPTION_TAIL_BYTES > data.size()) {
        return false;
    }
    std::memcpy(address.data(), data.data() + offset, IPV6_ADDRESS_BYTES);
    offset += IPV6_ADDRESS_BYTES;
    offset++;  // reserved
    protocol = data[offset++];
    port = static_cast<uint16_t>((static_cast<uint32_t>(data[offset]) << 8U) |
                                 static_cast<uint32_t>(data[offset + 1]));
    offset += 2;
    return true;
}

int hex_value(char c)
{
    if (c >= '0' && c <= '9') {
        return static_cast<int>(c - '0');
    }
    if (c >= 'a' && c <= 'f') {
        return static_cast<int>(c - 'a') + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return static_cast<int>(c - 'A') + 10;
    }
    return -1;
}

bool parse_ipv6_text(const char* text, std::array<uint8_t, 16>& out)
{
    if (text == nullptr || text[0] == '\0') {
        return false;
    }
    std::array<uint16_t, 8> groups{};
    uint16_t* const stored = groups.data();
    size_t count = 0;
    int compress = -1;
    const char* p = text;
    if (p[0] == ':') {
        if (p[1] != ':') {
            return false;
        }
        compress = 0;
        p += 2;
        if (*p == '\0') {
            out.fill(0);
            return true;
        }
    }
    while (*p != '\0') {
        if (count >= groups.size() || hex_value(*p) < 0) {
            return false;
        }
        unsigned value = 0;
        int digits = 0;
        while (digits < 4 && hex_value(*p) >= 0) {
            value = (value << 4U) | static_cast<unsigned>(hex_value(*p));
            ++digits;
            ++p;
        }
        if (digits == 0 || hex_value(*p) >= 0) {
            return false;
        }
        *(stored + count) = static_cast<uint16_t>(value);
        ++count;
        if (*p == '\0') {
            break;
        }
        if (*p != ':') {
            return false;
        }
        ++p;
        if (*p == ':') {
            if (compress >= 0) {
                return false;
            }
            compress = static_cast<int>(count);
            ++p;
        }
        else if (*p == '\0') {
            return false;
        }
    }
    if (compress < 0) {
        if (count != groups.size()) {
            return false;
        }
    }
    else {
        if (count >= groups.size()) {
            return false;
        }
        std::array<uint16_t, 8> expanded{};
        uint16_t* const dest = expanded.data();
        const auto head = static_cast<size_t>(compress);
        const size_t tail = count - head;
        for (size_t i = 0; i < head; ++i) {
            *(dest + i) = *(stored + i);
        }
        for (size_t i = 0; i < tail; ++i) {
            *(dest + (groups.size() - tail) + i) = *(stored + head + i);
        }
        groups = expanded;
    }
    uint8_t* cursor = out.data();
    for (size_t i = 0; i < groups.size(); ++i) {
        const auto bits = static_cast<unsigned>(*(groups.data() + i));
        *cursor++ = static_cast<uint8_t>((bits >> 8U) & 0xFFU);
        *cursor++ = static_cast<uint8_t>(bits & 0xFFU);
    }
    return true;
}

platform::String<> format_ipv6_address(const std::array<uint8_t, 16>& address) {
    // Uncompressed 8-hextet form; codecs do not require AF_INET6.
    std::array<char, 40> buffer{};
    char* cursor{buffer.data()};
    const uint8_t* const bytes = address.data();
    for (size_t group = 0; group < 8; ++group) {
        if (group > 0) {
            *cursor++ = ':';
        }
        const uint8_t hi = bytes[group * 2];
        const uint8_t lo = bytes[(group * 2) + 1];
        const auto hi_u = static_cast<unsigned>(hi);
        const auto lo_u = static_cast<unsigned>(lo);
        *cursor++ = hex_digit(static_cast<uint8_t>((hi_u >> 4U) & 0x0FU));
        *cursor++ = hex_digit(static_cast<uint8_t>(hi_u & 0x0FU));
        *cursor++ = hex_digit(static_cast<uint8_t>((lo_u >> 4U) & 0x0FU));
        *cursor++ = hex_digit(static_cast<uint8_t>(lo_u & 0x0FU));
    }
    *cursor = '\0';
    return platform::String<>(buffer.data());
}

}  // namespace

platform::String<> canonical_ipv6_address(const platform::String<>& text)
{
    std::array<uint8_t, 16> raw{};
    if (!parse_ipv6_text(text.c_str(), raw)) {
        return text;
    }
    return format_ipv6_address(raw);
}

/** @implements REQ_SD_067, REQ_SD_068, REQ_SD_069, REQ_SD_070, REQ_SD_233
 *  @satisfies feat_req_someipsd_140, feat_req_someipsd_163, feat_req_someipsd_164 */
platform::ByteBuffer IPv6EndpointOption::serialize() const {
    platform::ByteBuffer data = SdOption::serialize();
    append_ipv6_option_tail(data, ipv6_address_, protocol_, port_);
    return data;
}

bool IPv6EndpointOption::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdOption::deserialize(data, offset)) {
        return false;
    }
    if (length_ != IPV6_OPTION_LENGTH) {
        return false;
    }
    return read_ipv6_option_tail(data, offset, ipv6_address_, protocol_, port_);
}

platform::String<> IPv6EndpointOption::get_ipv6_address_string() const {
    return format_ipv6_address(ipv6_address_);
}

/** @implements REQ_SD_074, REQ_SD_235
 *  @satisfies feat_req_someipsd_737, feat_req_someipsd_738, feat_req_someipsd_739,
 *             feat_req_someipsd_750 */
platform::ByteBuffer IPv6MulticastOption::serialize() const {
    platform::ByteBuffer data = SdOption::serialize();
    append_ipv6_option_tail(data, ipv6_address_, protocol_, port_);
    return data;
}

bool IPv6MulticastOption::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdOption::deserialize(data, offset)) {
        return false;
    }
    if (length_ != IPV6_OPTION_LENGTH) {
        return false;
    }
    return read_ipv6_option_tail(data, offset, ipv6_address_, protocol_, port_);
}

platform::String<> IPv6MulticastOption::get_ipv6_address_string() const {
    return format_ipv6_address(ipv6_address_);
}

// ConfigurationOption implementation
/** @implements REQ_SD_071, REQ_SD_072, REQ_SD_243 */
platform::ByteBuffer ConfigurationOption::serialize() const {
    platform::ByteBuffer data = SdOption::serialize();

    // Configuration string
    const auto* str_begin = reinterpret_cast<const uint8_t*>(config_string_.data());
    data.insert(data.end(), str_begin, str_begin + config_string_.size());

    // Length covers everything after Length(2) and Type(1) fields:
    // Reserved(1) + config_string = 1 + config_string_.size()
    const auto length = static_cast<uint16_t>(1 + config_string_.size());
    data[0] = static_cast<uint8_t>((static_cast<uint32_t>(length) >> 8U) & 0xFFU);
    data[1] = static_cast<uint8_t>(length & 0xFFU);

    return data;
}

/** @implements REQ_SD_236, REQ_SD_243 */
bool ConfigurationOption::deserialize(const platform::ByteBuffer& data, size_t& offset) {
    if (!SdOption::deserialize(data, offset)) {
        return false;
    }

    // length_ includes the Reserved byte (already consumed by SdOption::deserialize).
    // The actual config string length is length_ - 1.
    if (length_ < 1) {
        return false;
    }
    const uint16_t config_len = length_ - 1;

    if (offset + config_len > data.size()) {
        return false;
    }
    if (config_len > config_string_.max_size()) {
        return false;
    }

    // Extract configuration string
    const auto* str_start = reinterpret_cast<const char*>(data.data() + offset);
    config_string_.assign(str_start, str_start + static_cast<std::ptrdiff_t>(config_len));
    offset += config_len;

    return true;
}

// SdMessage implementation
bool SdMessage::add_entry(SdEntryStorage entry) {
    if (entries_.size() >= entries_.max_size()) {
        return false;
    }
    entries_.emplace_back(std::move(entry));
    return true;
}

bool SdMessage::add_option(SdOptionStorage option) {
    if (options_.size() >= options_.max_size()) {
        return false;
    }
    options_.emplace_back(std::move(option));
    return true;
}

uint32_t pick_initial_wait_ms(const SdConfig& config) {
    if (config.has_initial_delay_override) {
        return config.initial_delay_override_ms;
    }
    auto min_ms = static_cast<uint32_t>(std::max<long long>(0, config.initial_delay_min.count()));
    auto max_ms = static_cast<uint32_t>(std::max<long long>(0, config.initial_delay_max.count()));
    const auto compat_ms = static_cast<uint32_t>(std::max<long long>(0, config.initial_delay.count()));
    if (config.initial_delay != config.initial_delay_max) {
        max_ms = compat_ms;
    }
    if (min_ms > max_ms) {
        std::swap(min_ms, max_ms);
    }
    if (min_ms == max_ms) {
        return min_ms;
    }
    static thread_local uint32_t lcg_state = 0xA5A5A5A5U;
    lcg_state = lcg_state * 1664525U + 1013904223U;
    // Inclusive width is 2^32 when min is 0 and max is UINT32_MAX. A uint32
    // span wraps to 0 there, and modulo by zero is undefined.
    const uint64_t span = static_cast<uint64_t>(max_ms) - static_cast<uint64_t>(min_ms) + 1ULL;
    return min_ms + static_cast<uint32_t>(static_cast<uint64_t>(lcg_state) % span);
}

std::chrono::milliseconds sd_repetition_interval(const SdConfig& config, uint8_t repetition_index) {
    auto delay = config.repetition_base;
    const int multiplier = (config.repetition_multiplier == 0)
        ? 2
        : static_cast<int>(config.repetition_multiplier);
    for (uint8_t i = 0; i < repetition_index; ++i) {
        if (delay >= config.repetition_max) {
            return config.repetition_max;
        }
        if (multiplier > 1 && delay > config.repetition_max / multiplier) {
            return config.repetition_max;
        }
        delay *= multiplier;
    }
    if (delay > config.repetition_max) {
        delay = config.repetition_max;
    }
    return delay;
}

bool sd_repetition_phase_done(const SdConfig& config, uint8_t next_index) {
    return sd_repetition_interval(config, next_index) >= config.cyclic_offer;
}

/** @implements REQ_SD_200A, REQ_SD_200B, REQ_SD_200C, REQ_SD_201, REQ_SD_202, REQ_SD_261, REQ_SD_282, REQ_SD_291, REQ_SD_301, REQ_SD_302, REQ_SD_303, REQ_SD_320, REQ_SD_331
 *  @satisfies feat_req_someipsd_1187, feat_req_someipsd_1188 */
platform::ByteBuffer SdMessage::serialize() const {
    platform::ByteBuffer data;

    // Flags: keep Reboot, Unicast, and Explicit Initial Data Control.
    // Reserved bits 4-0 stay clear (REQ_SD_013).
    auto const flags_to_send = static_cast<uint8_t>(static_cast<uint32_t>(flags_) & 0xE0U);
    data.push_back(flags_to_send);

    // Reserved (3 bytes)
    data.push_back(static_cast<uint8_t>((reserved_ >> 16U) & 0xFFU));
    data.push_back(static_cast<uint8_t>((reserved_ >> 8U) & 0xFFU));
    data.push_back(static_cast<uint8_t>(reserved_ & 0xFFU));

    // Length of Entries Array (4 bytes) - placeholder
    const size_t entries_len_offset = data.size();
    data.push_back(0);
    data.push_back(0);
    data.push_back(0);
    data.push_back(0);

    // Entries Array
    const size_t entries_start = data.size();
    for (const auto& entry_var : entries_) {
        auto entry_data = std::visit([](const auto& e) { return e.serialize(); }, entry_var);
        if (entry_data.empty()) {
            return {};
        }
        data.insert(data.end(), entry_data.begin(), entry_data.end());
    }
    auto const entries_length = static_cast<uint32_t>(data.size() - entries_start);

    // Back-fill Length of Entries Array
    data[entries_len_offset]     = static_cast<uint8_t>((entries_length >> 24U) & 0xFFU);
    data[entries_len_offset + 1] = static_cast<uint8_t>((entries_length >> 16U) & 0xFFU);
    data[entries_len_offset + 2] = static_cast<uint8_t>((entries_length >> 8U) & 0xFFU);
    data[entries_len_offset + 3] = static_cast<uint8_t>(entries_length & 0xFFU);

    // Length of Options Array (4 bytes) - placeholder
    const size_t options_len_offset = data.size();
    data.push_back(0);
    data.push_back(0);
    data.push_back(0);
    data.push_back(0);

    // Options Array
    const size_t options_start = data.size();
    for (const auto& option_var : options_) {
        auto option_data = std::visit([](const auto& o) { return o.serialize(); }, option_var);
        if (option_data.empty()) {
            return {};
        }
        data.insert(data.end(), option_data.begin(), option_data.end());
    }
    auto const options_length = static_cast<uint32_t>(data.size() - options_start);

    // Back-fill Length of Options Array
    data[options_len_offset]     = static_cast<uint8_t>((options_length >> 24U) & 0xFFU);
    data[options_len_offset + 1] = static_cast<uint8_t>((options_length >> 16U) & 0xFFU);
    data[options_len_offset + 2] = static_cast<uint8_t>((options_length >> 8U) & 0xFFU);
    data[options_len_offset + 3] = static_cast<uint8_t>(options_length & 0xFFU);

    return data;
}

/** @implements REQ_SD_030_E01, REQ_SD_200A, REQ_SD_200B, REQ_SD_200C, REQ_SD_201, REQ_SD_202, REQ_SD_261, REQ_SD_282, REQ_SD_291, REQ_SD_301, REQ_SD_302, REQ_SD_303, REQ_SD_320 */
bool SdMessage::deserialize(const platform::ByteBuffer& data) {
    option_wire_index_valid_ = false;
    ipv4_sd_endpoint_wire_first_ = false;
    ipv4_sd_endpoint_wire_bits_.reset();
    ipv6_sd_endpoint_wire_first_ = false;
    ipv6_sd_endpoint_wire_bits_.reset();
    option_wire_indices_.clear();
    if (data.size() < 12) {
        return false;
    }

    size_t offset = 0;

    // Flags (1 byte) + Reserved (3 bytes)
    flags_ = data[offset++];
    reserved_ = (static_cast<uint32_t>(data[offset]) << 16U) | (static_cast<uint32_t>(data[offset + 1]) << 8U) |
              static_cast<uint32_t>(data[offset + 2]);
    offset += 3;

    // Length of Entries Array (4 bytes)
    const uint32_t entries_length = (static_cast<uint32_t>(data[offset]) << 24U) |
                                    (static_cast<uint32_t>(data[offset + 1]) << 16U) |
                                    (static_cast<uint32_t>(data[offset + 2]) << 8U) |
                                    static_cast<uint32_t>(data[offset + 3]);
    offset += 4;

    if (offset + entries_length > data.size()) {
        return false;
    }

    if (entries_length % 16 != 0) {
        return false;
    }

    // Parse entries (each entry is exactly 16 bytes)
    size_t const entries_end = offset + entries_length;
    while (offset + 16 <= entries_end) {
        const uint8_t raw_entry_type = data[offset];

        if (raw_entry_type == 0x00 || raw_entry_type == 0x01) {
            ServiceEntry entry;
            if (!entry.deserialize(data, offset)) {
                return false;
            }
            if (entries_.size() >= entries_.max_size()) {
                return false;
            }
            entries_.emplace_back(std::move(entry));
        } else if (raw_entry_type == 0x06 || raw_entry_type == 0x07) {
            EventGroupEntry entry;
            if (!entry.deserialize(data, offset)) {
                return false;
            }
            if (entries_.size() >= entries_.max_size()) {
                return false;
            }
            entries_.emplace_back(std::move(entry));
        } else {
            // Unknown entry types are skipped (16-byte entries) without failing
            // the whole message. Known types that fail deserialize still fail.
            offset += 16;
            continue;
        }
    }

    // Length of Options Array (4 bytes)
    if (offset + 4 > data.size()) {
        return true;  // no options section present
    }
    const uint32_t options_length = (static_cast<uint32_t>(data[offset]) << 24U) |
                                    (static_cast<uint32_t>(data[offset + 1]) << 16U) |
                                    (static_cast<uint32_t>(data[offset + 2]) << 8U) |
                                    static_cast<uint32_t>(data[offset + 3]);
    offset += 4;

    if (offset + options_length > data.size()) {
        return false;
    }

    // Parse options. Wire index counts every option, including ones that are
    // skipped, so a later 0x24 is not treated as the first option.
    option_wire_index_valid_ = true;
    size_t const options_end = offset + options_length;
    uint16_t wire_index = 0;
    while (offset < options_end) {
        if (offset + 4 > data.size()) {
            return false;
        }

        // Options start with length(2) + type(1) + reserved(1).
        // Peek at the type byte (offset + 2) to determine the option kind.
        const uint8_t type_byte = data[offset + 2];
        auto const option_type = static_cast<OptionType>(type_byte);

        if (option_type == OptionType::CONFIGURATION) {
            ConfigurationOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
        } else if (option_type == OptionType::IPV4_ENDPOINT) {
            IPv4EndpointOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
        } else if (option_type == OptionType::IPV4_SD_ENDPOINT) {
            IPv4SdEndpointOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
            if (wire_index == 0) {
                ipv4_sd_endpoint_wire_first_ = true;
            }
            if (wire_index <= 0xFFU) {
                ipv4_sd_endpoint_wire_bits_.set(static_cast<std::size_t>(wire_index));
            }
        } else if (option_type == OptionType::IPV4_MULTICAST) {
            IPv4MulticastOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
        } else if (option_type == OptionType::IPV6_ENDPOINT) {
            IPv6EndpointOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
        } else if (option_type == OptionType::IPV6_MULTICAST) {
            IPv6MulticastOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
        }
        else if (option_type == OptionType::IPV6_SD_ENDPOINT) {
            if (offset + 2 > options_end) {
                return false;
            }
            const auto declared = static_cast<uint16_t>(
                (static_cast<uint32_t>(data[offset]) << 8U) |
                static_cast<uint32_t>(data[offset + 1]));
            // Length, type, and the declared body must lie inside the options array.
            if (static_cast<size_t>(offset) + 3U + static_cast<size_t>(declared) > options_end) {
                return false;
            }
            IPv6SdEndpointOption option;
            if (!option.deserialize(data, offset)) {
                return false;
            }
            if (options_.size() >= options_.max_size()) {
                return false;
            }
            options_.emplace_back(std::move(option));
            if (wire_index == 0) {
                ipv6_sd_endpoint_wire_first_ = true;
            }
            if (wire_index < ipv6_sd_endpoint_wire_bits_.size()) {
                ipv6_sd_endpoint_wire_bits_.set(static_cast<std::size_t>(wire_index));
            }
        }
        else {
            // Total option size = Length(2) + Type(1) + length_value
            // where length_value includes Reserved(1) + option-specific data
            auto const option_len = static_cast<uint16_t>(
                (static_cast<uint32_t>(data[offset]) << 8U) | static_cast<uint32_t>(data[offset + 1]));
            if (offset + 3 + option_len > options_end) {
                return false;
            }
            offset += 3 + option_len;
        }
        if (options_.size() > option_wire_indices_.size() && wire_index <= 0xFFFFU) {
            option_wire_indices_.push_back(static_cast<uint16_t>(wire_index));
        }
        if (wire_index < 0xFFFFU) {
            ++wire_index;
        }
    }

    return true;
}

/** @implements REQ_SD_236, REQ_SD_343
 *  @satisfies feat_req_someipsd_1151, feat_req_someipsd_1152 */
bool SdMessage::ipv4_sd_endpoint(platform::String<>& address, uint16_t& port) const {
    // Only a type 0x24 at wire index 0 can replace the datagram source.
    if (!ipv4_sd_endpoint_wire_first_) {
        return false;
    }
    const IPv4SdEndpointOption* option = nullptr;
    for (const auto& stored : options_) {
        if (const auto* sd_endpoint = std::get_if<IPv4SdEndpointOption>(&stored)) {
            option = sd_endpoint;
            break;
        }
    }
    if (option == nullptr) {
        return false;
    }
    // SD rides UDP. A non-UDP, empty, multicast, or broadcast endpoint does not
    // replace the datagram source.
    if (option->get_protocol() != 0x11U || option->get_port() == 0) {
        return false;
    }
    const uint32_t raw = option->get_ipv4_address();
    const uint32_t host = someip_ntohl(raw);
    const auto first_octet = static_cast<uint8_t>((host >> 24U) & 0xFFU);
    if (raw == 0U || raw == 0xFFFFFFFFU || (first_octet >= 224U && first_octet <= 239U)) {
        return false;
    }
    address = option->get_ipv4_address_string();
    port = option->get_port();
    return !address.empty();
}

/** @implements REQ_SD_343
 *  @satisfies feat_req_someipsd_1114 */
bool SdMessage::entry_references_ipv4_sd_endpoint(const SdEntry& entry) const {
    if (option_wire_index_valid_) {
        const auto wire_hits = [this](uint8_t index, uint8_t count) {
            for (uint8_t i = 0; i < count; ++i) {
                const unsigned pos = static_cast<unsigned>(index) + static_cast<unsigned>(i);
                if (pos > 0xFFU) {
                    continue;
                }
                if (ipv4_sd_endpoint_wire_bits_.test(pos)) {
                    return true;
                }
            }
            return false;
        };
        return wire_hits(entry.get_index1(), entry.get_num_opts1()) ||
               wire_hits(entry.get_index2(), entry.get_num_opts2());
    }
    const auto run_hits = [this](uint8_t index, uint8_t count) {
        for (uint8_t i = 0; i < count; ++i) {
            const size_t pos = static_cast<size_t>(index) + static_cast<size_t>(i);
            if (pos >= options_.size()) {
                break;
            }
            if (std::holds_alternative<IPv4SdEndpointOption>(options_[pos])) {
                return true;
            }
        }
        return false;
    };
    return run_hits(entry.get_index1(), entry.get_num_opts1()) ||
           run_hits(entry.get_index2(), entry.get_num_opts2());
}

/** @implements REQ_SD_123
 *  @satisfies feat_req_someipsd_1100, feat_req_someipsd_1153, feat_req_someipsd_1154 */
bool SdMessage::ipv6_sd_endpoint(platform::String<>& address, uint16_t& port) const
{
    // Only a type 0x26 at wire index 0 can replace the datagram source.
    if (!ipv6_sd_endpoint_wire_first_) {
        return false;
    }
    const IPv6SdEndpointOption* option = nullptr;
    for (const auto& stored : options_) {
        if (const auto* sd_endpoint = std::get_if<IPv6SdEndpointOption>(&stored)) {
            option = sd_endpoint;
            break;
        }
    }
    if (option == nullptr) {
        return false;
    }
    // SD rides UDP. A non-UDP, empty, unspecified, or multicast endpoint does
    // not replace the datagram source.
    if (option->get_protocol() != 0x11U || option->get_port() == 0) {
        return false;
    }
    const auto& raw = option->get_ipv6_address();
    bool any_bit = false;
    for (const uint8_t byte : raw) {
        if (byte != 0U) {
            any_bit = true;
            break;
        }
    }
    if (!any_bit || raw[0] == 0xFFU) {
        return false;
    }
    address = option->get_ipv6_address_string();
    port = option->get_port();
    return !address.empty();
}

/** @implements REQ_SD_123
 *  @satisfies feat_req_someipsd_1113 */
bool SdMessage::entry_references_ipv6_sd_endpoint(const SdEntry& entry) const
{
    if (option_wire_index_valid_) {
        const auto wire_hits = [this](uint8_t index, uint8_t count) {
            for (uint8_t i = 0; i < count; ++i) {
                const unsigned pos = static_cast<unsigned>(index) + static_cast<unsigned>(i);
                if (pos < ipv6_sd_endpoint_wire_bits_.size() &&
                    ipv6_sd_endpoint_wire_bits_.test(pos)) {
                    return true;
                }
            }
            return false;
        };
        return wire_hits(entry.get_index1(), entry.get_num_opts1()) ||
               wire_hits(entry.get_index2(), entry.get_num_opts2());
    }
    const auto run_hits = [this](uint8_t index, uint8_t count) {
        for (uint8_t i = 0; i < count; ++i) {
            const size_t pos = static_cast<size_t>(index) + static_cast<size_t>(i);
            if (pos >= options_.size()) {
                break;
            }
            if (std::holds_alternative<IPv6SdEndpointOption>(options_[pos])) {
                return true;
            }
        }
        return false;
    };
    return run_hits(entry.get_index1(), entry.get_num_opts1()) ||
           run_hits(entry.get_index2(), entry.get_num_opts2());
}

namespace {

bool ipv4_same_prefix(uint32_t left, uint32_t right, uint8_t prefix)
{
    // prefix is 1..32. Shifting a uint32 by 32 is undefined, so 32 is a full mask.
    const uint32_t mask = prefix >= 32U ? 0xFFFFFFFFU : (0xFFFFFFFFU << (32U - prefix));
    return (left & mask) == (right & mask);
}

}  // namespace

/** @implements REQ_SD_357 */
bool sd_address_in_configured_subnet(const SdConfig& config, const platform::String<>& address)
{
    if (config.sd_subnet_prefix == 0U) {
        return true;
    }
    if (config.sd_subnet_prefix > 32U) {
        return false;
    }
    struct in_addr subnet{};
    struct in_addr candidate{};
    if (someip_inet_pton(AF_INET, config.sd_subnet_address.c_str(), &subnet) != 1 ||
        someip_inet_pton(AF_INET, address.c_str(), &candidate) != 1) {
        return false;
    }
    return ipv4_same_prefix(someip_ntohl(subnet.s_addr), someip_ntohl(candidate.s_addr),
                            config.sd_subnet_prefix);
}

/** @implements REQ_SD_357 */
bool SdMessage::entry_references_endpoint_outside_subnet(const SdEntry& entry,
                                                         const SdConfig& config) const
{
    if (config.sd_subnet_prefix == 0U) {
        return false;
    }
    const auto at_wire = [this](unsigned wire) -> const SdOptionStorage* {
        if (option_wire_index_valid_) {
            const size_t limit = option_wire_indices_.size() < options_.size()
                                     ? option_wire_indices_.size()
                                     : options_.size();
            for (size_t n = 0; n < limit; ++n) {
                if (option_wire_indices_[n] == wire) {
                    return &options_[n];
                }
            }
            return nullptr;
        }
        if (wire >= options_.size()) {
            return nullptr;
        }
        return &options_[wire];
    };
    const auto run_outside = [&config, &at_wire](uint8_t index, uint8_t count) {
        for (uint8_t i = 0; i < count; ++i) {
            const unsigned wire = static_cast<unsigned>(index) + static_cast<unsigned>(i);
            if (wire > 0xFFU) {
                continue;
            }
            const SdOptionStorage* stored = at_wire(wire);
            if (stored == nullptr) {
                continue;
            }
            platform::String<> address;
            if (const auto* endpoint = std::get_if<IPv4EndpointOption>(stored)) {
                address = endpoint->get_ipv4_address_string();
            }
            else if (const auto* sd_endpoint = std::get_if<IPv4SdEndpointOption>(stored)) {
                address = sd_endpoint->get_ipv4_address_string();
            }
            else {
                continue;
            }
            if (!sd_address_in_configured_subnet(config, address)) {
                return true;
            }
        }
        return false;
    };
    return run_outside(entry.get_index1(), entry.get_num_opts1()) ||
           run_outside(entry.get_index2(), entry.get_num_opts2());
}

// NOLINTEND(misc-include-cleaner)

}  // namespace someip::sd
