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

#include "sd/sd_client.h"
#include "sd/sd_session_state.h"

// NOLINTNEXTLINE(misc-include-cleaner) - placement new used under SOMEIP_STATIC_ALLOC
#include <new>

#include "common/result.h"
// NOLINTNEXTLINE(misc-include-cleaner) - platform::UnorderedMap via containers dispatch header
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

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>

namespace someip::sd {

// NOLINTBEGIN(misc-include-cleaner) - platform::Mutex from platform/thread.h (IWYU false positives in impl).

namespace {

transport::UdpTransportConfig make_sd_transport_config(const SdConfig& config) {
    transport::UdpTransportConfig cfg;
    cfg.reuse_port = true;
    cfg.multicast_interface = config.unicast_address;
    return cfg;
}

std::atomic<void (*)()>& replay_before_commit_hook_slot() {
    static std::atomic<void (*)()> hook{nullptr};
    return hook;
}

}  // namespace

OPENSOMEIP_API void set_replay_before_commit_hook(void (*hook)()) {
    replay_before_commit_hook_slot().store(hook, std::memory_order_release);
}

/**
 * @brief Service Discovery Client implementation
 * @implements REQ_ARCH_001
 * @implements REQ_ARCH_002
 * @satisfies feat_req_someipsd_100
 * @satisfies feat_req_someipsd_101
 * @satisfies feat_req_someipsd_102
 */
class SdClientImpl : public transport::ITransportListener {
public:
    explicit SdClientImpl(const SdConfig& config, SdSessionState* sessions = nullptr)
        : config_(config),
          transport_session_(transport::Endpoint("0.0.0.0", config.multicast_port),
                             make_sd_transport_config(config)),
          transport_(transport_session_.get()),
          multicast_(transport_session_.multicast()),
          next_request_id_(1),
          running_(false),
          sessions_(sessions),
          initial_wait_until_(std::chrono::steady_clock::now()) {
    }

    SdClientImpl(const SdConfig& config, transport::ITransport& transport,
                 SdSessionState* sessions = nullptr)
        : config_(config),
          transport_session_(transport),
          transport_(transport_session_.get()),
          multicast_(transport_session_.multicast()),
          next_request_id_(1),
          running_(false),
          sessions_(sessions),
          initial_wait_until_(std::chrono::steady_clock::now()) {
    }

    ~SdClientImpl() override
    {
#ifdef __cpp_exceptions
        try {
            shutdown();
        } catch (...) {}  // NOLINT(bugprone-empty-catch) destructor must not throw
#else
        shutdown();
#endif
    }

    SdClientImpl(const SdClientImpl&) = delete;
    SdClientImpl& operator=(const SdClientImpl&) = delete;
    SdClientImpl(SdClientImpl&&) = delete;
    SdClientImpl& operator=(SdClientImpl&&) = delete;

    /** @implements REQ_SD_080, REQ_SD_081, REQ_SD_082, REQ_SD_083, REQ_SD_084 */
    bool initialize() {
        if (running_) {
            return true;
        }

        // A borrowed transport must be able to join the SD multicast group.
        if (multicast_ == nullptr) {
            return false;
        }

        if (transport_session_.start(*this) != Result::SUCCESS) {
            return false;
        }

        // Deliberately fail closed here, unlike SdServer. A client that cannot
        // receive SD multicast cannot discover anything, and initialize()
        // returning false is already an explicit, caller-visible failure.
        if (!join_multicast_group()) {
            transport_session_.stop();
            return false;
        }

        running_ = true;
        initial_wait_until_ = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(pick_initial_wait_ms(config_));
        start_maintenance_loop();
        return true;
    }

    /**
     * @brief Aggregate local eventgroup multicast state
     * @implements REQ_TRANSPORT_011_E01
     */
    MulticastState eventgroup_multicast_state() const {
        platform::ScopedLock const lock(multicast_memberships_mutex_);
        bool any_exhausted = membership_capacity_exhausted_;
        for (const auto& entry : multicast_memberships_) {
            const MulticastState s = entry.membership.state();
            if (s == MulticastState::RETRYING) {
                return MulticastState::RETRYING;
            }
            if (s == MulticastState::EXHAUSTED) {
                any_exhausted = true;
            }
        }
        return any_exhausted ? MulticastState::EXHAUSTED : MulticastState::JOINED;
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

        stop_maintenance_loop();

        {
            platform::ScopedLock const lock(subscriptions_mutex_);
            service_subscriptions_.clear();
        }

        {
            platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
            eventgroup_subscriptions_.clear();
        }
        clear_all_multicast_memberships();

        leave_multicast_group();

        transport_session_.stop();
    }

    /** @implements REQ_SD_100, REQ_SD_101, REQ_SD_102, REQ_SD_103, REQ_SD_127, REQ_SD_131, REQ_SD_210, REQ_SD_211, REQ_SD_212 */
    bool find_service(uint16_t service_id, FindServiceCallback callback,
                     std::chrono::milliseconds timeout) {

        if (!running_) {
            return false;
        }

        const uint32_t request_id = next_request_id_++;
        {
            platform::ScopedLock const lock(pending_finds_mutex_);
            if (pending_finds_.size() >= pending_finds_.max_size()) {
                return false;
            }
            pending_finds_[request_id] = {
                service_id, std::move(callback),
                std::chrono::steady_clock::now(),
                timeout.count() == 0 ? std::chrono::milliseconds(5000) : timeout
            };
        }

        // Stamp at dispatch. A Find queued for the initial wait must not take
        // a session id that a co-located sender can pass before the Find goes out.
        // Queue the service id only. SdMessage does not fit in the static pimpl.
        if (std::chrono::steady_clock::now() < initial_wait_until_) {
            platform::ScopedLock const lock(pending_finds_mutex_);
            if (pending_find_messages_.size() >= pending_find_messages_.max_size()) {
                pending_finds_.erase(request_id);
                return false;
            }
            pending_find_messages_.push_back(service_id);
            return true;
        }

        if (!transmit_find(service_id)) {
            platform::ScopedLock const lock(pending_finds_mutex_);
            pending_finds_.erase(request_id);
            return false;
        }

        return true;
    }

    /** @implements REQ_SD_114, REQ_SD_116 */
    bool subscribe_service(uint16_t service_id,
                          ServiceAvailableCallback available_callback,
                          ServiceUnavailableCallback unavailable_callback) {
        platform::ScopedLock const lock(subscriptions_mutex_);

        // Check if already subscribed
        bool const already_exists = service_subscriptions_.count(service_id) > 0;
        if (!already_exists) {
            if (service_subscriptions_.size() >= service_subscriptions_.max_size()) {
                return false;
            }
            service_subscriptions_[service_id] = {
                std::move(available_callback),
                std::move(unavailable_callback)
            };
        }
        return !already_exists;
    }

    /** @implements REQ_SD_114, REQ_SD_116, REQ_SD_116_E01, REQ_SD_116_E02 */
    bool unsubscribe_service(uint16_t service_id) {
        platform::ScopedLock const lock(subscriptions_mutex_);
        return service_subscriptions_.erase(service_id) > 0;
    }

