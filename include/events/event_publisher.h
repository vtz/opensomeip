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

#ifndef SOMEIP_EVENTS_PUBLISHER_H
#define SOMEIP_EVENTS_PUBLISHER_H

#include "common/export.h"

#include "event_types.h"
#include "platform/buffer_pool.h"
#include "platform/containers.h"
#include "transport/endpoint.h"
#include "transport/message_rejection.h"
#include "transport/transport.h"

#ifdef SOMEIP_STATIC_ALLOC
#include "static_config.h"
#else
#include <memory>
#endif

namespace someip::events {

/**
 * @brief Forward declaration
 */
class EventPublisherImpl;

/**
 * @brief SOME/IP Event Publisher
 *
 * This interface allows services to publish events and field notifications
 * to subscribed clients using the SOME/IP event mechanism.
 */
class OPENSOMEIP_API EventPublisher {
   public:
    /**
     * @brief Constructor
     * @param service_id Service identifier
     * @param instance_id Service instance identifier
     * @param interface_version Service major version stamped on success responses.
     *        A request with a different version receives E_WRONG_INTERFACE_VERSION.
     */
    EventPublisher(uint16_t service_id, uint16_t instance_id, uint8_t interface_version = 0x01);

    /**
     * @brief Borrow an exclusive, stopped transport instead of creating UDP.
     * @param service_id Service identifier offering these events.
     * @param instance_id Service instance identifier.
     * @param transport Must outlive this publisher; the publisher manages start/stop.
     * @param interface_version Service major version stamped on success responses.
     * @note Local binding and transport configuration belong to the supplied backend.
     * @see transport::ITransport for the injected-transport lifecycle contract.
     */
    EventPublisher(uint16_t service_id, uint16_t instance_id, transport::ITransport& transport,
                   uint8_t interface_version = 0x01);

    /**
     * @brief Destructor
     */
    ~EventPublisher();

    // Delete copy and move operations
    EventPublisher(const EventPublisher&) = delete;
    EventPublisher& operator=(const EventPublisher&) = delete;
    EventPublisher(EventPublisher&&) = delete;
    EventPublisher& operator=(EventPublisher&&) = delete;

    /**
     * @brief Initialize the event publisher
     * @return true on success, false on failure
     */
    bool initialize();

    /**
     * @brief Shutdown the event publisher
     */
    void shutdown();

    /**
     * @brief Result of the last transport start/stop (including failed-start cleanup).
     * @return SUCCESS initially, otherwise the last lifecycle outcome; not a receive error.
     * @note Safe to query during initialize/shutdown; object destruction must be serialized.
     */
    Result get_transport_result() const;

    /**
     * @brief Register an event for publication
     *
     * @param config Event configuration
     * @return true if registered successfully, false on error.
     *         A field with no getter, no setter, and no notifier is rejected.
     *         Registering the same field notifier again replaces the previous
     *         accessor ids and keeps the stored value.
     *         A notifier field and a notifier-less field cannot share an id.
     */
    bool register_event(const EventConfig& config);

    /**
     * @brief Unregister an event
     *
     * @param event_id Event identifier to remove
     * @return true if unregistered, false if not found
     */
    bool unregister_event(uint16_t event_id);

    /**
     * @brief Update event configuration
     *
     * @param event_id Registered event id to update
     * @param config New event configuration
     * @return true if updated. false if that event is not registered, the new
     *         field has no accessor, or a new accessor id belongs to another
     *         field. Turning a field notifier off removes @p event_id and keeps
     *         the stored value on the new getter or setter.
     */
    bool update_event_config(uint16_t event_id, const EventConfig& config);

    /**
     * @brief Configure the multicast threshold for an eventgroup
     *
     * Threshold 0 unicasts to each subscriber. Threshold 1 sends one
     * multicast datagram and no unicast copy. A threshold above 1 unicasts
     * while the active subscriber count is below it and multicasts at and
     * above it. The multicast address and port come from @p config. Initial
     * field events stay unicast. The library does not copy the datagram
     * into other local processes.
     *
     * An unconfigured eventgroup stays at threshold 0. Returns false when a
     * non-zero threshold has no IPv4 multicast address, the port is 0, or
     * the eventgroup table is full.
     *
     * @implements REQ_TRANSPORT_012
     * @param config Eventgroup threshold and multicast endpoint
     * @return true if stored
     */
    bool configure_eventgroup(const EventgroupConfig& config);

    /**
     * @brief Publish an event notification
     *
     * @param event_id Event identifier
     * @param data Event data payload
     * @return true if published successfully, false on error
     */
    bool publish_event(uint16_t event_id, const platform::ByteBuffer& data);

    /**
     * @brief Publish a field notification (immediate update)
     *
     * @param event_id Field identifier
     * @param data Field data payload
     * @return true if published successfully, false on error
     */
    bool publish_field(uint16_t event_id, const platform::ByteBuffer& data);

    /**
     * @brief Local UDP endpoint. The port is assigned after initialize when bound to 0.
     */
    transport::Endpoint get_local_endpoint() const;

