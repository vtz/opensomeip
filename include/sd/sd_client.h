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

#ifndef SOMEIP_SD_CLIENT_H
#define SOMEIP_SD_CLIENT_H

#include "common/export.h"
#include "sd_session_state.h"
#include "sd_types.h"
#include "transport/transport.h"

#ifdef SOMEIP_STATIC_ALLOC
#include "static_config.h"
#else
#include <memory>
#endif

namespace someip::sd {

/**
 * @brief Forward declaration
 */
class SdClientImpl;

/**
 * @brief SOME/IP Service Discovery Client
 *
 * This client allows applications to discover available services and subscribe
 * to event groups using the SOME/IP-SD protocol.
 */
class OPENSOMEIP_API SdClient {
public:
    /**
     * @brief Constructor
     * @param config SD configuration
     */
    explicit SdClient(const SdConfig& config = SdConfig());

    /**
     * @brief Borrow an exclusive, stopped transport instead of creating UDP.
     * @param config SD configuration. The supplied transport owns the local bind.
     * @param transport Must outlive this client, implement multicast membership,
     *        and be stopped with no listener. The client manages start/stop.
     * @see transport::ITransport for the injected-transport lifecycle contract.
     */
    SdClient(const SdConfig& config, transport::ITransport& transport);

    /**
     * @brief Borrow shared session counters for this source address.
     *
     * `sessions` must outlive this client. Co-located SdClient and SdServer on
     * one source address must share one SdSessionState. Use SdSharedSocket when
     * both roles share one UDP socket. Omit this constructor to keep a private
     * counter.
     */
    SdClient(const SdConfig& config, SdSessionState& sessions);

    /**
     * @brief Borrow a transport and shared session counters.
     * @param sessions Must outlive this client. See SdSessionState.
     */
    SdClient(const SdConfig& config, transport::ITransport& transport, SdSessionState& sessions);

    /**
     * @brief Destructor
     */
    ~SdClient();

    // Delete copy and move operations
    SdClient(const SdClient&) = delete;
    SdClient& operator=(const SdClient&) = delete;
    SdClient(SdClient&&) = delete;
    SdClient& operator=(SdClient&&) = delete;

    /**
     * @brief Initialize the SD client
     * @return true on success, false on failure
     */
    bool initialize();

    /**
     * @brief Result of the last transport start/stop.
     * @return SUCCESS initially, otherwise the last lifecycle outcome.
     */
    Result get_transport_result() const;

    /**
     * @brief Aggregate local eventgroup multicast membership state
     *
     * Reported independently of subscription acceptance: a peer may have
     * acknowledged a SubscribeEventgroup while the local membership required to
     * receive those events failed.
     */
    [[nodiscard]] MulticastState eventgroup_multicast_state() const;

    /**
     * @brief Shutdown the SD client
     */
    void shutdown();

    /**
     * @brief Find available service instances
     *
     * @param service_id Service to search for
     * @param callback Callback invoked with found services
     * @param timeout Search timeout (0 = use default)
     * @return true if search initiated, false on error
     */
    bool find_service(uint16_t service_id,
                     FindServiceCallback callback,
                     std::chrono::milliseconds timeout = std::chrono::milliseconds(0));

    /**
     * @brief Subscribe to service availability notifications
     *
     * @param service_id Service to monitor
     * @param available_callback Callback when service becomes available
     * @param unavailable_callback Callback when service becomes unavailable
     * @return true if subscription successful, false on error
     */
    bool subscribe_service(uint16_t service_id,
                          ServiceAvailableCallback available_callback,
                          ServiceUnavailableCallback unavailable_callback);

    /**
     * @brief Unsubscribe from service availability notifications
     *
     * @param service_id Service to stop monitoring
     * @return true if unsubscribed, false if not found
     */
    bool unsubscribe_service(uint16_t service_id);

    /**
     * @brief Subscribe to event group
     *
     * The eventgroup major version is the major version of the cached offer
     * for this service instance. The three-argument signature is unchanged.
     * The IPv4 endpoint option advertises this client's SD socket: the
     * configured unicast address and the SD transport's local port, protocol
     * UDP (0x11). A daemon that receives events on another UDP port uses the
     * overload that takes an event endpoint.
     *
     * The two overloads make `&SdClient::subscribe_eventgroup` ambiguous.
     * Select this one with
     * `static_cast<bool (SdClient::*)(uint16_t, uint16_t, uint16_t)>(
     * &SdClient::subscribe_eventgroup)`.
     *
     * @param service_id Service ID
     * @param instance_id Service instance ID
     * @param eventgroup_id Event group ID
     * @return true if subscription request sent, false on error
     */
    bool subscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id);

    /**
     * @brief Subscribe to event group and name the UDP socket that receives events
     *
     * The IPv4 endpoint option carries `event_endpoint`'s address and port,
     * protocol UDP (0x11). The port is the assigned event-socket port; port 0
     * is rejected and nothing is stored.
     *
     * @param service_id Service ID
     * @param instance_id Service instance ID
     * @param eventgroup_id Event group ID
     * @param event_endpoint Event socket, not the SD socket
     * @return true if subscription request sent, false on error
     */
    bool subscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id,
                              const transport::Endpoint& event_endpoint);

    /**
     * @brief Unsubscribe from event group
     *
     * @param service_id Service ID
     * @param instance_id Service instance ID
     * @param eventgroup_id Event group ID
     * @return true if unsubscription request sent, false on error
     */
    bool unsubscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id);

    /**
     * @brief Query eventgroup subscription state
     *
     * @return PENDING_ACK after Subscribe is sent, SUBSCRIBED after Ack (TTL>0),
     *         REJECTED after Nack (TTL=0), REQUESTED if never subscribed
     */
    SubscriptionState get_eventgroup_subscription_state(uint16_t service_id, uint16_t instance_id,
                                                       uint16_t eventgroup_id) const;

    /**
     * @brief Get currently available services
     *
     * @param service_id Service to query (0 = all services)
     * @return Vector of available service instances
     */
    platform::Vector<ServiceInstance> get_available_services(uint16_t service_id = 0) const;

    /**
     * @brief Check if client is initialized and ready
     *
     * @return true if ready for SD operations
     */
    bool is_ready() const;

    /**
     * @brief Get client statistics
     *
     * @return Statistics about SD operations
     */
    struct OPENSOMEIP_API Statistics {
        uint32_t find_requests_sent{0};
        uint32_t services_found{0};
        uint32_t services_lost{0};
        uint32_t subscriptions_active{0};
        uint32_t eventgroup_subscriptions{0};
    };
    Statistics get_statistics() const;

private:
#ifdef SOMEIP_STATIC_ALLOC
    /** @implements REQ_PLATFORM_STATIC_005 */
    alignas(alignof(std::max_align_t)) char impl_storage_[SOMEIP_PIMPL_SDCLIENT_SIZE];
    SdClientImpl* impl() noexcept { return reinterpret_cast<SdClientImpl*>(impl_storage_); }
    const SdClientImpl* impl() const noexcept { return reinterpret_cast<const SdClientImpl*>(impl_storage_); }
#else
    std::unique_ptr<SdClientImpl> impl_;
    SdClientImpl* impl() noexcept { return impl_.get(); }
    const SdClientImpl* impl() const noexcept { return impl_.get(); }
#endif
};

}  // namespace someip::sd

#endif // SOMEIP_SD_CLIENT_H