    bool subscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id) {
        // This overload still advertises the SD socket. Callers that receive
        // events elsewhere pass that socket to the endpoint overload.
        const transport::Endpoint sd_socket(
            config_.unicast_address, transport_.get_local_endpoint().get_port());
        return subscribe_eventgroup(service_id, instance_id, eventgroup_id, sd_socket);
    }

    /** @implements REQ_SD_120_E01, REQ_SD_123_E01, REQ_SD_211, REQ_SD_230, REQ_SD_231, REQ_SD_232, REQ_SD_234, REQ_SD_240, REQ_SD_241, REQ_SD_270, REQ_SD_818, REQ_SD_331
     *  @satisfies feat_req_someipsd_818, feat_req_someipsd_322, feat_req_someipsd_1191, feat_req_someipsd_1192
     */
    bool subscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id,
                              const transport::Endpoint& event_endpoint) {
        if (!running_) {
            return false;
        }
        // The option is IPv4. An unencodable address would otherwise be sent as 0.0.0.0.
        // Port 0 is an unbound socket. The server nacks it, so do not store it.
        if (!event_endpoint.is_ipv4() || event_endpoint.get_port() == 0) {
            return false;
        }
        return commit_eventgroup_subscribe(service_id, instance_id, eventgroup_id,
                                            &event_endpoint);
    }

    bool commit_eventgroup_subscribe(uint16_t service_id, uint16_t instance_id,
                                     uint16_t eventgroup_id,
                                     const transport::Endpoint* replacement) {
        if (!running_) {
            return false;
        }

        transport::Endpoint sd_unicast;
        if (!lookup_sd_unicast(service_id, instance_id, sd_unicast)) {
            return false;
        }

        const uint64_t key = (static_cast<uint64_t>(service_id) << 32U) |
                             (static_cast<uint64_t>(instance_id) << 16U) |
                             eventgroup_id;

        // The success path already has a cached offer (lookup_sd_unicast).
        // Subscribe major version is that offer's major, not a fixed 0x01.
        // Reboot replay runs after the cache is taken and before the new
        // offer is stored, so a live subscription remains the major source.
        uint8_t offered_major = 0;
        bool have_offered_major = false;
        bool peer_explicit = false;
        {
            platform::ScopedLock const lock(available_services_mutex_);
            const auto cached = cached_services_.find(make_service_key(service_id, instance_id));
            if (cached != cached_services_.end()) {
                peer_explicit = cached->second.explicit_initial_data;
                offered_major = cached->second.instance.major_version;
                have_offered_major = true;
            }
        }

        bool request_initial = true;
        bool legacy_missed_ack = false;
        // StopSubscribe names the subscription already stored. A newer offer
        // must not invent a second major for that stop entry.
        uint8_t stop_major = offered_major;
        bool have_prior = false;
        EventGroupSubscription prior;
        uint8_t subscribe_major = offered_major;
        transport::Endpoint advertised;
        // Offer state is taken above and released before this lock.
        // commit_unicast_send then takes SdSessionState::mutex_ (or
        // session_id_mutex_) and does not take eventgroup_subscriptions_mutex_.
        // Holding this mutex through the send keeps the endpoint option and the
        // stored socket the same: a later subscribe waits, and a replay cannot
        // transmit an endpoint it copied before that subscribe.
        platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
        // Cap at membership bound in both static and dynamic builds so an
        // admitted subscription cannot outgrow multicast_memberships_.
        auto existing = eventgroup_subscriptions_.find(key);
        if (eventgroup_subscriptions_.size() >= MAX_MULTICAST_MEMBERSHIPS &&
            existing == eventgroup_subscriptions_.end()) {
            return false;
        }
        // Replay names the socket stored now. Marking requested makes the
        // initial-data decision below ask for events after a reboot.
        if (replacement == nullptr) {
            if (existing == eventgroup_subscriptions_.end()) {
                return false;
            }
            existing->second.state = SubscriptionState::REQUESTED;
        }
        EventGroupSubscription sub;
        sub.service_id = service_id;
        sub.instance_id = instance_id;
        sub.eventgroup_id = eventgroup_id;
        sub.ttl_seconds = 3600;
        sub.state = SubscriptionState::PENDING_ACK;
        // Preserve prior multicast ownership across replay / resubscribe so
        // a later ACK does not double-acquire the same group.
        if (existing != eventgroup_subscriptions_.end()) {
            have_prior = true;
            prior = existing->second;
            stop_major = existing->second.major_version;
            sub.multicast_group = existing->second.multicast_group;
            const auto& stored = existing->second;
            const bool ttl_alive = stored.ttl_seconds > 0 &&
                (std::chrono::steady_clock::now() - stored.timestamp) <
                    std::chrono::seconds(stored.ttl_seconds);
            // An active subscription is not asked for initial events again.
            // Pending, rejected, requested (including post-reboot), and
            // expired subscriptions do request them.
            if (stored.state == SubscriptionState::SUBSCRIBED && ttl_alive) {
                request_initial = false;
            } else if (stored.state == SubscriptionState::PENDING_ACK && !peer_explicit) {
                // A legacy server ignores the Initial Data Requested bit and
                // treats a repeated Subscribe as a renewal. Stop + Subscribe
                // in the same datagram makes the repetition a new subscription.
                legacy_missed_ack = true;
            }
        }
        if (replacement == nullptr) {
            sub.event_endpoint = existing->second.event_endpoint;
        } else {
            sub.event_endpoint = *replacement;
        }
        advertised = sub.event_endpoint;
        if (!have_offered_major && !have_prior) {
            return false;
        }
        if (!have_offered_major) {
            subscribe_major = stop_major;
        }
        sub.major_version = subscribe_major;
        eventgroup_subscriptions_[key] = sub;

        EventGroupEntry subscribe_entry(EntryType::SUBSCRIBE_EVENTGROUP);
        subscribe_entry.set_service_id(service_id);
        subscribe_entry.set_instance_id(instance_id);
        subscribe_entry.set_eventgroup_id(eventgroup_id);
        subscribe_entry.set_major_version(subscribe_major);
        subscribe_entry.set_ttl(3600);
        subscribe_entry.set_initial_data_requested(request_initial);

        // A legacy StopSubscribe must name the socket already registered.
        // When that socket changed, it is option 0 and the new Subscribe is option 1.
        // An unchanged socket stays a single shared option.
        const bool stop_names_prior =
            legacy_missed_ack && !(prior.event_endpoint == advertised);
        subscribe_entry.set_index1(stop_names_prior ? 1 : 0);
        subscribe_entry.set_num_opts1(1);

        SdMessage sd_message;
        if (legacy_missed_ack) {
            EventGroupEntry stop_entry(EntryType::STOP_SUBSCRIBE_EVENTGROUP);
            stop_entry.set_service_id(service_id);
            stop_entry.set_instance_id(instance_id);
            stop_entry.set_eventgroup_id(eventgroup_id);
            stop_entry.set_major_version(stop_major);
            stop_entry.set_ttl(0);
            stop_entry.set_index1(0);
            stop_entry.set_num_opts1(1);
            if (!sd_message.add_entry(std::move(stop_entry))) {
                restore_or_erase_subscription(key, have_prior, prior);
                return false;
            }
        }
        if (!sd_message.add_entry(std::move(subscribe_entry))) {
            restore_or_erase_subscription(key, have_prior, prior);
            return false;
        }

        if (stop_names_prior) {
            IPv4EndpointOption prior_option;
            prior_option.set_ipv4_address_from_string(prior.event_endpoint.get_address());
            prior_option.set_port(prior.event_endpoint.get_port());
            prior_option.set_protocol(0x11);  // UDP
            sd_message.add_option(std::move(prior_option));
        }
        IPv4EndpointOption endpoint_option;
        endpoint_option.set_ipv4_address_from_string(advertised.get_address());
        endpoint_option.set_port(advertised.get_port());
        endpoint_option.set_protocol(0x11);  // UDP
        sd_message.add_option(std::move(endpoint_option));

        const uint16_t session_id =
            commit_unicast_send(sd_message, sd_unicast.get_address(), sd_unicast);
        if (session_id == 0) {
            restore_or_erase_subscription(key, have_prior, prior);
            return false;
        }

        return true;
    }

    /** @implements REQ_SD_120_E01, REQ_SD_123_E01, REQ_SD_230, REQ_SD_231, REQ_SD_232, REQ_SD_234, REQ_SD_240, REQ_SD_818
     *  @satisfies feat_req_someipsd_818
     */
    bool unsubscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id) {
        if (!running_) {
            return false;
        }

        transport::Endpoint sd_unicast;
        if (!lookup_sd_unicast(service_id, instance_id, sd_unicast)) {
            return false;
        }

        // The live subscription is the source for StopSubscribe. Fall back to
        // the cached offer only when no subscription was stored.
        const uint64_t key = (static_cast<uint64_t>(service_id) << 32U) |
                             (static_cast<uint64_t>(instance_id) << 16U) |
                             eventgroup_id;
        uint8_t stop_major = 0;
        bool have_stop_major = false;
        {
            platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
            const auto it = eventgroup_subscriptions_.find(key);
            if (it != eventgroup_subscriptions_.end()) {
                stop_major = it->second.major_version;
                have_stop_major = true;
            }
        }
        if (!have_stop_major) {
            platform::ScopedLock const lock(available_services_mutex_);
            const auto cached = cached_services_.find(make_service_key(service_id, instance_id));
            if (cached != cached_services_.end()) {
                stop_major = cached->second.instance.major_version;
                have_stop_major = true;
            }
        }
        if (!have_stop_major) {
            return false;
        }

        EventGroupEntry unsubscribe_entry(EntryType::STOP_SUBSCRIBE_EVENTGROUP);
        unsubscribe_entry.set_service_id(service_id);
        unsubscribe_entry.set_instance_id(instance_id);
        unsubscribe_entry.set_eventgroup_id(eventgroup_id);
        unsubscribe_entry.set_major_version(stop_major);
        unsubscribe_entry.set_ttl(0);  // TTL = 0 means unsubscribe

        SdMessage sd_message;
        sd_message.add_entry(std::move(unsubscribe_entry));

        const uint16_t session_id =
            commit_unicast_send(sd_message, sd_unicast.get_address(), sd_unicast);
        const bool sent = session_id != 0;

        if (sent) {
            platform::String<> group;
            {
                platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
                const auto it = eventgroup_subscriptions_.find(key);
                if (it != eventgroup_subscriptions_.end()) {
                    group = it->second.multicast_group;
                    eventgroup_subscriptions_.erase(it);
                }
            }
            if (!group.empty()) {
                release_multicast_membership(group);
            }
        }
        return sent;
    }

    platform::Vector<ServiceInstance> get_available_services(uint16_t service_id) const {
        platform::ScopedLock const lock(available_services_mutex_);
        platform::Vector<ServiceInstance> result;

        for (const auto& service : available_services_) {
            if (service_id == 0 || service.service_id == service_id) {
                result.push_back(service);
            }
        }

        return result;
    }

    bool is_ready() const {
        return running_ && transport_.is_connected();
    }

    SubscriptionState get_eventgroup_subscription_state(uint16_t service_id, uint16_t instance_id,
                                                       uint16_t eventgroup_id) const {
        const uint64_t key = (static_cast<uint64_t>(service_id) << 32U) |
                             (static_cast<uint64_t>(instance_id) << 16U) |
                             eventgroup_id;
        platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
        const auto it = eventgroup_subscriptions_.find(key);
        if (it == eventgroup_subscriptions_.end()) {
            return SubscriptionState::REQUESTED;
        }
        return it->second.state;
    }

    SdClient::Statistics get_statistics() const {
        // TODO: Implement statistics tracking
        return SdClient::Statistics{};
    }