    /**
     * @brief Adapt or reject an incoming field setter request.
     *
     * When unset, the requested bytes are stored unchanged and the response
     * payload is that value (Message Type 0x80, Return Code E_OK).
     * ACCEPTED stores @p accepted (which may differ from the request).
     * REJECTED leaves the stored value unchanged and answers with Message Type
     * ERROR, Return Code E_NOT_OK, and the current value.
     * The hook must not throw. It is not called while the publisher lock is held.
     */
    void set_field_setter(FieldSetter setter);

    /**
     * @brief Set the default client endpoint for subscriptions that don't
     *        provide an explicit endpoint (e.g. from SD-discovered addresses).
     * @param address Client IP address
     * @param port    Client port
     */
    void set_default_client_endpoint(const platform::String<>& address, uint16_t port);

    /**
     * @brief Handle event subscription request
     *
     * @param eventgroup_id Event group being subscribed to
     * @param client_id Client identifier
     * @param filters Optional filters for selective notifications
     * @return true if subscription handled, false on error
     */
    bool handle_subscription(uint16_t eventgroup_id, uint16_t client_id,
                             const platform::Vector<EventFilter>& filters = {});

    /**
     * @brief Handle event subscription request with explicit TTL
     *
     * Per SOME/IP-SD, the server must track subscription TTL and stop
     * sending events once the TTL expires without renewal.
     *
     * @param eventgroup_id Event group being subscribed to
     * @param client_id Client identifier
     * @param ttl_seconds Subscription TTL in seconds.
     *        0 = StopSubscribeEventgroup (immediate removal).
     *        0xFFFFFF = infinite (never expires).
     * @param filters Optional filters for selective notifications
     * @return true if subscription handled, false on error
     */
    bool handle_subscription(uint16_t eventgroup_id, uint16_t client_id, uint32_t ttl_seconds,
                             const platform::Vector<EventFilter>& filters = {});

    /**
     * @brief Record a subscription and optionally send cached field values.
     *
     * `send_initial_events == false` suppresses the initial field burst even
     * when the client is new. `true` sends it even when the client is already
     * subscribed. The overloads without this flag keep the legacy rule: send
     * only for a new subscription.
     */
    bool handle_subscription(uint16_t eventgroup_id, uint16_t client_id, uint32_t ttl_seconds,
                             const platform::Vector<EventFilter>& filters,
                             bool send_initial_events);

    /**
     * @brief Handle event unsubscription
     *
     * @param eventgroup_id Event group being unsubscribed from
     * @param client_id Client identifier
     * @return true if unsubscription handled, false on error
     */
    bool handle_unsubscription(uint16_t eventgroup_id, uint16_t client_id);

    /**
     * @brief Remove subscriptions whose TTL has expired.
     *
     * Called automatically from the publish timer, but may also be invoked
     * manually for deterministic testing.
     *
     * @return Number of subscriptions removed
     */
    size_t cleanup_expired_subscriptions();

    /**
     * @brief Get registered events
     *
     * @return Vector of registered event IDs
     */
    platform::Vector<uint16_t> get_registered_events() const;

    /**
     * @brief Get active subscriptions for an event group
     *
     * @param eventgroup_id Event group identifier
     * @return Vector of subscribed client IDs
     */
    platform::Vector<uint16_t> get_subscriptions(uint16_t eventgroup_id) const;

    /**
     * @brief Check if publisher is initialized and ready
     *
     * @return true if ready for event publication
     */
    bool is_ready() const;

    /**
     * @brief Observe structural rejections of incoming messages.
     *
     * @implements REQ_TRANSPORT_026
     */
    void set_message_rejection_handler(
        platform::Function<void(const transport::MessageRejectionInfo&)> handler);

    /**
     * @brief Get publisher statistics
     *
     * @return Statistics about event publications
     */
    struct OPENSOMEIP_API Statistics {
        uint32_t events_registered{0};
        uint32_t notifications_sent{0};
        uint32_t subscriptions_active{0};
        uint32_t subscriptions_rejected{0};
        std::chrono::milliseconds average_publish_time{0};
    };
    Statistics get_statistics() const;

   private:
#ifdef SOMEIP_STATIC_ALLOC
    /** @implements REQ_PLATFORM_STATIC_005 */
    alignas(alignof(std::max_align_t)) char impl_storage_[SOMEIP_PIMPL_EVENTPUB_SIZE];
    EventPublisherImpl* impl() noexcept
    {
        return reinterpret_cast<EventPublisherImpl*>(impl_storage_);
    }
    const EventPublisherImpl* impl() const noexcept
    {
        return reinterpret_cast<const EventPublisherImpl*>(impl_storage_);
    }
#else
    std::unique_ptr<EventPublisherImpl> impl_;
    EventPublisherImpl* impl() noexcept
    {
        return impl_.get();
    }
    const EventPublisherImpl* impl() const noexcept
    {
        return impl_.get();
    }
#endif
};

}  // namespace someip::events

#endif  // SOMEIP_EVENTS_PUBLISHER_H
