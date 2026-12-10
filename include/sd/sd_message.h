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

#ifndef SOMEIP_SD_MESSAGE_H
#define SOMEIP_SD_MESSAGE_H

#include "common/export.h"

#include "sd_types.h"

#include "platform/buffer_pool.h"
#include "platform/containers.h"

#include <array>
#include <bitset>
#include <variant>

namespace someip::sd {

/** @implements REQ_SD_200A, REQ_SD_200B, REQ_SD_200C */
class OPENSOMEIP_API SdEntry {
public:
    explicit SdEntry(EntryType type, uint32_t ttl = 0)
        : type_(type), ttl_(ttl) {}

    virtual ~SdEntry() = default;

    SdEntry(const SdEntry&) = default;
    SdEntry& operator=(const SdEntry&) = default;
    SdEntry(SdEntry&&) = default;
    SdEntry& operator=(SdEntry&&) = default;

    EntryType get_type() const { return type_; }
    uint32_t get_ttl() const { return ttl_; }
    void set_ttl(uint32_t ttl) { ttl_ = ttl; }

    uint8_t get_index1() const { return index1_; }
    void set_index1(uint8_t index) { index1_ = index; }
    uint8_t get_num_opts1() const { return num_opts1_; }
    void set_num_opts1(uint8_t n) { num_opts1_ = n; }

    uint8_t get_index2() const { return index2_; }
    void set_index2(uint8_t index) { index2_ = index; }
    uint8_t get_num_opts2() const { return num_opts2_; }
    void set_num_opts2(uint8_t n) { num_opts2_ = n; }

    virtual platform::ByteBuffer serialize() const = 0;
    virtual bool deserialize(const platform::ByteBuffer& data, size_t& offset) = 0;

protected:
    EntryType type_{EntryType::FIND_SERVICE};
    uint8_t index1_{0};
    uint8_t index2_{0};
    uint8_t num_opts1_{0};
    uint8_t num_opts2_{0};
    uint32_t ttl_{0};
};

/** @implements REQ_SD_200B */
class OPENSOMEIP_API ServiceEntry : public SdEntry {
public:
    explicit ServiceEntry(EntryType type = EntryType::FIND_SERVICE)
        : SdEntry(type) {}
    ~ServiceEntry() override = default;
    ServiceEntry(const ServiceEntry&) = default;
    ServiceEntry& operator=(const ServiceEntry&) = default;
    ServiceEntry(ServiceEntry&&) noexcept = default;
    ServiceEntry& operator=(ServiceEntry&&) noexcept = default;

    uint16_t get_service_id() const { return service_id_; }
    void set_service_id(uint16_t id) { service_id_ = id; }

    uint16_t get_instance_id() const { return instance_id_; }
    void set_instance_id(uint16_t id) { instance_id_ = id; }

    uint8_t get_major_version() const { return major_version_; }
    void set_major_version(uint8_t version) { major_version_ = version; }

    uint32_t get_minor_version() const { return minor_version_; }
    void set_minor_version(uint32_t version) { minor_version_ = version; }

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    uint16_t service_id_{0};
    uint16_t instance_id_{0};
    uint8_t major_version_{0};
    uint32_t minor_version_{0};
};

/**
 * @brief Event Group Entry (Subscribe/Unsubscribe Event Group)
 */
class OPENSOMEIP_API EventGroupEntry : public SdEntry {
public:
    explicit EventGroupEntry(EntryType type = EntryType::SUBSCRIBE_EVENTGROUP)
        : SdEntry(type) {}
    ~EventGroupEntry() override = default;
    EventGroupEntry(const EventGroupEntry&) = default;
    EventGroupEntry& operator=(const EventGroupEntry&) = default;
    EventGroupEntry(EventGroupEntry&&) noexcept = default;
    EventGroupEntry& operator=(EventGroupEntry&&) noexcept = default;

