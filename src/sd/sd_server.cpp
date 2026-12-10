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

#include "sd/sd_server.h"
#include "sd/sd_session_state.h"

// NOLINTNEXTLINE(misc-include-cleaner) - placement new used under SOMEIP_STATIC_ALLOC
#include <new>

#include "common/result.h"
// NOLINTNEXTLINE(misc-include-cleaner) - platform::String via containers dispatch header
#include "platform/containers.h"
#include "platform/thread.h"
#include "sd/sd_message.h"
#include "sd/sd_types.h"
#include "someip/message.h"
#include "someip/types.h"
#include "transport/endpoint.h"
#include "transport/multicast_transport.h"
#include "transport/transport.h"
#include "transport/udp_transport.h"
#include "../transport/transport_session.h"
// NOLINTNEXTLINE(misc-include-cleaner) - someip_hton*/someip_ntoh* macros from byteorder_impl.h
#include "platform/byteorder.h"
// NOLINTNEXTLINE(misc-include-cleaner) - someip_inet_*/AF_INET/in_addr via net_impl.h
#include "platform/net.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace someip::sd {

// NOLINTBEGIN(misc-include-cleaner) - someip_hton*/someip_inet_*/in_addr_t are macros/types from
// platform/byteorder.h and platform/net.h that misc-include-cleaner cannot trace.

namespace {

transport::UdpTransportConfig make_sd_transport_config(const SdConfig& config) {
    transport::UdpTransportConfig cfg;
    cfg.reuse_port = true;
    cfg.multicast_interface = config.unicast_address;
    return cfg;
}

}  // namespace

/**
 * @brief Service Discovery Server implementation
 * @implements REQ_ARCH_001
 * @implements REQ_ARCH_002
 * @satisfies feat_req_someipsd_200
 * @satisfies feat_req_someipsd_201
 * @satisfies feat_req_someipsd_202
 */
class SdServerImpl : public transport::ITransportListener {
public:
    explicit SdServerImpl(const SdConfig& config, SdSessionState* sessions = nullptr)
        : config_(config),
          transport_session_(transport::Endpoint("0.0.0.0", config.multicast_port),
                             make_sd_transport_config(config)),
          transport_(transport_session_.get()),
          multicast_(transport_session_.multicast()),
          running_(false),
          sessions_(sessions) {
    }

    SdServerImpl(const SdConfig& config, transport::ITransport& transport,
                 SdSessionState* sessions = nullptr)
        : config_(config),
          transport_session_(transport),
          transport_(transport_session_.get()),
          multicast_(transport_session_.multicast()),
          running_(false),
          sessions_(sessions) {
    }

    ~SdServerImpl() override
    {
#ifdef __cpp_exceptions
        try {
            shutdown();
        } catch (...) {}  // NOLINT(bugprone-empty-catch) destructor must not throw
#else
        shutdown();
#endif
    }

    SdServerImpl(const SdServerImpl&) = delete;
    SdServerImpl& operator=(const SdServerImpl&) = delete;
    SdServerImpl(SdServerImpl&&) = delete;
    SdServerImpl& operator=(SdServerImpl&&) = delete;

    /** @implements REQ_SD_080, REQ_SD_080_E01, REQ_SD_081, REQ_SD_082, REQ_SD_083, REQ_SD_083_E01, REQ_SD_084 */
    bool initialize() {
        if (running_) {
            return true;
        }

        if (multicast_ == nullptr) {
            return false;
        }

        if (transport_session_.start(*this) != Result::SUCCESS) {
            return false;
        }

        // Join multicast group for SD messages. Failure is not fatal — the server
        // still answers unicast SD — but it must be visible and re-attempted by
        // the offer timer rather than reported as a healthy start.
        {
            platform::ScopedLock const lock(sd_multicast_mutex_);
            if (join_multicast_group()) {
                sd_multicast_.note_join_success();
            } else {
                sd_multicast_.note_join_failure(rejoin_config(), MulticastMembership::clock::now());
            }
        }

        running_ = true;

        // Start offer timer
        start_offer_timer();

        return true;
    }

    /**
     * @brief Local SD multicast membership state
     * @implements REQ_TRANSPORT_011_E01
     */
    MulticastState multicast_state() const {
        platform::ScopedLock const lock(sd_multicast_mutex_);
        return sd_multicast_.state();
    }

    /** @implements REQ_SD_090, REQ_SD_091, REQ_SD_092, REQ_SD_093, REQ_SD_094 */
    Result get_transport_result() const {
        return transport_session_.result();
    }

    void shutdown() {
        if (!running_) {
            transport_session_.stop();
            return;
        }

        running_ = false;

        // Stop offer timer
        stop_offer_timer();

        // Send stop offer messages for all services
        send_stop_offer_messages();

        // Clear offered services. The lock must be released before the transport stops:
        // stop() joins the receive thread, which may be waiting for this lock to answer a
        // FindService.
        {
            platform::ScopedLock const lock(offered_services_mutex_);
            offered_services_.clear();
        }

        // Leave multicast group (cancels any pending re-attempt)
        leave_multicast_group();

        transport_session_.stop();
    }

