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

#ifndef SOMEIP_SD_TYPES_H
#define SOMEIP_SD_TYPES_H

#include "common/export.h"

#include "platform/buffer_pool.h"
#include "platform/containers.h"
#include "sd/multicast_membership.h"
#include "transport/endpoint.h"

#include <chrono>
#include <cstdint>
#include <memory>

namespace someip::sd {

/** @implements REQ_SD_242 */
enum class EntryType : uint8_t {
    FIND_SERVICE = 0x00,           // Client searching for service
    OFFER_SERVICE = 0x01,          // Service offering itself
    STOP_OFFER_SERVICE = 0x01,     // Service stopping offer (with TTL=0)
    REQUEST_SUBSCRIBE_EVENTGROUP = 0x06,
    SUBSCRIBE_EVENTGROUP = 0x06,
    STOP_SUBSCRIBE_EVENTGROUP = 0x06,
    SUBSCRIBE_EVENTGROUP_ACK = 0x07,
    SUBSCRIBE_EVENTGROUP_NACK = 0x07
};

/** @implements REQ_SD_121, REQ_SD_124 */
enum class OptionType : uint8_t {
    CONFIGURATION = 0x01,
    LOAD_BALANCING = 0x02,
    IPV4_ENDPOINT = 0x04,
    IPV6_ENDPOINT = 0x06,
    IPV4_MULTICAST = 0x14,
    IPV6_MULTICAST = 0x16,
    IPV4_SD_ENDPOINT = 0x24,
    IPV6_SD_ENDPOINT = 0x26
};

/** @implements REQ_SD_340 */
enum class SdResult : uint8_t {
    SUCCESS,
    SERVICE_NOT_FOUND,
    SERVICE_ALREADY_EXISTS,
    NETWORK_ERROR,
    TIMEOUT,
    INVALID_PARAMETERS
};

/** @implements REQ_MSG_110, REQ_SD_293, REQ_SD_356 */
struct OPENSOMEIP_API ServiceInstance {
    uint16_t service_id{0};
    uint16_t instance_id{0};
    uint8_t major_version{0};
    uint32_t minor_version{0};
    platform::String<> ip_address;
    uint16_t port{0};
    uint8_t protocol{0x11};  // Default to UDP (0x11)
    uint32_t ttl_seconds{0};  // Time to live

    explicit ServiceInstance(uint16_t svc_id = 0, uint16_t inst_id = 0,
                   uint8_t maj_ver = 0, uint32_t min_ver = 0)
        : service_id(svc_id), instance_id(inst_id),
          major_version(maj_ver), minor_version(min_ver) {}
};

/** @implements REQ_MSG_113, REQ_SD_271, REQ_SD_355 */
struct OPENSOMEIP_API EventGroup {
    uint16_t eventgroup_id{0};
    uint8_t major_version{0};
    uint8_t minor_version{0};
    platform::Vector<uint16_t> event_ids;