    uint16_t get_service_id() const { return service_id_; }
    void set_service_id(uint16_t id) { service_id_ = id; }

    uint16_t get_instance_id() const { return instance_id_; }
    void set_instance_id(uint16_t id) { instance_id_ = id; }

    uint16_t get_eventgroup_id() const { return eventgroup_id_; }
    void set_eventgroup_id(uint16_t id) { eventgroup_id_ = id; }

    uint8_t get_major_version() const { return major_version_; }
    void set_major_version(uint8_t version) { major_version_ = version; }

    uint16_t get_reserved_12bit() const { return reserved_12bit_; }
    void set_reserved_12bit(uint16_t reserved) { reserved_12bit_ = static_cast<uint16_t>(reserved & 0x0FFFU); }

    /// Initial Data Requested flag (bit 3 of the 12-bit reserved field, wire bit 7 of byte 13).
    bool get_initial_data_requested() const {
        return (static_cast<uint32_t>(reserved_12bit_) & 0x0008U) != 0U;
    }
    void set_initial_data_requested(bool requested) {
        const auto cleared = static_cast<uint16_t>(static_cast<uint32_t>(reserved_12bit_) & ~0x0008U);
        reserved_12bit_ = requested ? static_cast<uint16_t>(static_cast<uint32_t>(cleared) | 0x0008U) : cleared;
    }

    uint8_t get_counter() const { return counter_; }
    void set_counter(uint8_t counter) { counter_ = static_cast<uint8_t>(counter & 0x0FU); }

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    uint16_t service_id_{0};
    uint16_t instance_id_{0};
    uint16_t eventgroup_id_{0};
    uint8_t major_version_{0};
    uint16_t reserved_12bit_{0};
    uint8_t counter_{0};
};

/**
 * @brief SD Option base class
 */
class OPENSOMEIP_API SdOption {
public:
    explicit SdOption(OptionType type) : type_(type) {}
    virtual ~SdOption() = default;

    SdOption(const SdOption&) = default;
    SdOption& operator=(const SdOption&) = default;
    SdOption(SdOption&&) = default;
    SdOption& operator=(SdOption&&) = default;

    OptionType get_type() const { return type_; }
    uint16_t get_length() const { return length_; }

    virtual platform::ByteBuffer serialize() const = 0;
    virtual bool deserialize(const platform::ByteBuffer& data, size_t& offset) = 0;

protected:
    OptionType type_{OptionType::IPV4_ENDPOINT};
    uint16_t length_{0};
};

/**
 * @brief IPv4 Endpoint Option
 */
class OPENSOMEIP_API IPv4EndpointOption : public SdOption {
public:
    IPv4EndpointOption() : SdOption(OptionType::IPV4_ENDPOINT) {}
    ~IPv4EndpointOption() override = default;
    IPv4EndpointOption(const IPv4EndpointOption&) = default;
    IPv4EndpointOption& operator=(const IPv4EndpointOption&) = default;
    IPv4EndpointOption(IPv4EndpointOption&&) noexcept = default;
    IPv4EndpointOption& operator=(IPv4EndpointOption&&) noexcept = default;

    uint8_t get_protocol() const { return protocol_; }
    void set_protocol(uint8_t protocol) { protocol_ = protocol; }

    uint32_t get_ipv4_address() const { return ipv4_address_; }
    void set_ipv4_address(uint32_t address) { ipv4_address_ = address; }

    uint16_t get_port() const { return port_; }
    void set_port(uint16_t port) { port_ = port; }