    /** @implements REQ_SD_100, REQ_SD_101, REQ_SD_102, REQ_SD_103, REQ_SD_110, REQ_SD_111, REQ_SD_112, REQ_SD_113, REQ_SD_130, REQ_SD_140, REQ_SD_141, REQ_SD_142, REQ_SD_150, REQ_SD_151, REQ_SD_152 */
    bool offer_service(const ServiceInstance& instance,
                      const platform::String<>& unicast_endpoint,
                      const platform::String<>& multicast_endpoint,
                      const platform::Vector<uint16_t>& eventgroup_ids) {
        if (!unicast_endpoint.empty()) {
            platform::String<> tmp_ip;
            uint16_t tmp_port = 0;
            if (!parse_endpoint_string(unicast_endpoint, tmp_ip, tmp_port)) {
                return false;
            }
        }

        platform::ScopedLock const lock(offered_services_mutex_);

        const auto it = std::find_if(offered_services_.begin(), offered_services_.end(),
            [&](const OfferedService& svc) {
                return svc.instance.service_id == instance.service_id &&
                       svc.instance.instance_id == instance.instance_id;
            });

        if (it != offered_services_.end()) {
            return false;
        }

        // Check service list limit (REQ_SD_040_E01)
        if (offered_services_.size() >= config_.max_services) {
            // Evict oldest service (LRU policy)
            if (!offered_services_.empty()) {
                offered_services_.erase(offered_services_.begin());
            }
        }

        if (offered_services_.size() >= offered_services_.max_size()) {
            return false;
        }

        OfferedService offered;
        offered.instance = instance;
        if (offered.instance.ttl_seconds == 0) {
            const auto default_ttl_s = static_cast<uint32_t>(config_.ttl.count() / 1000);
            if (default_ttl_s == 0) {
                return false;
            }
            offered.instance.ttl_seconds = default_ttl_s;
        }
        offered.unicast_endpoint = unicast_endpoint;
        offered.multicast_endpoint = multicast_endpoint;
        offered.last_offer_time = std::chrono::steady_clock::now();
        offered.initial_offer_sent = false;
        offered.initial_offer_due = offered.last_offer_time +
            std::chrono::milliseconds(pick_initial_wait_ms(config_));
        for (const uint16_t eg_id : eventgroup_ids) {
            OfferedEventGroup eg;
            eg.eventgroup_id = eg_id;
            offered.eventgroups.push_back(eg);
        }

        offered_services_.push_back(std::move(offered));

        return true;
    }

    /** @implements REQ_SD_220, REQ_SD_221, REQ_SD_222, REQ_SD_223, REQ_SD_250, REQ_SD_251, REQ_SD_260 */
    bool stop_offer_service(uint16_t service_id, uint16_t instance_id) {
        platform::ScopedLock const lock(offered_services_mutex_);

        const auto it = std::find_if(offered_services_.begin(), offered_services_.end(),
            [&](const OfferedService& svc) {
                return svc.instance.service_id == service_id &&
                       svc.instance.instance_id == instance_id;
            });

        if (it == offered_services_.end()) {
            return false;
        }

        // Send stop offer message
        send_service_stop_offer(*it);

        offered_services_.erase(it);
        return true;
    }

    /** @implements REQ_SD_270, REQ_SD_272, REQ_SD_273 */
    bool update_service_ttl(uint16_t service_id, uint16_t instance_id, uint32_t ttl_seconds) {
        platform::ScopedLock const lock(offered_services_mutex_);

        const auto it = std::find_if(offered_services_.begin(), offered_services_.end(),
            [&](const OfferedService& svc) {
                return svc.instance.service_id == service_id &&
                       svc.instance.instance_id == instance_id;
            });

        if (it == offered_services_.end()) {
            return false;
        }

        it->instance.ttl_seconds = ttl_seconds;
        return true;
    }

    /** @implements REQ_SD_115, REQ_SD_115_E01, REQ_SD_115_E02, REQ_SD_117, REQ_SD_118, REQ_SD_119, REQ_SD_119_E01, REQ_SD_272 */
    bool handle_eventgroup_subscription(uint16_t service_id, uint16_t instance_id,
                                       uint16_t eventgroup_id, const platform::String<>& client_address,
                                       bool acknowledge, uint32_t ttl_seconds = 3600) {
        EventGroupEntry request(EntryType::SUBSCRIBE_EVENTGROUP);
        request.set_service_id(service_id);
        request.set_instance_id(instance_id);
        request.set_eventgroup_id(eventgroup_id);
        request.set_major_version(0x01);
        request.set_ttl(ttl_seconds);

        platform::String<> client_ip = client_address;
        uint16_t client_port = config_.unicast_port;
        if (client_address.find(':') != platform::String<>::npos) {
            if (!parse_endpoint_string(client_address, client_ip, client_port)) {
                return false;
            }
        }
        transport::Endpoint const client_ep(client_ip, client_port);
        return send_subscribe_response(request, client_ep, acknowledge, ttl_seconds, client_ep);
    }

    void set_subscription_accepted_callback(SdServer::SubscriptionAcceptedCallback callback) {
        platform::ScopedLock const lock(callback_mutex_);
        subscription_accepted_cb_ = std::move(callback);
    }