private:
    struct ServiceSubscription {
        ServiceAvailableCallback available_callback;
        ServiceUnavailableCallback unavailable_callback;
    };

    struct PendingFind {
        uint16_t service_id{};
        FindServiceCallback callback;
        std::chrono::steady_clock::time_point start_time;
        std::chrono::milliseconds timeout{};
    };

    struct CachedService {
        ServiceInstance instance;
        std::chrono::steady_clock::time_point received_time;
        uint16_t last_session_id{0};
        bool reboot_flag{false};
        /// Last SD message from this server advertised explicit initial-data control.
        bool explicit_initial_data{false};
    };

    /// One reception stream (multicast or unicast) on an SD endpoint.
    struct SdSessionObservation {
        bool seen{false};
        uint16_t last_session_id{0};
        bool reboot_flag{false};
    };

    /// Reboot state for one SD endpoint. The two streams have independent
    /// session counters, so they must not share an observation.
    struct RebootChannel {
        SdSessionObservation unicast;
        SdSessionObservation multicast;
    };

    static platform::String<> sd_channel_key(const platform::String<>& address, uint16_t port) {
        platform::String<> key = canonical_ipv6_address(address);
        key.push_back(':');
        uint16_t place = 10000;
        bool started = false;
        while (place > 0U) {
            const auto digit = static_cast<uint16_t>(port / place);
            if (digit != 0U || started || place == 1U) {
                key.push_back(static_cast<char>('0' + static_cast<int>(digit)));
                started = true;
            }
            port = static_cast<uint16_t>(port % place);
            place = static_cast<uint16_t>(place / 10U);
        }
        return key;
    }

    /** Drop reboot channels that no cached offer still names. Caller holds available_services_mutex_. */
    void drop_unreferenced_reboot_channels() {
        platform::Vector<platform::String<>, 32> drop;
        for (const auto& channel : reboot_channels_) {
            bool referenced = false;
            for (const auto& endpoint : sd_unicast_endpoints_) {
                if (sd_channel_key(endpoint.second.get_address(), endpoint.second.get_port()) ==
                    channel.first) {
                    referenced = true;
                    break;
                }
            }
            if (!referenced && drop.size() < drop.max_size()) {
                drop.push_back(channel.first);
            }
        }
        for (const auto& key : drop) {
            reboot_channels_.erase(key);
        }
    }

    /**
     * @brief Drop every cached offer that still names this SD endpoint.
     *
     * Caller holds available_services_mutex_. The stored unicast address stays
     * until replay finishes; the caller then drops it so a later offer can
     * reuse the slot.
     *
     * @implements REQ_SD_171
     * @satisfies feat_req_someipsd_764, feat_req_someipsd_765, feat_req_someipsd_872
     */
    void take_cached_services_for_channel(const transport::Endpoint& peer,
                                          platform::Vector<ServiceInstance, 32>& removed) {
        const platform::String<> channel = sd_channel_key(peer.get_address(), peer.get_port());
        // Match sd_unicast_endpoints_, not the overridable default vector capacity.
        platform::Vector<uint64_t, 32> keys;
        for (const auto& endpoint : sd_unicast_endpoints_) {
            if (sd_channel_key(endpoint.second.get_address(), endpoint.second.get_port()) !=
                channel) {
                continue;
            }
            if (keys.size() >= keys.max_size()) {
                break;
            }
            keys.push_back(endpoint.first);
        }

        for (const uint64_t key : keys) {
            ServiceInstance instance(static_cast<uint16_t>(key >> 16U),
                                     static_cast<uint16_t>(key & 0xFFFFU));
            const auto cached = cached_services_.find(key);
            if (cached != cached_services_.end()) {
                instance = cached->second.instance;
                cached_services_.erase(key);
            }
            const auto rm_it =
                std::remove_if(available_services_.begin(), available_services_.end(),
                               [&](const ServiceInstance& svc) {
                                   return svc.service_id == instance.service_id &&
                                          svc.instance_id == instance.instance_id;
                               });
            available_services_.erase(rm_it, available_services_.end());
            if (removed.size() < removed.max_size()) {
                removed.push_back(instance);
            }
        }
    }

    /**
     * @brief True when this datagram arrived on the SD multicast group.
     *
     * An empty destination means the stack could not report it. Those
     * datagrams share the unicast observation.
     */
    bool received_via_multicast(const transport::Endpoint& destination) const {
        if (destination.get_address().empty()) {
            return false;
        }
        return destination.is_multicast() ||
               destination.get_address() == config_.multicast_address;
    }

    /** @implements REQ_SD_1084, REQ_SD_311
     *  @satisfies feat_req_someipsd_1084 */
    bool note_reboot_channel(const transport::Endpoint& peer, uint16_t session, bool reboot_flag,
                             bool via_multicast) {
        const platform::String<> key = sd_channel_key(peer.get_address(), peer.get_port());
        const auto it = reboot_channels_.find(key);
        if (it == reboot_channels_.end()) {
            if (reboot_channels_.size() >= reboot_channels_.max_size()) {
                drop_unreferenced_reboot_channels();
            }
            if (reboot_channels_.size() >= reboot_channels_.max_size()) {
                return false;
            }
            RebootChannel created;
            SdSessionObservation& slot = via_multicast ? created.multicast : created.unicast;
            slot.seen = true;
            slot.last_session_id = session;
            slot.reboot_flag = reboot_flag;
            reboot_channels_[key] = created;
            return false;
        }

        SdSessionObservation& slot = via_multicast ? it->second.multicast : it->second.unicast;
        SdSessionObservation& other = via_multicast ? it->second.unicast : it->second.multicast;
        if (!slot.seen) {
            slot.seen = true;
            slot.last_session_id = session;
            slot.reboot_flag = reboot_flag;
            return false;
        }
        const bool detected = sd_reboot_detected(
            true, slot.reboot_flag, slot.last_session_id, reboot_flag, session);
        slot.last_session_id = session;
        slot.reboot_flag = reboot_flag;
        if (detected) {
            // This reboot already clears the peer. The other stream's next
            // datagram is the first observation after that, not a second clear.
            other = SdSessionObservation{};
        }
        return detected;
    }

    void start_maintenance_loop() {
        if (maintenance_thread_ && maintenance_thread_->joinable()) {
            return;
        }
        maintenance_thread_.emplace([this]() {
            while (running_) {
                platform::this_thread::sleep_for(std::chrono::milliseconds(20));
                if (!running_) { break; }
                flush_pending_finds();
                process_find_timeouts();
                process_ttl_expiry();
                retry_pending_multicast_joins();
            }
        });
    }

    void stop_maintenance_loop() {
        if (maintenance_thread_ && maintenance_thread_->joinable()) {
            maintenance_thread_->join();
        }
    }

    void process_find_timeouts() {
        platform::Vector<FindServiceCallback> timed_out_cbs;
        {
            platform::ScopedLock const lock(pending_finds_mutex_);
            auto const now = std::chrono::steady_clock::now();
            for (auto it = pending_finds_.begin(); it != pending_finds_.end(); ) {
                auto const elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - it->second.start_time);
                if (elapsed >= it->second.timeout) {
                    if (it->second.callback) {
                        timed_out_cbs.push_back(it->second.callback);
                    }
                    it = pending_finds_.erase(it);
                } else {
                    ++it;
                }
            }
        }
        for (const auto& cb : timed_out_cbs) {
            cb(platform::Vector<ServiceInstance>{});
        }
    }

    void process_ttl_expiry() {
        platform::Vector<ServiceInstance> expired;
        {
            platform::ScopedLock const lock(available_services_mutex_);
            auto const now = std::chrono::steady_clock::now();
            for (auto it = cached_services_.begin(); it != cached_services_.end(); ) {
                if (it->second.instance.ttl_seconds > 0) {
                    auto const age = std::chrono::duration_cast<std::chrono::seconds>(
                        now - it->second.received_time);
                    if (age.count() >= static_cast<long long>(it->second.instance.ttl_seconds)) {
                        expired.push_back(it->second.instance);
                        const auto rm_it = std::remove_if(
                            available_services_.begin(), available_services_.end(),
                            [&](const ServiceInstance& svc) {
                                return svc.service_id == it->second.instance.service_id &&
                                       svc.instance_id == it->second.instance.instance_id;
                            });
                        available_services_.erase(rm_it, available_services_.end());
                        it = cached_services_.erase(it);
                        continue;
                    }
                }
                ++it;
            }
        }
        for (const auto& inst : expired) {
            ServiceUnavailableCallback unavail_cb;
            {
                platform::ScopedLock const lock(subscriptions_mutex_);
                const auto sub_it = service_subscriptions_.find(inst.service_id);
                if (sub_it != service_subscriptions_.end() && sub_it->second.unavailable_callback) {
                    unavail_cb = sub_it->second.unavailable_callback;
                }
            }
            if (unavail_cb) {
                unavail_cb(inst);
            }
        }
    }

    static uint64_t make_service_key(uint16_t service_id, uint16_t instance_id) {
        return (static_cast<uint64_t>(service_id) << 16U) | instance_id;
    }

    MulticastRejoinConfig rejoin_config() const {
        MulticastRejoinConfig cfg;
        cfg.max_attempts = config_.multicast_rejoin_max_attempts;
        cfg.interval = config_.multicast_rejoin_interval;
        return cfg;
    }

    bool join_multicast_group() {
        return join_group(config_.multicast_address) == Result::SUCCESS;
    }

    void leave_multicast_group() {
        (void)leave_group(config_.multicast_address);
    }

    Result join_group(const platform::String<>& group) {
        if (multicast_ == nullptr) {
            return Result::NOT_IMPLEMENTED;
        }
        return multicast_->join_multicast_group(group);
    }

    Result leave_group(const platform::String<>& group) {
        if (multicast_ == nullptr) {
            return Result::NOT_IMPLEMENTED;
        }
        return multicast_->leave_multicast_group(group);
    }

    struct OwnedMulticastMembership {
        platform::String<> group;
        MulticastMembership membership;
        uint8_t owner_count{0};
    };

    // Bound equals max eventgroup subscriptions so a peer cannot grow membership
    // tracking beyond what subscribe_eventgroup already admits.
    static constexpr size_t MAX_MULTICAST_MEMBERSHIPS = 32;

    /**
     * @brief Put back the subscription a failed replacement overwrote.
     *
     * Caller holds eventgroup_subscriptions_mutex_. Erasing that record would
     * also drop multicast ownership the peer still has, and a later
     * StopSubscribe would name the cached offer major. A record inserted by
     * this send has an empty multicast group, so erasing it releases nothing.
     */
    void restore_or_erase_subscription(uint64_t key, bool have_prior,
                                       const EventGroupSubscription& prior) {
        if (!have_prior) {
            eventgroup_subscriptions_.erase(key);
            return;
        }
        eventgroup_subscriptions_[key] = prior;
    }

    /**
     * @brief Erase a subscription record and release any multicast ownership it held.
     */
    void erase_eventgroup_subscription(uint64_t key) {
        platform::String<> group;
        {
            platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
            const auto it = eventgroup_subscriptions_.find(key);
            if (it == eventgroup_subscriptions_.end()) {
                return;
            }
            group = it->second.multicast_group;
            eventgroup_subscriptions_.erase(it);
        }
        if (!group.empty()) {
            release_multicast_membership(group);
        }
    }

    OwnedMulticastMembership* find_membership_unlocked(const platform::String<>& group) {
        for (auto& entry : multicast_memberships_) {
            if (entry.group == group) {
                return &entry;
            }
        }
        return nullptr;
    }

    /**
     * @brief Acquire ownership of a group and attempt join; bounded capacity.
     * @implements REQ_TRANSPORT_011_E01, REQ_TRANSPORT_011_E03
     */
    void acquire_multicast_membership(const platform::String<>& group) {
        platform::ScopedLock const lock(multicast_memberships_mutex_);
        OwnedMulticastMembership* entry = find_membership_unlocked(group);
        if (entry == nullptr) {
            if (multicast_memberships_.size() >= MAX_MULTICAST_MEMBERSHIPS) {
                // Bound equals max eventgroup subscriptions; never grow unbounded.
                membership_capacity_exhausted_ = true;
                return;
            }
            OwnedMulticastMembership created;
            created.group = group;
            created.owner_count = 1;
            multicast_memberships_.push_back(created);
            entry = &multicast_memberships_.back();
        } else {
            ++entry->owner_count;
            if (entry->membership.state() == MulticastState::JOINED) {
                return;
            }
            if (entry->membership.is_retrying() ||
                entry->membership.state() == MulticastState::EXHAUSTED) {
                // Already tracked; do not reset attempt budget on duplicate owners.
                return;
            }
        }

        if (join_group(group) == Result::SUCCESS) {
            entry->membership.note_join_success();
        } else {
            entry->membership.note_join_failure(rejoin_config(),
                                                MulticastMembership::clock::now());
        }
    }

    /**
     * @brief Release one owner; leave and cancel when the last owner unsubscribes.
     * @implements REQ_TRANSPORT_011_E03
     */
    void release_multicast_membership(const platform::String<>& group) {
        platform::ScopedLock const lock(multicast_memberships_mutex_);
        for (auto it = multicast_memberships_.begin(); it != multicast_memberships_.end(); ++it) {
            if (it->group != group) {
                continue;
            }
            if (it->owner_count > 0) {
                --it->owner_count;
            }
            if (it->owner_count == 0) {
                (void)leave_group(group);
                it->membership.cancel();
                multicast_memberships_.erase(it);
                if (multicast_memberships_.size() < MAX_MULTICAST_MEMBERSHIPS) {
                    membership_capacity_exhausted_ = false;
                }
            }
            return;
        }
    }

    void clear_all_multicast_memberships() {
        platform::ScopedLock const lock(multicast_memberships_mutex_);
        for (auto& entry : multicast_memberships_) {
            (void)leave_group(entry.group);
            entry.membership.cancel();
        }
        multicast_memberships_.clear();
        membership_capacity_exhausted_ = false;
    }

    /** @implements REQ_TRANSPORT_011_E03 */
    void retry_pending_multicast_joins() {
        platform::ScopedLock const lock(multicast_memberships_mutex_);
        const auto now = MulticastMembership::clock::now();
        const auto cfg = rejoin_config();
        for (auto& entry : multicast_memberships_) {
            if (!entry.membership.due(now)) {
                continue;
            }
            const bool ok = join_group(entry.group) == Result::SUCCESS;
            entry.membership.note_rejoin_result(ok, cfg, now);
        }
    }

    /** @implements REQ_SD_116_E01, REQ_SD_119, REQ_SD_120, REQ_SD_120_E01, REQ_SD_123_E01, REQ_SD_311, REQ_SD_331, REQ_MSG_032, REQ_MSG_032_E02 */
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

        SdMessage sd_message;
        if (!sd_message.deserialize(message->get_payload())) {
            return;
        }
        sd_message.set_session_id(message->get_session_id());

        process_sd_entries(sd_message, sender, destination);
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

    /** @implements REQ_SD_119, REQ_SD_120, REQ_SD_171, REQ_SD_311, REQ_SD_331, REQ_SD_1084 */
    void process_sd_entries(const SdMessage& message, const transport::Endpoint& sender,
                           const transport::Endpoint& destination) {
        // Session and reboot flag are message-scoped. Recording them once avoids
        // a second offer in the same datagram looking like a session reuse.
        // The same record clears every cached service on that endpoint, so a
        // SubscribeAck or a later offer does not have to rediscover the reboot.
        platform::String<> sd_address;
        uint16_t sd_port = 0;
        transport::Endpoint sd_peer = sender;
        if (sender.is_ipv6()) {
            if (message.ipv6_sd_endpoint(sd_address, sd_port)) {
                sd_peer = transport::Endpoint(sd_address, sd_port);
            }
        }
        else if (message.ipv4_sd_endpoint(sd_address, sd_port) &&
                 sd_address_in_configured_subnet(config_, sd_address)) {
            sd_peer = transport::Endpoint(sd_address, sd_port);
        }
        bool channel_rebooted = false;
        platform::Vector<ServiceInstance, 32> rebooted_services;
        {
            platform::ScopedLock const lock(available_services_mutex_);
            channel_rebooted = note_reboot_channel(
                sd_peer, message.get_session_id(), message.get_reboot_flag(),
                received_via_multicast(destination));
            if (channel_rebooted) {
                take_cached_services_for_channel(sd_peer, rebooted_services);
            }
        }
        for (const auto& instance : rebooted_services) {
            handle_remote_reboot(instance);
        }
        if (channel_rebooted) {
            platform::ScopedLock const lock(available_services_mutex_);
            for (const auto& instance : rebooted_services) {
                sd_unicast_endpoints_.erase(
                    make_service_key(instance.service_id, instance.instance_id));
            }
        }

        for (const auto& entry_var : message.get_entries()) {
            const SdEntry* entry = get_entry_ptr(entry_var);
            if (message.entry_references_endpoint_outside_subnet(*entry, config_)) {
                continue;
            }
            switch (entry->get_type()) {
                case EntryType::OFFER_SERVICE:
                    if (const auto* se = std::get_if<ServiceEntry>(&entry_var)) {
                        if (entry->get_ttl() == 0) {
                            handle_service_stop_offer(*se);
                        } else {
                            // Services already cleared above must not reboot again.
                            // An offer whose cache names a different endpoint still
                            // follows this datagram's channel.
                            bool already_rebooted = false;
                            if (channel_rebooted) {
                                for (const auto& inst : rebooted_services) {
                                    if (inst.service_id == se->get_service_id() &&
                                        inst.instance_id == se->get_instance_id()) {
                                        already_rebooted = true;
                                        break;
                                    }
                                }
                            }
                            handle_service_offer(*se, message, sd_peer,
                                                 channel_rebooted && !already_rebooted);
                        }
                    }
                    break;
                case EntryType::SUBSCRIBE_EVENTGROUP_ACK:
                    if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                        handle_subscribe_ack_nack(*eg, message);
                    }
                    break;
                default:
                    break;
            }
        }
    }

    /** @implements REQ_SD_160, REQ_SD_161, REQ_SD_211, REQ_SD_230, REQ_SD_234, REQ_SD_240, REQ_SD_346, REQ_SD_348, REQ_SD_1084, REQ_SD_343
     *  @satisfies feat_req_someipsd_1084, feat_req_someipsd_1114 */
    void handle_service_offer(const ServiceEntry& entry, const SdMessage& message,
                             const transport::Endpoint& sd_peer, bool rebooted) {
        ServiceInstance instance;
        instance.service_id = entry.get_service_id();
        instance.instance_id = entry.get_instance_id();
        instance.major_version = entry.get_major_version();
        instance.minor_version = entry.get_minor_version();
        instance.ttl_seconds = entry.get_ttl();

        // Extract the application endpoint. An entry that references an SD
        // Endpoint Option is ignored for this address; 0x24 and 0x26 are not
        // service ports. Both runs are wire indexes. Run 1 wins. Run 2
        // supplies the endpoint when run 1 does not hold one, including when
        // run 1 is a skipped option.
        if (!message.entry_references_ipv4_sd_endpoint(entry) &&
            !message.entry_references_ipv6_sd_endpoint(entry)) {
            const auto take_first_ipv4 = [&](uint8_t index, uint8_t count) {
                for (uint8_t i = 0; i < count; ++i) {
                    const unsigned wire = static_cast<unsigned>(index) + static_cast<unsigned>(i);
                    const SdOptionStorage* stored = message.option_at_wire_index(wire);
                    if (stored == nullptr) {
                        continue;
                    }
                    if (const auto* ep = std::get_if<IPv4EndpointOption>(stored)) {
                        instance.ip_address = ep->get_ipv4_address_string();
                        instance.port = ep->get_port();
                        instance.protocol = ep->get_protocol();
                        return true;
                    }
                }
                return false;
            };
            if (!take_first_ipv4(entry.get_index1(), entry.get_num_opts1())) {
                static_cast<void>(take_first_ipv4(entry.get_index2(), entry.get_num_opts2()));
            }
        }

        {
            platform::ScopedLock const lock(available_services_mutex_);
            const uint64_t key = make_service_key(instance.service_id, instance.instance_id);
            if (sd_unicast_endpoints_.size() < sd_unicast_endpoints_.max_size() ||
                sd_unicast_endpoints_.find(key) != sd_unicast_endpoints_.end()) {
                sd_unicast_endpoints_[key] = sd_peer;
            }
            const uint16_t incoming_session = message.get_session_id();
            const bool incoming_reboot_flag = message.get_reboot_flag();

            if (rebooted) {
                const auto rm_it = std::remove_if(
                    available_services_.begin(), available_services_.end(),
                    [&](const ServiceInstance& svc) {
                        return svc.service_id == instance.service_id &&
                               svc.instance_id == instance.instance_id;
                    });
                available_services_.erase(rm_it, available_services_.end());
                cached_services_.erase(key);
            }

            const auto it = std::find_if(available_services_.begin(), available_services_.end(),
                [&](const ServiceInstance& svc) {
                    return svc.service_id == instance.service_id &&
                           svc.instance_id == instance.instance_id;
                });
            if (it == available_services_.end()) {
                if (available_services_.size() < available_services_.max_size()) {
                    available_services_.push_back(instance);
                }
            } else {
                *it = instance;
            }

            if (cached_services_.size() < cached_services_.max_size() ||
                cached_services_.find(key) != cached_services_.end()) {
                cached_services_[key] = CachedService{
                    instance,
                    std::chrono::steady_clock::now(),
                    incoming_session,
                    incoming_reboot_flag,
                    message.explicit_initial_data_control()
                };
            }
        }

        if (rebooted) {
            handle_remote_reboot(instance);
        }

        ServiceAvailableCallback avail_cb;
        {
            platform::ScopedLock const lock(subscriptions_mutex_);
            const auto sub_it = service_subscriptions_.find(instance.service_id);
            if (sub_it != service_subscriptions_.end() && sub_it->second.available_callback) {
                avail_cb = sub_it->second.available_callback;
            }
        }

        platform::Vector<FindServiceCallback> find_cbs;
        {
            platform::ScopedLock const lock(pending_finds_mutex_);
            for (auto it = pending_finds_.begin(); it != pending_finds_.end(); ) {
                if (it->second.service_id == instance.service_id) {
                    if (it->second.callback) {
                        find_cbs.push_back(it->second.callback);
                    }
                    it = pending_finds_.erase(it);
                } else {
                    ++it;
                }
            }
        }

        if (avail_cb) {
            avail_cb(instance);
        }
        for (const auto& cb : find_cbs) {
            const platform::Vector<ServiceInstance> found_services = {instance};
            cb(found_services);
        }
    }

    /** @implements REQ_SD_274 */
    void handle_service_stop_offer(const ServiceEntry& entry) {
        ServiceInstance instance;
        instance.service_id = entry.get_service_id();
        instance.instance_id = entry.get_instance_id();

        {
            platform::ScopedLock const lock(available_services_mutex_);
            const auto it = std::remove_if(available_services_.begin(), available_services_.end(),
                [&](const ServiceInstance& svc) {
                    return svc.service_id == instance.service_id &&
                           svc.instance_id == instance.instance_id;
                });
            available_services_.erase(it, available_services_.end());
            cached_services_.erase(make_service_key(instance.service_id, instance.instance_id));
            sd_unicast_endpoints_.erase(make_service_key(instance.service_id, instance.instance_id));
        }

        ServiceUnavailableCallback unavail_cb;
        {
            platform::ScopedLock const lock(subscriptions_mutex_);
            const auto sub_it = service_subscriptions_.find(instance.service_id);
            if (sub_it != service_subscriptions_.end() && sub_it->second.unavailable_callback) {
                unavail_cb = sub_it->second.unavailable_callback;
            }
        }

        if (unavail_cb) {
            unavail_cb(instance);
        }
    }

    SdConfig config_;
    transport::detail::TransportSession transport_session_;
    transport::ITransport& transport_;
    transport::IMulticastTransport* multicast_;

    platform::UnorderedMap<uint16_t, ServiceSubscription, 32> service_subscriptions_;
    mutable platform::Mutex subscriptions_mutex_;

    platform::Vector<ServiceInstance> available_services_;
    mutable platform::Mutex available_services_mutex_;

    platform::UnorderedMap<uint32_t, PendingFind, 16> pending_finds_;
    mutable platform::Mutex pending_finds_mutex_;

    std::atomic<uint32_t> next_request_id_;
    std::atomic<bool> running_;

    std::optional<platform::Thread> maintenance_thread_;

    platform::UnorderedMap<uint64_t, CachedService, 32> cached_services_;
    platform::UnorderedMap<uint64_t, EventGroupSubscription, 32> eventgroup_subscriptions_;
    mutable platform::Mutex eventgroup_subscriptions_mutex_;

    platform::Vector<OwnedMulticastMembership, MAX_MULTICAST_MEMBERSHIPS> multicast_memberships_;
    mutable platform::Mutex multicast_memberships_mutex_;
    bool membership_capacity_exhausted_{false};

    SdSessionIdCounter multicast_session_id_;
    platform::UnorderedMap<platform::String<>, SdSessionIdCounter, 16> unicast_session_ids_;
    mutable platform::Mutex session_id_mutex_;
    /// Non-owning. Null keeps the private counters above.
    SdSessionState* sessions_{nullptr};

    platform::UnorderedMap<uint64_t, transport::Endpoint, 32> sd_unicast_endpoints_;
    platform::UnorderedMap<platform::String<>, RebootChannel, 32> reboot_channels_;
    platform::Vector<uint16_t> pending_find_messages_;
    std::chrono::steady_clock::time_point initial_wait_until_;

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

    bool lookup_sd_unicast(uint16_t service_id, uint16_t instance_id,
                           transport::Endpoint& out) const {
        platform::ScopedLock const lock(available_services_mutex_);
        const auto it = sd_unicast_endpoints_.find(make_service_key(service_id, instance_id));
        if (it == sd_unicast_endpoints_.end()) {
            return false;
        }
        out = it->second;
        return true;
    }

    bool transmit_find(uint16_t service_id) {
        ServiceEntry find_entry(EntryType::FIND_SERVICE);
        find_entry.set_service_id(service_id);
        find_entry.set_instance_id(0xFFFF);
        find_entry.set_major_version(0xFF);
        find_entry.set_ttl(3);
        SdMessage sd_message;
        if (!sd_message.add_entry(std::move(find_entry))) {
            return false;
        }
        return transmit_multicast(std::move(sd_message));
    }

    bool transmit_multicast(SdMessage sd_message) {
        const transport::Endpoint multicast_endpoint(config_.multicast_address,
                                                     config_.multicast_port);
        return commit_multicast_send(sd_message, multicast_endpoint) != 0;
    }

    void flush_pending_finds() {
        if (std::chrono::steady_clock::now() < initial_wait_until_) {
            return;
        }
        platform::Vector<uint16_t> to_send;
        {
            platform::ScopedLock const lock(pending_finds_mutex_);
            to_send = std::move(pending_find_messages_);
            pending_find_messages_.clear();
        }
        for (const uint16_t service_id : to_send) {
            static_cast<void>(transmit_find(service_id));
        }
    }

    /** @implements REQ_SD_119, REQ_SD_120 */
    void handle_subscribe_ack_nack(const EventGroupEntry& entry, const SdMessage& message) {
        {
            platform::ScopedLock const lock(available_services_mutex_);
            const auto cached = cached_services_.find(
                make_service_key(entry.get_service_id(), entry.get_instance_id()));
            if (cached != cached_services_.end()) {
                cached->second.explicit_initial_data = message.explicit_initial_data_control();
            }
        }
        const uint64_t key = (static_cast<uint64_t>(entry.get_service_id()) << 32U) |
                             (static_cast<uint64_t>(entry.get_instance_id()) << 16U) |
                             entry.get_eventgroup_id();

        const bool accepted = entry.get_ttl() > 0;
        platform::String<> rejected_group;
        {
            platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
            auto it = eventgroup_subscriptions_.find(key);
            if (it == eventgroup_subscriptions_.end()) {
                return;
            }
            // A delayed ACK for an older major must not accept the major now stored.
            if (it->second.major_version != entry.get_major_version()) {
                return;
            }
            it->second.state = accepted ? SubscriptionState::SUBSCRIBED
                                        : SubscriptionState::REJECTED;
            if (!accepted) {
                rejected_group = it->second.multicast_group;
                it->second.multicast_group.clear();
            }
        }

        if (!accepted) {
            if (!rejected_group.empty()) {
                release_multicast_membership(rejected_group);
            }
            return;
        }

        // Peer acceptance is recorded above and is independent of local membership.
        // A failed join must not look like delivery-ready success; ownership is
        // tied to the subscription so pending state cannot outlive unsubscribe.
        // Reconcile any group preserved across replay with the ACK: a multicast
        // option replaces ownership, while a unicast ACK (no multicast option)
        // must release the prior group so retries cannot outlive the delivery mode.
        const uint8_t index1 = entry.get_index1();
        const uint8_t run1 = entry.get_num_opts1();
        const auto& options = message.get_options();
        for (uint8_t i = 0; i < run1 && (index1 + i) < options.size(); ++i) {
            if (const auto* mc = std::get_if<IPv4MulticastOption>(&options[index1 + i])) {
                const auto group = mc->get_ipv4_address_string();
                platform::String<> previous_group;
                {
                    platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
                    auto it = eventgroup_subscriptions_.find(key);
                    if (it == eventgroup_subscriptions_.end()) {
                        return;
                    }
                    previous_group = it->second.multicast_group;
                }
                if (previous_group != group) {
                    // Join may block; keep eventgroup_subscriptions_mutex_ released.
                    // Acquire the new group before publishing it on the subscription so
                    // a concurrent unsubscribe cannot release a slot that was never
                    // acquired, and cannot drop the prior group until ownership of the
                    // new group is confirmed. Re-check after the join: only publish
                    // when the record still holds previous_group; otherwise release.
                    acquire_multicast_membership(group);
                    bool published = false;
                    {
                        platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
                        const auto it = eventgroup_subscriptions_.find(key);
                        if (it != eventgroup_subscriptions_.end() &&
                            it->second.multicast_group == previous_group) {
                            it->second.multicast_group = group;
                            published = true;
                        }
                    }
                    if (!published) {
                        release_multicast_membership(group);
                    } else if (!previous_group.empty()) {
                        release_multicast_membership(previous_group);
                    }
                }
                return;
            }
        }

        platform::String<> stale_group;
        {
            platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
            auto it = eventgroup_subscriptions_.find(key);
            if (it == eventgroup_subscriptions_.end()) {
                return;
            }
            stale_group = it->second.multicast_group;
            it->second.multicast_group.clear();
        }
        if (!stale_group.empty()) {
            release_multicast_membership(stale_group);
        }
    }


    /** @implements REQ_SD_340, REQ_SD_341, REQ_SD_342, REQ_SD_343, REQ_SD_344, REQ_SD_346, REQ_SD_348 */
    void handle_remote_reboot(const ServiceInstance& instance) {
        ServiceUnavailableCallback unavail_cb;
        {
            platform::ScopedLock const lock(subscriptions_mutex_);
            const auto sub_it = service_subscriptions_.find(instance.service_id);
            if (sub_it != service_subscriptions_.end() && sub_it->second.unavailable_callback) {
                unavail_cb = sub_it->second.unavailable_callback;
            }
        }
        if (unavail_cb) {
            unavail_cb(instance);
        }

        replay_subscriptions(instance.service_id, instance.instance_id);
    }

    void replay_subscriptions(uint16_t service_id, uint16_t instance_id) {
        platform::Vector<uint64_t> keys;

        {
            platform::ScopedLock const lock(eventgroup_subscriptions_mutex_);
            for (const auto& eg : eventgroup_subscriptions_) {
                if (eg.second.service_id == service_id &&
                    eg.second.instance_id == instance_id) {
                    keys.push_back(eg.first);
                }
            }
        }

        for (const uint64_t key : keys) {
            // The hook runs before the Subscribe is committed and without the
            // subscription mutex, so it can store a newer event socket first.
            void (*hook)() = replay_before_commit_hook_slot().load(std::memory_order_acquire);
            if (hook != nullptr) {
                hook();
            }
            const auto replay_service = static_cast<uint16_t>(key >> 32U);
            const auto replay_instance = static_cast<uint16_t>((key >> 16U) & 0xFFFFU);
            const auto replay_eventgroup = static_cast<uint16_t>(key & 0xFFFFU);
            // nullptr keeps the endpoint stored when this Subscribe is committed.
            static_cast<void>(commit_eventgroup_subscribe(
                replay_service, replay_instance, replay_eventgroup, nullptr));
        }
    }
};