    void set_ipv4_address_from_string(const platform::String<>& ip_address);
    platform::String<> get_ipv4_address_string() const;

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    uint8_t protocol_{0};
    uint32_t ipv4_address_{0};
    uint16_t port_{0};
};

/**
 * @brief IPv4 SD Endpoint Option (Type 0x24, Length 0x0009).
 *
 * Same wire layout as IPv4 Endpoint Option. The type marks the sender's SD
 * endpoint, which is not an application/event endpoint and is not referenced
 * by entries.
 *
 * @implements REQ_SD_122, REQ_SD_236
 * @satisfies feat_req_someipsd_1085, feat_req_someipsd_1086, feat_req_someipsd_1087
 */
class OPENSOMEIP_API IPv4SdEndpointOption : public IPv4EndpointOption {
public:
    IPv4SdEndpointOption() {
        type_ = OptionType::IPV4_SD_ENDPOINT;
    }
    ~IPv4SdEndpointOption() override = default;
    IPv4SdEndpointOption(const IPv4SdEndpointOption&) = default;
    IPv4SdEndpointOption& operator=(const IPv4SdEndpointOption&) = default;
    IPv4SdEndpointOption(IPv4SdEndpointOption&&) noexcept = default;
    IPv4SdEndpointOption& operator=(IPv4SdEndpointOption&&) noexcept = default;
};

/**
 * @brief IPv4 Multicast Option
 */
class OPENSOMEIP_API IPv4MulticastOption : public SdOption {
public:
    IPv4MulticastOption() : SdOption(OptionType::IPV4_MULTICAST) {}
    ~IPv4MulticastOption() override = default;
    IPv4MulticastOption(const IPv4MulticastOption&) = default;
    IPv4MulticastOption& operator=(const IPv4MulticastOption&) = default;
    IPv4MulticastOption(IPv4MulticastOption&&) noexcept = default;
    IPv4MulticastOption& operator=(IPv4MulticastOption&&) noexcept = default;

    uint32_t get_ipv4_address() const { return ipv4_address_; }
    void set_ipv4_address(uint32_t address) { ipv4_address_ = address; }

    uint8_t get_protocol() const { return protocol_; }
    void set_protocol(uint8_t protocol) { protocol_ = protocol; }

    uint16_t get_port() const { return port_; }
    void set_port(uint16_t port) { port_ = port; }

    void set_ipv4_address_from_string(const platform::String<>& ip_address);
    platform::String<> get_ipv4_address_string() const;

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    uint32_t ipv4_address_{0};
    uint8_t protocol_{0x11};
    uint16_t port_{0};
};

/**
 * @brief IPv6 Endpoint Option (Type 0x06, Length 0x0015)
 * @implements REQ_SD_067, REQ_SD_068, REQ_SD_069, REQ_SD_070, REQ_SD_233
 * @satisfies feat_req_someipsd_140, feat_req_someipsd_163, feat_req_someipsd_164
 */
class OPENSOMEIP_API IPv6EndpointOption : public SdOption {
public:
    using Address = std::array<uint8_t, 16>;

    IPv6EndpointOption() : SdOption(OptionType::IPV6_ENDPOINT) {}
    ~IPv6EndpointOption() override = default;
    IPv6EndpointOption(const IPv6EndpointOption&) = default;
    IPv6EndpointOption& operator=(const IPv6EndpointOption&) = default;
    IPv6EndpointOption(IPv6EndpointOption&&) noexcept = default;
    IPv6EndpointOption& operator=(IPv6EndpointOption&&) noexcept = default;

    uint8_t get_protocol() const { return protocol_; }
    void set_protocol(uint8_t protocol) { protocol_ = protocol; }

    const Address& get_ipv6_address() const { return ipv6_address_; }
    void set_ipv6_address(const Address& address) { ipv6_address_ = address; }

    uint16_t get_port() const { return port_; }
    void set_port(uint16_t port) { port_ = port; }