    platform::Vector<ServiceInstance> get_offered_services() const {
        platform::ScopedLock const lock(offered_services_mutex_);
        platform::Vector<ServiceInstance> result;
        result.reserve(offered_services_.size());

        for (const auto& service : offered_services_) {
            result.push_back(service.instance);
        }

        return result;
    }

    bool is_ready() const {
        return running_ && transport_.is_connected();
    }

    SdServer::Statistics get_statistics() const {
        // TODO: Implement statistics tracking
        return SdServer::Statistics{};
    }

private:
    struct OfferedService {
        ServiceInstance instance;
        platform::String<> unicast_endpoint;
        platform::String<> multicast_endpoint;
        std::chrono::steady_clock::time_point last_offer_time;
        std::chrono::steady_clock::time_point initial_offer_due;
        bool initial_offer_sent{false};
        uint8_t repetition_index{0};
        bool in_main_phase{false};
        platform::Vector<OfferedEventGroup> eventgroups;
    };

    static bool parse_endpoint_string(const platform::String<>& endpoint_str,
                                       platform::String<>& ip_out, uint16_t& port_out) {
        const size_t colon_pos = endpoint_str.find(':');
        if (colon_pos == platform::String<>::npos || colon_pos == 0) {
            return false;
        }

        const platform::String<> ip_str = endpoint_str.substr(0, colon_pos);
        const platform::String<> port_str = endpoint_str.substr(colon_pos + 1);

        if (port_str.empty()) {
            return false;
        }

        for (const char c : port_str) {
            if (c < '0' || c > '9') {
                return false;
            }
        }

        long port_val = 0;
        for (const char c : port_str) {
            port_val = port_val * 10 + (c - '0');
            if (port_val > 65535) {
                return false;
            }
        }

        if (port_val <= 0 || port_val > 65535) {
            return false;
        }

        int octet_count = 0;
        int octet_val = -1;
        for (const char c : ip_str) {
            if (c == '.') {
                if (octet_val < 0 || octet_val > 255) {
                    return false;
                }
                ++octet_count;
                octet_val = -1;
            } else if (c >= '0' && c <= '9') {
                octet_val = (octet_val < 0 ? 0 : octet_val * 10) + (c - '0');
            } else {
                return false;
            }
        }
        if (octet_val < 0 || octet_val > 255 || octet_count != 3) {
            return false;
        }

        ip_out = ip_str;
        port_out = static_cast<uint16_t>(port_val);
        return true;
    }

    MulticastRejoinConfig rejoin_config() const {
        MulticastRejoinConfig cfg;
        cfg.max_attempts = config_.multicast_rejoin_max_attempts;
        cfg.interval = config_.multicast_rejoin_interval;
        return cfg;
    }

    bool join_multicast_group() {
        if (multicast_ == nullptr) {
            return false;
        }
        return multicast_->join_multicast_group(config_.multicast_address) == Result::SUCCESS;
    }

    void leave_multicast_group() {
        if (multicast_ != nullptr) {
            (void)multicast_->leave_multicast_group(config_.multicast_address);
        }
        platform::ScopedLock const lock(sd_multicast_mutex_);
        sd_multicast_.cancel();
    }

    /** @implements REQ_TRANSPORT_011_E03 */
    void retry_multicast_join_if_pending() {
        platform::ScopedLock const lock(sd_multicast_mutex_);
        if (!sd_multicast_.is_retrying()) {
            return;
        }
        const auto now = MulticastMembership::clock::now();
        if (!sd_multicast_.due(now)) {
            return;
        }
        const bool ok = join_multicast_group();
        sd_multicast_.note_rejoin_result(ok, rejoin_config(), now);
    }

    /** @implements REQ_SD_250, REQ_SD_251, REQ_SD_260 */
    void start_offer_timer() {
        if (offer_timer_thread_ && offer_timer_thread_->joinable()) {
            return;
        }

        offer_timer_thread_.emplace([this]() {
            while (running_) {
                retry_multicast_join_if_pending();

                auto sleep_time = send_due_offers();
                {
                    platform::ScopedLock const lock(sd_multicast_mutex_);
                    const auto now = MulticastMembership::clock::now();
                    if (const auto until = sd_multicast_.time_until_retry(now)) {
                        if (*until < sleep_time) {
                            sleep_time = *until;
                        }
                    }
                }

                if (!running_) {
                    break;
                }

                platform::this_thread::sleep_for(sleep_time);
            }
        });
    }

    void stop_offer_timer() {
        if (offer_timer_thread_ && offer_timer_thread_->joinable()) {
            offer_timer_thread_->join();
        }
    }