#ifdef SOMEIP_STATIC_ALLOC
static_assert(sizeof(SdClientImpl) <= SOMEIP_PIMPL_SDCLIENT_SIZE,
              "SdClientImpl exceeds pimpl storage size; increase SOMEIP_PIMPL_SDCLIENT_SIZE");
#endif

// SdClient implementation
SdClient::SdClient(const SdConfig& config)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdClientImpl(config);
}
#else
    : impl_(std::make_unique<SdClientImpl>(config)) {
}
#endif

SdClient::SdClient(const SdConfig& config, transport::ITransport& transport)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdClientImpl(config, transport);
}
#else
    : impl_(std::make_unique<SdClientImpl>(config, transport)) {
}
#endif

SdClient::SdClient(const SdConfig& config, SdSessionState& sessions)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdClientImpl(config, &sessions);
}
#else
    : impl_(std::make_unique<SdClientImpl>(config, &sessions)) {
}
#endif

SdClient::SdClient(const SdConfig& config, transport::ITransport& transport,
                   SdSessionState& sessions)
#ifdef SOMEIP_STATIC_ALLOC
{
    new (impl_storage_) SdClientImpl(config, transport, &sessions);
}
#else
    : impl_(std::make_unique<SdClientImpl>(config, transport, &sessions)) {
}
#endif