    platform::String<> get_ipv6_address_string() const;

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    Address ipv6_address_{};
    uint8_t protocol_{0};
    uint16_t port_{0};
};

/**
 * @brief IPv6 SD Endpoint Option (Type 0x26, Length 0x0015).
 *
 * Same wire layout as the IPv6 Endpoint Option. The type marks the sender's
 * SD socket. It is not an application or event endpoint, and entries must
 * not reference it.
 *
 * @implements REQ_SD_123
 * @satisfies feat_req_someipsd_1101
 */
class OPENSOMEIP_API IPv6SdEndpointOption : public IPv6EndpointOption {
   public:
    IPv6SdEndpointOption()
    {
        type_ = OptionType::IPV6_SD_ENDPOINT;
    }
    ~IPv6SdEndpointOption() override = default;
    IPv6SdEndpointOption(const IPv6SdEndpointOption&) = default;
    IPv6SdEndpointOption& operator=(const IPv6SdEndpointOption&) = default;
    IPv6SdEndpointOption(IPv6SdEndpointOption&&) noexcept = default;
    IPv6SdEndpointOption& operator=(IPv6SdEndpointOption&&) noexcept = default;
};

/**
 * @brief IPv6 Multicast Option (Type 0x16, Length 0x0015, UDP only)
 * @implements REQ_SD_074, REQ_SD_235
 * @satisfies feat_req_someipsd_737, feat_req_someipsd_738, feat_req_someipsd_739,
 *            feat_req_someipsd_750
 */
class OPENSOMEIP_API IPv6MulticastOption : public SdOption {
public:
    using Address = std::array<uint8_t, 16>;

    IPv6MulticastOption() : SdOption(OptionType::IPV6_MULTICAST) {}
    ~IPv6MulticastOption() override = default;
    IPv6MulticastOption(const IPv6MulticastOption&) = default;
    IPv6MulticastOption& operator=(const IPv6MulticastOption&) = default;
    IPv6MulticastOption(IPv6MulticastOption&&) noexcept = default;
    IPv6MulticastOption& operator=(IPv6MulticastOption&&) noexcept = default;

    const Address& get_ipv6_address() const { return ipv6_address_; }
    void set_ipv6_address(const Address& address) { ipv6_address_ = address; }

    uint8_t get_protocol() const { return protocol_; }
    void set_protocol(uint8_t protocol) { protocol_ = protocol; }

    uint16_t get_port() const { return port_; }
    void set_port(uint16_t port) { port_ = port; }

    platform::String<> get_ipv6_address_string() const;

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    Address ipv6_address_{};
    uint8_t protocol_{0x11};
    uint16_t port_{0};
};

/**
 * @brief Configuration option for SD messages
 */
class OPENSOMEIP_API ConfigurationOption : public SdOption {
public:
    ConfigurationOption() : SdOption(OptionType::CONFIGURATION) {}

    const platform::String<>& get_configuration_string() const { return config_string_; }
    void set_configuration_string(const platform::String<>& config) { config_string_ = config; }

    platform::ByteBuffer serialize() const override;
    bool deserialize(const platform::ByteBuffer& data, size_t& offset) override;

private:
    platform::String<> config_string_;
};

using SdEntryStorage = std::variant<ServiceEntry, EventGroupEntry>;
using SdOptionStorage =
    std::variant<ConfigurationOption, IPv4EndpointOption, IPv4SdEndpointOption, IPv4MulticastOption,
                 IPv6EndpointOption, IPv6SdEndpointOption, IPv6MulticastOption>;

inline const SdEntry* get_entry_ptr(const SdEntryStorage& v) {
    return std::visit([](const auto& e) -> const SdEntry* { return &e; }, v);
}
inline SdEntry* get_entry_ptr(SdEntryStorage& v) {
    return std::visit([](auto& e) -> SdEntry* { return &e; }, v);
}
inline const SdOption* get_option_ptr(const SdOptionStorage& v) {
    return std::visit([](const auto& o) -> const SdOption* { return &o; }, v);
}
inline SdOption* get_option_ptr(SdOptionStorage& v) {
    return std::visit([](auto& o) -> SdOption* { return &o; }, v);
}

/** @implements REQ_SD_200A, REQ_SD_200C, REQ_MSG_113 */
class OPENSOMEIP_API SdMessage {
public:
    SdMessage() = default;