    /** @implements REQ_SD_111, REQ_SD_112, REQ_SD_250, REQ_SD_251, REQ_SD_260
     *  @returns Duration to sleep before the next offer is due.
     */
    std::chrono::milliseconds send_due_offers() {
        platform::ScopedLock const lock(offered_services_mutex_);

        static constexpr auto IDLE_SLEEP = std::chrono::milliseconds(500);
        auto next_wakeup = IDLE_SLEEP;

        const auto now = std::chrono::steady_clock::now();
        for (auto& service : offered_services_) {
            if (!service.initial_offer_sent) {
                if (now >= service.initial_offer_due) {
                    send_service_offer(service);
                    service.last_offer_time = now;
                    service.initial_offer_sent = true;
                    if (sd_repetition_phase_done(config_, 0)) {
                        service.in_main_phase = true;
                        next_wakeup = std::min(next_wakeup, config_.cyclic_offer);
                    } else {
                        next_wakeup = std::min(next_wakeup,
                            sd_repetition_interval(config_, service.repetition_index));
                    }
                } else {
                    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                        service.initial_offer_due - now);
                    next_wakeup = std::min(next_wakeup, remaining);
                }
                continue;
            }

            const auto time_since_last_offer = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - service.last_offer_time);

            if (!service.in_main_phase) {
                const auto delay = sd_repetition_interval(config_, service.repetition_index);
                if (time_since_last_offer >= delay) {
                    send_service_offer(service);
                    service.last_offer_time = now;
                    if (service.repetition_index < 255U) {
                        ++service.repetition_index;
                    }
                    if (sd_repetition_phase_done(config_, service.repetition_index)) {
                        service.in_main_phase = true;
                        next_wakeup = std::min(next_wakeup, config_.cyclic_offer);
                    } else {
                        next_wakeup = std::min(next_wakeup,
                            sd_repetition_interval(config_, service.repetition_index));
                    }
                } else {
                    const auto remaining = delay - time_since_last_offer;
                    next_wakeup = std::min(next_wakeup, remaining);
                }
                continue;
            }