    explicit EventGroup(uint16_t eg_id = 0, uint8_t maj_ver = 0, uint8_t min_ver = 0)
        : eventgroup_id(eg_id), major_version(maj_ver), minor_version(min_ver) {}
};

/** @implements REQ_SD_131, REQ_SD_180, REQ_SD_281, REQ_SD_310, REQ_COMPAT_030 */
struct OPENSOMEIP_API SdConfig {
    // Field order keeps the struct padding at the clang-tidy optimum.
    std::chrono::milliseconds initial_delay_min{0};    // Initial Wait Phase minimum
    std::chrono::milliseconds initial_delay_max{100};  // Initial Wait Phase maximum
    std::chrono::milliseconds initial_delay{100};      // Source-compat alias of initial_delay_max
    std::chrono::milliseconds repetition_base{2000};   // Base repetition interval
    std::chrono::milliseconds repetition_max{3600000}; // Max repetition interval (1 hour)
    std::chrono::milliseconds cyclic_offer{30000};     // Cyclic offer interval (30s)
    std::chrono::milliseconds ttl{3600000};           // Default TTL (1 hour, stored as milliseconds)
    size_t max_services{100};                          // Maximum number of services to track
    /// Minimum wall-clock spacing between re-attempts. SD periodic loops tick
    /// faster than a link typically comes up, so attempts are spaced by time.
    std::chrono::milliseconds multicast_rejoin_interval{1000};
    /// vsomeip's unset default (VSOMEIP_SD_DEFAULT_MULTICAST in
    /// implementation/service_discovery/include/defines.hpp, tag 3.6.1 and
    /// master). Port 30490 is unchanged. Callers can still set another group.
    platform::String<> multicast_address{"224.224.224.0"};
    platform::String<> unicast_address{"127.0.0.1"};         // Local unicast address
    /// IPv4 subnet for endpoint and SD-endpoint checks. Prefix 0 leaves the
    /// check off so existing deployments keep accepting every address.
    platform::String<> sd_subnet_address;
    uint32_t initial_delay_override_ms{0};
    uint16_t multicast_port{30490};                           // Specified SOME/IP SD port
    uint16_t unicast_port{0};                          // Auto-assign port
    uint8_t sd_subnet_prefix{0};
    uint8_t repetition_multiplier{2};                   // Exponential backoff multiplier
    /// When true, pick_initial_wait_ms() returns initial_delay_override_ms exactly.
    bool has_initial_delay_override{false};
    /// Bounded re-attempts after a failed multicast join (0 disables re-attempt).
    /// Counts re-attempts only; the initial join is not included.
    /// REQ_TRANSPORT_016_E01 establishes the same bounded shape for TCP reconnect.
    uint8_t multicast_rejoin_max_attempts{5};
};

/**
 * @brief Pick the Initial Wait delay in milliseconds.
 *
 * Uses [initial_delay_min, initial_delay_max]. If the legacy `initial_delay`
 * field differs from `initial_delay_max`, it replaces the max so callers that
 * only set `initial_delay` (including values below 100ms) are honored.
 * `has_initial_delay_override` returns `initial_delay_override_ms` exactly.
 */
OPENSOMEIP_API uint32_t pick_initial_wait_ms(const SdConfig& config);

/**
 * @brief True when the SD subnet check is off, or when address is inside it.
 *
 * Prefix 0 means the check is not configured. A configured check compares
 * IPv4 addresses with the prefix mask from feat_req_someipsd_1136.
 * @implements REQ_SD_357
 */
OPENSOMEIP_API bool sd_address_in_configured_subnet(const SdConfig& config,
                                                    const platform::String<>& address);

/**
 * @brief Delay before the next Offer during the repetition phase.
 * Interval is `repetition_base * multiplier^index`, capped at `repetition_max`.
 * @implements REQ_SD_111
 */
OPENSOMEIP_API std::chrono::milliseconds sd_repetition_interval(
    const SdConfig& config, uint8_t repetition_index);

/**
 * @brief True when the next repetition interval has reached the cyclic phase.
 * @implements REQ_SD_111, REQ_SD_112
 */
OPENSOMEIP_API bool sd_repetition_phase_done(const SdConfig& config, uint8_t next_index);

/**
 * @brief Service discovery callback types
 */
using ServiceAvailableCallback = platform::Function<void(const ServiceInstance&)>;
using ServiceUnavailableCallback = platform::Function<void(const ServiceInstance&)>;
using FindServiceCallback = platform::Function<void(const platform::Vector<ServiceInstance>&)>;

/** @implements REQ_SD_271 */
enum class SubscriptionState : uint8_t {
    REQUESTED,
    SUBSCRIBED,
    PENDING_ACK,
    REJECTED
};

/**
 * @brief How a server should deliver field initial events for one Subscribe.
 *
 * Default: the peer did not advertise explicit initial-data control, so the
 * subscriber uses the legacy rule (send on a new subscription only).
 * Requested / Suppressed: the peer advertised support and set or cleared the
 * per-entry Initial Data Requested flag.
 */
enum class InitialDataDelivery : uint8_t {
    DEFAULT,
    REQUESTED,
    SUPPRESSED
};

/**
 * @brief SD Session ID counter per SOME/IP-SD spec.
 *
 * Session IDs start at 0x0001, increment per message, and wrap from
 * 0xFFFF back to 0x0001 (0x0000 is never emitted). The reboot flag is
 * true until the first wrap, then false.
 *
 * Sample reboot_flag() before next() when stamping a message so the
 * 0xFFFF datagram still carries Reboot=1.
 */
class OPENSOMEIP_API SdSessionIdCounter {
public:
    SdSessionIdCounter() = default;
    explicit SdSessionIdCounter(uint16_t start)
        : next_id_(start == 0 ? uint16_t{1} : start) {}

    uint16_t next() {
        const uint16_t val = next_id_;
        if (next_id_ == 0xFFFF) {
            next_id_ = 1;
            wrapped_ = true;
        } else {
            ++next_id_;
            if (next_id_ == 0) {
                next_id_ = 1;
            }
        }
        return val;
    }

    uint16_t current() const { return next_id_; }
    bool reboot_flag() const { return !wrapped_; }

private:
    uint16_t next_id_{1};
    bool wrapped_{false};
};

/**
 * @brief Event group subscription info
 */
struct OPENSOMEIP_API EventGroupSubscription {
    uint16_t service_id{0};
    uint16_t instance_id{0};
    uint16_t eventgroup_id{0};
    uint8_t major_version{0};
    SubscriptionState state{SubscriptionState::REQUESTED};
    uint32_t ttl_seconds{0};
    std::chrono::steady_clock::time_point timestamp{std::chrono::steady_clock::now()};
    /// Eventgroup multicast group from SubscribeEventgroupAck; empty when unicast.
    platform::String<> multicast_group;
    /// UDP socket advertised in the Subscribe endpoint option.
    transport::Endpoint event_endpoint;

    explicit EventGroupSubscription(uint16_t svc_id = 0, uint16_t inst_id = 0, uint16_t eg_id = 0)
        : service_id(svc_id), instance_id(inst_id), eventgroup_id(eg_id) {
        timestamp = std::chrono::steady_clock::now();
    }
};

/**
 * @brief Offered event group definition for subscription validation.
 */
struct OPENSOMEIP_API OfferedEventGroup {
    uint16_t eventgroup_id{0};
};

}  // namespace someip::sd

#endif // SOMEIP_SD_TYPES_H