    uint8_t get_flags() const { return flags_; }
    void set_flags(uint8_t flags) { flags_ = flags; }

    uint32_t get_reserved() const { return reserved_; }
    void set_reserved(uint32_t reserved) { reserved_ = reserved; }

    const platform::Vector<SdEntryStorage>& get_entries() const { return entries_; }
    /// @return false if the entry vector is full (static alloc capacity limit).
    bool add_entry(SdEntryStorage entry);

    const platform::Vector<SdOptionStorage>& get_options() const { return options_; }
    /// @return false if the option vector is full (static alloc capacity limit).
    bool add_option(SdOptionStorage option);

    platform::ByteBuffer serialize() const;
    bool deserialize(const platform::ByteBuffer& data);

    // Helper methods
    bool is_reboot() const { return (static_cast<uint32_t>(flags_) & 0x80U) != 0; }
    bool is_unicast() const { return (static_cast<uint32_t>(flags_) & 0x40U) != 0; }
    /// Explicit Initial Data Control Flag (third-highest SD header bit, 0x20).
    bool explicit_initial_data_control() const {
        return (static_cast<uint32_t>(flags_) & 0x20U) != 0U;
    }

    uint16_t get_session_id() const { return session_id_; }
    void set_session_id(uint16_t id) { session_id_ = id; }

    bool get_reboot_flag() const { return is_reboot(); }

    void set_reboot(bool reboot) {
        if (reboot) {
            flags_ = static_cast<uint8_t>(static_cast<uint32_t>(flags_) | 0x80U);
        } else {
            flags_ = static_cast<uint8_t>(static_cast<uint32_t>(flags_) & ~0x80U);
        }
    }

    void set_unicast(bool unicast) {
        if (unicast) {
            flags_ = static_cast<uint8_t>(static_cast<uint32_t>(flags_) | 0x40U);
        } else {
            flags_ = static_cast<uint8_t>(static_cast<uint32_t>(flags_) & ~0x40U);
        }
    }

    void set_explicit_initial_data_control(bool enabled) {
        if (enabled) {
            flags_ = static_cast<uint8_t>(static_cast<uint32_t>(flags_) | 0x20U);
        } else {
            flags_ = static_cast<uint8_t>(static_cast<uint32_t>(flags_) & ~0x20U);
        }
    }

    /**
     * @brief First-on-the-wire IPv4 SD Endpoint Option, if it can be used.
     *
     * Wire position is the option array index before unsupported options are
     * skipped. A later 0x24 is ignored. UDP, a non-zero port, and a unicast
     * address are required; multicast, broadcast, and the unspecified address
     * do not replace the datagram source.
     *
     * @implements REQ_SD_236, REQ_SD_343
     * @satisfies feat_req_someipsd_1151, feat_req_someipsd_1152
     */
    bool ipv4_sd_endpoint(platform::String<>& address, uint16_t& port) const;

    /**
     * @brief True when an entry option run includes an IPv4 SD Endpoint Option.
     * @implements REQ_SD_343
     * @satisfies feat_req_someipsd_1114
     */
    bool entry_references_ipv4_sd_endpoint(const SdEntry& entry) const;

    /**
     * @brief First-on-the-wire IPv6 SD Endpoint Option, if it can be used.
     *
     * Wire position is the option array index before unsupported options are
     * skipped. A later 0x26 is ignored. UDP, a non-zero port, and a unicast
     * address are required. The unspecified address and multicast do not
     * replace the datagram source.
     *
     * @implements REQ_SD_123
     * @satisfies feat_req_someipsd_1100, feat_req_someipsd_1153, feat_req_someipsd_1154
     */
    bool ipv6_sd_endpoint(platform::String<>& address, uint16_t& port) const;

    /**
     * @brief True when an entry option run includes an IPv6 SD Endpoint Option.
     * @implements REQ_SD_123
     * @satisfies feat_req_someipsd_1113
     */
    bool entry_references_ipv6_sd_endpoint(const SdEntry& entry) const;