SdClient::~SdClient() {
#ifdef SOMEIP_STATIC_ALLOC
    impl()->~SdClientImpl();
#endif
}

bool SdClient::initialize() {
    return impl()->initialize();
}

Result SdClient::get_transport_result() const {
    return impl()->get_transport_result();
}

MulticastState SdClient::eventgroup_multicast_state() const {
    return impl()->eventgroup_multicast_state();
}

void SdClient::shutdown() {
    impl()->shutdown();
}

bool SdClient::find_service(uint16_t service_id, FindServiceCallback callback,
                           std::chrono::milliseconds timeout) {
    return impl()->find_service(service_id, std::move(callback), timeout);
}

bool SdClient::subscribe_service(uint16_t service_id,
                                ServiceAvailableCallback available_callback,
                                ServiceUnavailableCallback unavailable_callback) {
    return impl()->subscribe_service(service_id, std::move(available_callback),
                                   std::move(unavailable_callback));
}

bool SdClient::unsubscribe_service(uint16_t service_id) {
    return impl()->unsubscribe_service(service_id);
}

bool SdClient::subscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id) {
    return impl()->subscribe_eventgroup(service_id, instance_id, eventgroup_id);
}

bool SdClient::subscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id,
                                    const transport::Endpoint& event_endpoint) {
    return impl()->subscribe_eventgroup(service_id, instance_id, eventgroup_id, event_endpoint);
}

bool SdClient::unsubscribe_eventgroup(uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id) {
    return impl()->unsubscribe_eventgroup(service_id, instance_id, eventgroup_id);
}

SubscriptionState SdClient::get_eventgroup_subscription_state(uint16_t service_id, uint16_t instance_id,
                                                             uint16_t eventgroup_id) const {
    return impl()->get_eventgroup_subscription_state(service_id, instance_id, eventgroup_id);
}

platform::Vector<ServiceInstance> SdClient::get_available_services(uint16_t service_id) const {
    return impl()->get_available_services(service_id);
}

bool SdClient::is_ready() const {
    return impl()->is_ready();
}

SdClient::Statistics SdClient::get_statistics() const {
    return impl()->get_statistics();
}

// NOLINTEND(misc-include-cleaner)

}  // namespace someip::sd