            if (time_since_last_offer >= config_.cyclic_offer) {
                send_service_offer(service);
                service.last_offer_time = now;
                next_wakeup = std::min(next_wakeup, config_.cyclic_offer);
            } else {
                const auto remaining = config_.cyclic_offer - time_since_last_offer;
                next_wakeup = std::min(next_wakeup, remaining);
            }
        }

        if (next_wakeup < std::chrono::milliseconds(1)) {
            next_wakeup = std::chrono::milliseconds(1);
        }

        return next_wakeup;
    }

    void send_stop_offer_messages() {
        platform::ScopedLock const lock(offered_services_mutex_);

        for (const auto& service : offered_services_) {
            send_service_stop_offer(service);
        }
    }

    /** @implements REQ_SD_110, REQ_SD_111, REQ_SD_112, REQ_SD_113, REQ_SD_130, REQ_SD_140, REQ_SD_141, REQ_SD_142, REQ_SD_150, REQ_SD_151, REQ_SD_152 */
    void send_service_offer(const OfferedService& service) {
        if (service.instance.ttl_seconds == 0) {
            return;
        }

        // Create offer service entry
        ServiceEntry offer_entry(EntryType::OFFER_SERVICE);
        offer_entry.set_service_id(service.instance.service_id);
        offer_entry.set_instance_id(service.instance.instance_id);
        offer_entry.set_major_version(service.instance.major_version);
        offer_entry.set_minor_version(service.instance.minor_version);
        offer_entry.set_ttl(service.instance.ttl_seconds);
        offer_entry.set_index1(0);
        offer_entry.set_num_opts1(1);

        SdMessage sd_message;
        sd_message.add_entry(std::move(offer_entry));

        IPv4EndpointOption endpoint_option;

        platform::String<> ep_ip;
        uint16_t ep_port = 0;
        if (parse_endpoint_string(service.unicast_endpoint, ep_ip, ep_port)) {
            endpoint_option.set_ipv4_address_from_string(ep_ip);
            endpoint_option.set_port(ep_port);
            endpoint_option.set_protocol(service.instance.protocol);
        } else {
            return;
        }

        sd_message.add_option(std::move(endpoint_option));

        const transport::Endpoint multicast_endpoint(config_.multicast_address, config_.multicast_port);
        static_cast<void>(commit_multicast_send(sd_message, multicast_endpoint));
    }

    /** @implements REQ_SD_220, REQ_SD_221, REQ_SD_222, REQ_SD_223 */
    void send_service_stop_offer(const OfferedService& service) {
        // Same entry as the Offer this stops, except TTL is 0. The endpoint
        // option is the one Offer attached (address, port, instance protocol).
        ServiceEntry stop_entry(EntryType::STOP_OFFER_SERVICE);
        stop_entry.set_service_id(service.instance.service_id);
        stop_entry.set_instance_id(service.instance.instance_id);
        stop_entry.set_major_version(service.instance.major_version);
        stop_entry.set_minor_version(service.instance.minor_version);
        stop_entry.set_ttl(0);  // TTL = 0 means stop offering
        stop_entry.set_index1(0);
        stop_entry.set_num_opts1(1);

        SdMessage sd_message;
        sd_message.add_entry(std::move(stop_entry));

        IPv4EndpointOption endpoint_option;
        platform::String<> ep_ip;
        uint16_t ep_port = 0;
        if (parse_endpoint_string(service.unicast_endpoint, ep_ip, ep_port)) {
            endpoint_option.set_ipv4_address_from_string(ep_ip);
            endpoint_option.set_port(ep_port);
            endpoint_option.set_protocol(service.instance.protocol);
        } else {
            return;
        }
        sd_message.add_option(std::move(endpoint_option));

        const transport::Endpoint multicast_endpoint(config_.multicast_address, config_.multicast_port);
        static_cast<void>(commit_multicast_send(sd_message, multicast_endpoint));
    }

    /** @implements REQ_SD_290, REQ_SD_292, REQ_SD_818, REQ_MSG_032, REQ_MSG_032_E02
     *  @satisfies feat_req_someipsd_818
     */
    void on_message_received(MessagePtr message, const transport::Endpoint& sender) override {
        on_message_received(message, sender, transport::Endpoint("", 0));
    }

    void on_message_received(const MessagePtr& message, const transport::Endpoint& sender,
                            const transport::Endpoint& destination) override {
        // Check if this is an SD message (service ID 0xFFFF)
        if (message->get_service_id() != 0xFFFF) {
            return;
        }

        // vsomeip service_discovery_impl::check_static_header_fields drops a
        // protocol version other than 0x01 and does not send an error.
        if (message->get_protocol_version() != SOMEIP_SD_PROTOCOL_VERSION) {
            return;
        }

        // Parse SD message
        SdMessage sd_message;
        if (!sd_message.deserialize(message->get_payload())) {
            return;
        }

        const bool dest_unknown = destination.get_address().empty();
        // Unknown dest (Win32/lwIP/Zephyr without PKTINFO) is treated as unicast so
        // Subscribe still works on those backends. Multicast Subscribe is ignored
        // only when the destination is known to be the SD multicast group.
        const bool via_multicast = !dest_unknown &&
            (destination.is_multicast() || destination.get_address() == config_.multicast_address);

        // Process SD entries
        process_sd_entries(sd_message, sender, via_multicast);
    }

    void on_connection_lost(const transport::Endpoint& /*endpoint*/) override {
        // TODO: Handle connection loss
    }

    void on_connection_established(const transport::Endpoint& /*endpoint*/) override {
        // TODO: Handle connection establishment
    }

    void on_error(Result /*error*/) override {
        // TODO: Handle transport errors
    }

    /** @implements REQ_SD_300, REQ_SD_312, REQ_SD_818, REQ_SD_1084, REQ_SD_343
     *  @satisfies feat_req_someipsd_1084, feat_req_someipsd_1151 */
    void process_sd_entries(const SdMessage& message, const transport::Endpoint& sender,
                           bool via_multicast) {
        platform::String<> sd_address;
        uint16_t sd_port = 0;
        transport::Endpoint reply_to = sender;
        if (sender.is_ipv6()) {
            if (message.ipv6_sd_endpoint(sd_address, sd_port)) {
                reply_to = transport::Endpoint(sd_address, sd_port);
            }
        }
        else if (message.ipv4_sd_endpoint(sd_address, sd_port) &&
                 sd_address_in_configured_subnet(config_, sd_address)) {
            reply_to = transport::Endpoint(sd_address, sd_port);
        }

        for (const auto& entry_var : message.get_entries()) {
            const SdEntry* entry = get_entry_ptr(entry_var);
            if (message.entry_references_endpoint_outside_subnet(*entry, config_)) {
                continue;
            }
            switch (entry->get_type()) {
                case EntryType::FIND_SERVICE:
                    if (const auto* se = std::get_if<ServiceEntry>(&entry_var)) {
                        handle_find_service(*se, reply_to);
                    }
                    break;
                case EntryType::SUBSCRIBE_EVENTGROUP:
                    if (via_multicast) {
                        break;
                    }
                    if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                        handle_eventgroup_subscription_request(*eg, message, sender, reply_to);
                    }
                    break;
                default:
                    break;
            }
        }
    }

    /** @implements REQ_SD_330, REQ_SD_341, REQ_SD_342, REQ_SD_343, REQ_SD_344, REQ_SD_345 */
    void handle_find_service(const ServiceEntry& find_entry, const transport::Endpoint& sender) {
        platform::ScopedLock const lock(offered_services_mutex_);

        // Check if we offer the requested service
        for (const auto& service : offered_services_) {
            if (service.instance.service_id == find_entry.get_service_id() &&
                (find_entry.get_instance_id() == 0xFFFF ||  // Any instance
                 service.instance.instance_id == find_entry.get_instance_id())) {

                // Send unicast offer to the finder
                send_service_offer_to_client(service, sender);
                break;
            }
        }
    }

    /** @implements REQ_SD_347, REQ_SD_349, REQ_SD_350, REQ_SD_351, REQ_SD_352, REQ_SD_353, REQ_SD_354
     *  @implements REQ_SD_848, REQ_SD_1084
     *  @satisfies feat_req_someipsd_848, feat_req_someipsd_1084 */
    void handle_eventgroup_subscription_request(const EventGroupEntry& subscription_entry,
                                               const SdMessage& message,
                                               const transport::Endpoint& sender,
                                               const transport::Endpoint& reply_to) {
        const uint16_t service_id = subscription_entry.get_service_id();
        const uint16_t instance_id = subscription_entry.get_instance_id();
        const uint16_t eventgroup_id = subscription_entry.get_eventgroup_id();
        const uint32_t ttl = subscription_entry.get_ttl();

        if (message.entry_references_ipv4_sd_endpoint(subscription_entry) ||
            message.entry_references_ipv6_sd_endpoint(subscription_entry)) {
            send_subscribe_nack(subscription_entry, reply_to);
            return;
        }

        if (ttl == 0) {
            handle_stop_subscribe(subscription_entry, reply_to);
            return;
        }

        bool nack = false;
        {
            platform::ScopedLock const lock(offered_services_mutex_);
            const auto svc_it = std::find_if(offered_services_.begin(), offered_services_.end(),
                [&](const OfferedService& svc) {
                    return svc.instance.service_id == service_id &&
                           svc.instance.instance_id == instance_id;
                });
            if (svc_it == offered_services_.end()) {
                nack = true;
            } else {
                bool eventgroup_found = false;
                for (const auto& eg : svc_it->eventgroups) {
                    if (eg.eventgroup_id == eventgroup_id) {
                        eventgroup_found = true;
                        break;
                    }
                }
                if (!eventgroup_found && !svc_it->eventgroups.empty()) {
                    nack = true;
                }
            }
        }
        if (nack) {
            send_subscribe_nack(subscription_entry, reply_to);
            return;
        }

        platform::String<> event_ip = sender.get_address();
        uint16_t event_port = sender.get_port();
        uint8_t event_protocol = 0x11;
        bool have_udp = false;
        bool have_tcp = false;
        bool have_event_endpoint = false;
        bool has_conflicting_options = false;

        auto consider_ipv4_endpoint = [&](const IPv4EndpointOption& ep) {
            const uint8_t proto = ep.get_protocol();
            if (proto == 0x11) {
                if (have_udp) {
                    has_conflicting_options = true;
                    return;
                }
                have_udp = true;
            } else if (proto == 0x06) {
                if (have_tcp) {
                    has_conflicting_options = true;
                    return;
                }
                have_tcp = true;
            } else {
                has_conflicting_options = true;
                return;
            }
            // Prefer UDP as the event-delivery endpoint when both are present.
            if (!have_event_endpoint || proto == 0x11) {
                event_ip = ep.get_ipv4_address_string();
                event_port = ep.get_port();
                event_protocol = proto;
                have_event_endpoint = true;
            }
        };

        // Entry indexes are wire indexes. A skipped option must not make the
        // next stored option look like the one the entry named.
        const auto consider_run = [&](uint8_t index, uint8_t count) {
            for (uint8_t i = 0; i < count; ++i) {
                const unsigned wire = static_cast<unsigned>(index) + static_cast<unsigned>(i);
                const SdOptionStorage* stored = message.option_at_wire_index(wire);
                if (stored == nullptr) {
                    continue;
                }
                if (const auto* ep = std::get_if<IPv4EndpointOption>(stored)) {
                    consider_ipv4_endpoint(*ep);
                    if (has_conflicting_options) {
                        return;
                    }
                }
            }
        };
        consider_run(subscription_entry.get_index1(), subscription_entry.get_num_opts1());
        consider_run(subscription_entry.get_index2(), subscription_entry.get_num_opts2());

        if (has_conflicting_options) {
            send_subscribe_nack(subscription_entry, reply_to);
            return;
        }

        if (event_port == 0) {
            send_subscribe_nack(subscription_entry, reply_to);
            return;
        }

        (void)event_protocol;
        InitialDataDelivery delivery = InitialDataDelivery::DEFAULT;
        if (message.explicit_initial_data_control()) {
            delivery = subscription_entry.get_initial_data_requested()
                ? InitialDataDelivery::REQUESTED
                : InitialDataDelivery::SUPPRESSED;
        }
        send_subscribe_response(
            subscription_entry, reply_to, true, ttl,
            transport::Endpoint(event_ip, event_port), delivery);
    }

    void handle_stop_subscribe(const EventGroupEntry& subscription_entry,
                               const transport::Endpoint& sender) {
        send_subscribe_response(subscription_entry, sender, true, 0, sender);
    }

    void send_subscribe_nack(const EventGroupEntry& entry, const transport::Endpoint& client) {
        send_subscribe_response(entry, client, false, 0, client);
    }

    /** @implements REQ_SD_272, REQ_SD_1084, REQ_SD_331
     *  @satisfies feat_req_someipsd_1084, feat_req_someipsd_1188, feat_req_someipsd_1194 */
    bool send_subscribe_response(const EventGroupEntry& request,
                                 const transport::Endpoint& reply_to,
                                 bool acknowledge, uint32_t ttl_seconds,
                                 const transport::Endpoint& event_endpoint,
                                 InitialDataDelivery initial_data = InitialDataDelivery::DEFAULT) {
        EventGroupEntry response_entry(
            acknowledge ? EntryType::SUBSCRIBE_EVENTGROUP_ACK : EntryType::SUBSCRIBE_EVENTGROUP_NACK);
        response_entry.set_service_id(request.get_service_id());
        response_entry.set_instance_id(request.get_instance_id());
        response_entry.set_eventgroup_id(request.get_eventgroup_id());
        response_entry.set_major_version(request.get_major_version());
        response_entry.set_reserved_12bit(request.get_reserved_12bit());
        response_entry.set_counter(request.get_counter());
        response_entry.set_ttl(acknowledge ? ttl_seconds : 0);

        SdMessage response_message;
        platform::String<> eventgroup_multicast;
        {
            platform::ScopedLock const lock(offered_services_mutex_);
            const auto svc_it = std::find_if(offered_services_.begin(), offered_services_.end(),
                [&](const OfferedService& svc) {
                    return svc.instance.service_id == request.get_service_id() &&
                           svc.instance.instance_id == request.get_instance_id();
                });
            if (svc_it != offered_services_.end()) {
                eventgroup_multicast = svc_it->multicast_endpoint;
            }
        }

        if (acknowledge && ttl_seconds > 0 && !eventgroup_multicast.empty()) {
            platform::String<> mc_ip;
            uint16_t mc_port = 0;
            if (parse_endpoint_string(eventgroup_multicast, mc_ip, mc_port)) {
                IPv4MulticastOption multicast_option;
                multicast_option.set_ipv4_address_from_string(mc_ip);
                multicast_option.set_port(mc_port);
                multicast_option.set_protocol(0x11);
                response_entry.set_index1(0);
                response_entry.set_num_opts1(1);
                response_message.add_entry(std::move(response_entry));
                response_message.add_option(std::move(multicast_option));
            } else {
                response_message.add_entry(std::move(response_entry));
            }
        } else {
            response_message.add_entry(std::move(response_entry));
        }

        const uint16_t session_id =
            commit_unicast_send(response_message, reply_to.get_address(), reply_to);
        if (session_id == 0) {
            return false;
        }
        if (acknowledge && ttl_seconds > 0) {
            SdServer::SubscriptionAcceptedCallback cb;
            {
                platform::ScopedLock const lock(callback_mutex_);
                cb = subscription_accepted_cb_;
            }
            if (cb) {
                cb(request.get_service_id(), request.get_instance_id(),
                   request.get_eventgroup_id(), event_endpoint, initial_data);
            }
        }
        return true;
    }

    /** @implements REQ_SD_280, REQ_SD_283 */
    void send_service_offer_to_client(const OfferedService& service, const transport::Endpoint& client) {
        if (service.instance.ttl_seconds == 0) {
            return;
        }

        ServiceEntry offer_entry(EntryType::OFFER_SERVICE);
        offer_entry.set_service_id(service.instance.service_id);
        offer_entry.set_instance_id(service.instance.instance_id);
        offer_entry.set_major_version(service.instance.major_version);
        offer_entry.set_minor_version(service.instance.minor_version);
        offer_entry.set_ttl(service.instance.ttl_seconds);
        offer_entry.set_index1(0);
        offer_entry.set_num_opts1(1);

        SdMessage sd_message;
        sd_message.add_entry(std::move(offer_entry));

        IPv4EndpointOption endpoint_option;

        platform::String<> ep_ip;
        uint16_t ep_port = 0;
        if (parse_endpoint_string(service.unicast_endpoint, ep_ip, ep_port)) {
            endpoint_option.set_ipv4_address_from_string(ep_ip);
            endpoint_option.set_port(ep_port);
            endpoint_option.set_protocol(service.instance.protocol);
        } else {
            return;
        }

        sd_message.add_option(std::move(endpoint_option));

        static_cast<void>(commit_unicast_send(sd_message, client.get_address(), client));
    }

    SdConfig config_;
    transport::detail::TransportSession transport_session_;
    transport::ITransport& transport_;
    transport::IMulticastTransport* multicast_;

    platform::Vector<OfferedService> offered_services_;
    mutable platform::Mutex offered_services_mutex_;

    std::optional<platform::Thread> offer_timer_thread_;
    MulticastMembership sd_multicast_;
    mutable platform::Mutex sd_multicast_mutex_;
    std::atomic<bool> running_;

    SdSessionIdCounter multicast_session_id_;
    platform::UnorderedMap<platform::String<>, SdSessionIdCounter, 16> unicast_session_ids_;
    mutable platform::Mutex session_id_mutex_;
    /// Non-owning. Null keeps the private counters above.
    SdSessionState* sessions_{nullptr};

    SdServer::SubscriptionAcceptedCallback subscription_accepted_cb_;
    mutable platform::Mutex callback_mutex_;

    bool submit_sd(SdMessage& sd_message, uint16_t session_id,
                   const transport::Endpoint& destination) {
        if (session_id == 0) {
            return false;
        }
        auto serialized = sd_message.serialize();
        if (serialized.empty()) {
            return false;
        }
        Message someip_message(MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
                               RequestId(SOMEIP_SD_CLIENT_ID, session_id),
                               MessageType::NOTIFICATION,
                               ReturnCode::E_OK);
        someip_message.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
        someip_message.set_payload(std::move(serialized));
        return transport_.send_message(someip_message, destination) == Result::SUCCESS;
    }

    uint16_t commit_multicast_send(SdMessage& sd_message, const transport::Endpoint& destination) {
        auto publish = [&](uint16_t session_id) {
            return submit_sd(sd_message, session_id, destination);
        };
        if (sessions_ != nullptr) {
            return sessions_->commit_multicast(sd_message, publish);
        }
        const uint16_t session_id = stamp_multicast_tx(sd_message);
        return publish(session_id) ? session_id : 0;
    }

    uint16_t commit_unicast_send(SdMessage& sd_message, const platform::String<>& peer,
                                 const transport::Endpoint& destination) {
        const platform::String<> key = canonical_ipv6_address(peer);
        auto publish = [&](uint16_t session_id) {
            return submit_sd(sd_message, session_id, destination);
        };
        if (sessions_ != nullptr) {
            return sessions_->commit_unicast(sd_message, key, publish);
        }
        const uint16_t session_id = stamp_unicast_tx(sd_message, key);
        return publish(session_id) ? session_id : 0;
    }

    uint16_t stamp_multicast_tx(SdMessage& message) {
        if (sessions_ != nullptr) {
            return sessions_->stamp_multicast(message);
        }
        platform::ScopedLock const lock(session_id_mutex_);
        apply_sd_tx_flags(message, multicast_session_id_);
        return multicast_session_id_.next();
    }

    uint16_t stamp_unicast_tx(SdMessage& message, const platform::String<>& peer) {
        if (sessions_ != nullptr) {
            return sessions_->stamp_unicast(message, peer);
        }
        platform::ScopedLock const lock(session_id_mutex_);
        if (unicast_session_ids_.size() >= unicast_session_ids_.max_size() &&
            unicast_session_ids_.find(peer) == unicast_session_ids_.end()) {
            return 0;
        }
        auto& counter = unicast_session_ids_[peer];
        apply_sd_tx_flags(message, counter);
        return counter.next();
    }

    uint16_t next_multicast_session_id() {
        platform::ScopedLock const lock(session_id_mutex_);
        return multicast_session_id_.next();
    }

    uint16_t next_unicast_session_id(const platform::String<>& peer) {
        platform::ScopedLock const lock(session_id_mutex_);
        if (unicast_session_ids_.size() >= unicast_session_ids_.max_size() &&
            unicast_session_ids_.find(peer) == unicast_session_ids_.end()) {
            return 0;
        }
        return unicast_session_ids_[peer].next();
    }
};