    /**
     * @brief Stored option referenced by a wire index.
     *
     * After deserialize, @p wire counts every option on the wire, including
     * ones that were not stored. A message that was not deserialized uses the
     * storage position. Returns nullptr when that index has no stored option.
     */
    const SdOptionStorage* option_at_wire_index(unsigned wire) const;

    /**
     * @brief True when a referenced endpoint or SD endpoint is outside the subnet.
     *
     * Prefix 0 never matches. Only IPv4 endpoint and IPv4 SD endpoint options
     * are checked. The entry index is the wire index, and a run is checked
     * through its last position, including indexes above 255.
     * @implements REQ_SD_357
     */
    bool entry_references_endpoint_outside_subnet(const SdEntry& entry,
                                                  const SdConfig& config) const;

   private:
    uint8_t flags_{0};
    uint32_t reserved_{0};
    uint16_t session_id_{0};
    /// True after deserialize has recorded option wire indexes.
    bool option_wire_index_valid_{false};
    /// True when wire index 0 was an IPv4 SD Endpoint Option.
    bool ipv4_sd_endpoint_wire_first_{false};
    /// Wire indexes of type 0x24 options. An entry index is 8 bits, so every index fits.
    std::bitset<256> ipv4_sd_endpoint_wire_bits_;
    /// True when wire index 0 was an IPv6 SD Endpoint Option.
    bool ipv6_sd_endpoint_wire_first_{false};
    /// Wire indexes of type 0x26 options. A run is an 8-bit index plus a 4-bit count, so it can reach index 269.
    std::bitset<270> ipv6_sd_endpoint_wire_bits_;
    /// Wire index of each stored option. Unknown options are absent.
    platform::Vector<uint16_t> option_wire_indices_;

    platform::Vector<SdEntryStorage> entries_;
    platform::Vector<SdOptionStorage> options_;
};

/**
 * @brief Expanded IPv6 text for one address.
 *
 * Compressed and expanded spellings of the same address return the same
 * eight-hextet string. Text that is not an IPv6 address is returned unchanged.
 */
OPENSOMEIP_API platform::String<> canonical_ipv6_address(const platform::String<>& text);

/**
 * @brief Stamp Unicast Flag=1 and Reboot Flag from the session counter.
 *
 * Call this before SdSessionIdCounter::next() so the 0xFFFF datagram still
 * carries Reboot=1; the subsequent wrap clears reboot_flag() for later TX.
 */
inline void apply_sd_tx_flags(SdMessage& message, const SdSessionIdCounter& counter) {
    message.set_unicast(true);
    message.set_reboot(counter.reboot_flag());
    // Advertise explicit initial-data control only because client and server
    // both implement the feature. Reserved flag bits stay clear on serialize.
    message.set_explicit_initial_data_control(true);
}

/**
 * @brief Reboot detection for one SD communication channel.
 *
 * A channel is the resolved SD endpoint (IPv4 SD Endpoint Option when it is
 * usable, otherwise the datagram source), not the outer address alone.
 * Multicast and unicast reception on that endpoint are separate streams.
 *
 * @implements REQ_SD_1084, REQ_SD_343
 * @satisfies feat_req_someipsd_1084, feat_req_someipsd_764
 */
inline bool sd_reboot_detected(bool have_previous, bool previous_reboot, uint16_t previous_session,
                               bool incoming_reboot, uint16_t incoming_session) {
    if (!have_previous) {
        return false;
    }
    if (!previous_reboot && incoming_reboot) {
        return true;
    }
    return previous_reboot && incoming_reboot && previous_session >= incoming_session;
}

// Type aliases for convenience
using SdEntryPtr = SdEntryStorage;
using SdOptionPtr = SdOptionStorage;

}  // namespace someip::sd

#endif // SOMEIP_SD_MESSAGE_H