#ifdef SOMEIP_STATIC_ALLOC
static_assert(sizeof(SdServerImpl) <= SOMEIP_PIMPL_SDSERVER_SIZE,
              "SdServerImpl exceeds pimpl storage size; increase SOMEIP_PIMPL_SDSERVER_SIZE");
#endif

// SdServer implementation
SdServer::SdServer(const SdConfig& config)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdServerImpl(config);
}
#else
    : impl_(std::make_unique<SdServerImpl>(config)) {
}
#endif

SdServer::SdServer(const SdConfig& config, transport::ITransport& transport)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdServerImpl(config, transport);
}
#else
    : impl_(std::make_unique<SdServerImpl>(config, transport)) {
}
#endif

SdServer::SdServer(const SdConfig& config, SdSessionState& sessions)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdServerImpl(config, &sessions);
}
#else
    : impl_(std::make_unique<SdServerImpl>(config, &sessions)) {
}
#endif

SdServer::SdServer(const SdConfig& config, transport::ITransport& transport,
                   SdSessionState& sessions)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdServerImpl(config, transport, &sessions);
}
#else
    : impl_(std::make_unique<SdServerImpl>(config, transport, &sessions)) {
}
#endif

SdServer::~SdServer() {
#ifdef SOMEIP_STATIC_ALLOC
    impl()->~SdServerImpl();
#endif
}

bool SdServer::initialize() {
    return impl()->initialize();
}

Result SdServer::get_transport_result() const {
    return impl()->get_transport_result();
}

MulticastState SdServer::multicast_state() const {
    return impl()->multicast_state();
}

void SdServer::shutdown() {
    impl()->shutdown();
}

bool SdServer::offer_service(const ServiceInstance& instance,
                            const platform::String<>& unicast_endpoint,
                            const platform::String<>& multicast_endpoint,
                            const platform::Vector<uint16_t>& eventgroup_ids) {
    return impl()->offer_service(instance, unicast_endpoint, multicast_endpoint, eventgroup_ids);
}

bool SdServer::stop_offer_service(uint16_t service_id, uint16_t instance_id) {
    return impl()->stop_offer_service(service_id, instance_id);
}

bool SdServer::update_service_ttl(uint16_t service_id, uint16_t instance_id, uint32_t ttl_seconds) {
    return impl()->update_service_ttl(service_id, instance_id, ttl_seconds);
}

bool SdServer::handle_eventgroup_subscription(uint16_t service_id, uint16_t instance_id,
                                             uint16_t eventgroup_id, const platform::String<>& client_address,
                                             bool acknowledge) {
    return impl()->handle_eventgroup_subscription(service_id, instance_id, eventgroup_id,
                                                client_address, acknowledge, 3600);
}

platform::Vector<ServiceInstance> SdServer::get_offered_services() const {
    return impl()->get_offered_services();
}

bool SdServer::is_ready() const {
    return impl()->is_ready();
}

SdServer::Statistics SdServer::get_statistics() const {
    return impl()->get_statistics();
}

void SdServer::set_subscription_accepted_callback(SubscriptionAcceptedCallback callback) {
    impl()->set_subscription_accepted_callback(std::move(callback));
}

// NOLINTEND(misc-include-cleaner)

}  // namespace someip::sd
