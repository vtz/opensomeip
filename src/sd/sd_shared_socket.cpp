/********************************************************************************
 * Copyright (c) 2026 Vinicius Tadeu Zein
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

#include "sd/sd_shared_socket.h"

#include "common/result.h"
#include "platform/containers.h"
#include "platform/message_ptr.h"
#include "platform/thread.h"
#include "sd/sd_types.h"
#include "someip/message.h"
#include "transport/endpoint.h"
#include "transport/message_rejection.h"
#include "transport/multicast_transport.h"
#include "transport/transport.h"
#include "transport/udp_transport.h"

#include <cstdint>
#include <memory>
// NOLINTNEXTLINE(misc-include-cleaner) - placement new used under SOMEIP_STATIC_ALLOC
#include <new>

namespace someip::sd {

namespace {

transport::UdpTransportConfig make_shared_socket_config(const SdConfig& config) {
    transport::UdpTransportConfig cfg;
    // Same socket options the individual SD roles use when they own the UDP
    // socket. Sharing itself is one bind; a second socket is not required.
    cfg.reuse_port = true;
    cfg.multicast_interface = config.unicast_address;
    return cfg;
}

struct RoleState {
    transport::ITransportListener* listener{nullptr};
    bool running{false};
    // Set for the whole start attempt so a second start of this view returns
    // INVALID_STATE instead of joining a bind that has not finished.
    bool start_claimed{false};
    int inflight{0};
};

using MembershipCounts = platform::UnorderedMap<platform::String<>, uint8_t, 48>;

class SharedSocket;

class RoleMembership final : public transport::IMulticastTransport {
public:
    RoleMembership(SharedSocket* socket, MembershipCounts* owned) : socket_(socket), owned_(owned) {}

    [[nodiscard]] Result join_multicast_group(const platform::String<>& multicast_address) override;
    [[nodiscard]] Result leave_multicast_group(const platform::String<>& multicast_address) override;

private:
    SharedSocket* socket_;
    MembershipCounts* owned_;
};

class RolePort final : public transport::ITransport {
public:
    RolePort(SharedSocket* socket, RoleState* role, MembershipCounts* groups)
        : socket_(socket), role_(role), membership_(socket, groups) {}

    [[nodiscard]] Result send_message(const Message& message,
                                      const transport::Endpoint& endpoint) override;
    MessagePtr receive_message() override;
    [[nodiscard]] Result connect(const transport::Endpoint& endpoint) override;
    [[nodiscard]] Result disconnect() override;
    bool is_connected() const override;
    transport::Endpoint get_local_endpoint() const override;
    void set_listener(transport::ITransportListener* listener) override;
    [[nodiscard]] Result start() override;
    [[nodiscard]] Result stop() override;
    bool is_running() const override;
    transport::IMulticastTransport* multicast_transport() noexcept override;

private:
    SharedSocket* socket_;
    RoleState* role_;
    RoleMembership membership_;
};

class SharedSocket final : public transport::ITransportListener {
public:
    explicit SharedSocket(const SdConfig& config)
        : local_address_(config.unicast_address),
          udp_(transport::Endpoint("0.0.0.0", config.multicast_port),
               make_shared_socket_config(config)),
          server_port_(this, &server_role_, &server_groups_),
          client_port_(this, &client_role_, &client_groups_) {}

    ~SharedSocket() override { static_cast<void>(udp_.stop()); }

    SharedSocket(const SharedSocket&) = delete;
    SharedSocket& operator=(const SharedSocket&) = delete;
    SharedSocket(SharedSocket&&) = delete;
    SharedSocket& operator=(SharedSocket&&) = delete;

    transport::ITransport& server() { return server_port_; }
    transport::ITransport& client() { return client_port_; }

    [[nodiscard]] Result send_message(const Message& message,
                                      const transport::Endpoint& endpoint) {
        return udp_.send_message(message, endpoint);
    }

    [[nodiscard]] Result connect(const transport::Endpoint& endpoint) {
        return udp_.connect(endpoint);
    }

    [[nodiscard]] Result disconnect() { return udp_.disconnect(); }

    [[nodiscard]] bool socket_connected() const { return udp_.is_connected(); }

    [[nodiscard]] transport::Endpoint local_endpoint() const {
        return udp_.get_local_endpoint();
    }

    [[nodiscard]] Result join_for(MembershipCounts& owned, const platform::String<>& group) {
        platform::ScopedLock const lock(mutex_);
        auto& mine = owned[group];
        if (mine > 0) {
            if (mine == 255) {
                return Result::RESOURCE_EXHAUSTED;
            }
            ++mine;
            return Result::SUCCESS;
        }
        auto& shared = membership_[group];
        if (shared == 0) {
            const Result joined = udp_.join_multicast_group(group);
            if (joined != Result::SUCCESS) {
                membership_.erase(group);
                owned.erase(group);
                return joined;
            }
        } else if (shared == 255) {
            owned.erase(group);
            return Result::RESOURCE_EXHAUSTED;
        }
        ++shared;
        mine = 1;
        return Result::SUCCESS;
    }

    [[nodiscard]] Result leave_for(MembershipCounts& owned, const platform::String<>& group) {
        platform::ScopedLock const lock(mutex_);
        const auto mine = owned.find(group);
        // Shutdown leaves even when this role's join failed. That must not
        // drop a membership the other role still holds.
        if (mine == owned.end() || mine->second == 0) {
            return Result::SUCCESS;
        }
        if (mine->second > 1) {
            --mine->second;
            return Result::SUCCESS;
        }
        owned.erase(mine);
        const auto shared = membership_.find(group);
        if (shared == membership_.end() || shared->second == 0) {
            return Result::SUCCESS;
        }
        if (shared->second > 1) {
            --shared->second;
            return Result::SUCCESS;
        }
        const Result left = udp_.leave_multicast_group(group);
        if (left == Result::SUCCESS) {
            membership_.erase(shared);
        } else {
            owned[group] = 1;
        }
        return left;
    }

    void set_role_listener(RoleState& role, transport::ITransportListener* listener) {
        platform::ScopedLock const lock(mutex_);
        role.listener = listener;
    }

    [[nodiscard]] bool role_running(const RoleState& role) const {
        platform::ScopedLock const lock(mutex_);
        return role.running;
    }

    [[nodiscard]] Result start_role(RoleState& role) {
        // server() and client() are two callers of one socket. Mark the role
        // running only after bind, and do not hold mutex_ across udp_.start():
        // that call can deliver on the receive thread.
        mutex_.lock();
        if (role.running || role.start_claimed) {
            mutex_.unlock();
            return Result::INVALID_STATE;
        }
        role.start_claimed = true;
        for (;;) {
            if (phase_ == Phase::UP) {
                role.running = true;
                ++users_;
                mutex_.unlock();
                return Result::SUCCESS;
            }
            // Nested start on the thread that is inside udp_.start() cannot
            // wait: this thread is the one that has to finish the bind.
            // A later start on this thread runs only after that start returns.
            if (phase_ == Phase::STARTING && starter_ == platform::this_thread::get_id()) {
                role.start_claimed = false;
                mutex_.unlock();
                return Result::INVALID_STATE;
            }
            if (phase_ == Phase::STARTING || phase_ == Phase::STOPPING) {
                idle_.wait(mutex_);
                continue;
            }
            phase_ = Phase::STARTING;
            starter_ = platform::this_thread::get_id();
            udp_.set_listener(this);
            break;
        }
        mutex_.unlock();

        const Result started = udp_.start();

        mutex_.lock();
        starter_ = platform::ThreadId{};
        if (started == Result::SUCCESS) {
            phase_ = Phase::UP;
            role.running = true;
            ++users_;
        } else {
            phase_ = Phase::DOWN;
            role.start_claimed = false;
        }
        idle_.notify_all();
        mutex_.unlock();
        return started;
    }

    [[nodiscard]] Result stop_role(RoleState& role) {
        bool stop_socket = false;
        mutex_.lock();
        if (!role.running) {
            role.listener = nullptr;
            mutex_.unlock();
            return Result::SUCCESS;
        }
        role.running = false;
        role.start_claimed = false;
        role.listener = nullptr;
        while (role.inflight > 0) {
            idle_.wait(mutex_);
        }
        // ThreadX notify_all is one event flag, and the first waiter clears it.
        // This stop can consume that wakeup while the other role is still blocked
        // with inflight == 0, so pass the wakeup on before returning.
        idle_.notify_all();
        --users_;
        stop_socket = users_ == 0;
        if (stop_socket) {
            phase_ = Phase::STOPPING;
        }
        mutex_.unlock();
        if (!stop_socket) {
            return Result::SUCCESS;
        }
        const Result stopped = udp_.stop();
        mutex_.lock();
        if (stopped == Result::SUCCESS && users_ == 0) {
            // Closing the socket drops kernel memberships. Counts from a failed
            // leave must not make the next start report success without joining.
            membership_.clear();
            server_groups_.clear();
            client_groups_.clear();
            phase_ = Phase::DOWN;
        } else if (users_ == 0) {
            phase_ = Phase::DOWN;
        } else {
            phase_ = Phase::UP;
        }
        idle_.notify_all();
        mutex_.unlock();
        return stopped;
    }

    void on_message_received(MessagePtr message, const transport::Endpoint& sender) override {
        on_message_received(message, sender, transport::Endpoint("", 0));
    }

    void on_message_received(const MessagePtr& message, const transport::Endpoint& sender,
                             const transport::Endpoint& destination) override {
        // Multicast loopback and a unicast to this socket use our address and
        // port. Peers on the same host use a different source port.
        if (sent_by_this_socket(sender)) {
            return;
        }
        deliver([&](transport::ITransportListener* listener) {
            listener->on_message_received(message, sender, destination);
        });
    }

    void on_connection_lost(const transport::Endpoint& endpoint) override {
        deliver([&](transport::ITransportListener* listener) {
            listener->on_connection_lost(endpoint);
        });
    }

    void on_connection_established(const transport::Endpoint& endpoint) override {
        deliver([&](transport::ITransportListener* listener) {
            listener->on_connection_established(endpoint);
        });
    }

    void on_error(Result error) override {
        deliver([&](transport::ITransportListener* listener) { listener->on_error(error); });
    }

    void on_message_rejected(const transport::MessageRejectionInfo& info) override {
        deliver([&](transport::ITransportListener* listener) {
            listener->on_message_rejected(info);
        });
    }

private:
    [[nodiscard]] bool sent_by_this_socket(const transport::Endpoint& sender) const {
        const transport::Endpoint local = udp_.get_local_endpoint();
        return sender.get_port() != 0 && sender.get_port() == local.get_port() &&
               sender.get_address() == local_address_;
    }

    template <typename Deliver>
    void deliver(const Deliver& deliver_one) {
        transport::ITransportListener* server_listener = nullptr;
        transport::ITransportListener* client_listener = nullptr;
        {
            platform::ScopedLock const lock(mutex_);
            if (server_role_.running && server_role_.listener != nullptr) {
                server_listener = server_role_.listener;
                ++server_role_.inflight;
            }
            if (client_role_.running && client_role_.listener != nullptr) {
                client_listener = client_role_.listener;
                ++client_role_.inflight;
            }
        }
        if (server_listener != nullptr) {
            deliver_one(server_listener);
            finish(server_role_);
        }
        if (client_listener != nullptr) {
            deliver_one(client_listener);
            finish(client_role_);
        }
    }

    void finish(RoleState& role) {
        platform::ScopedLock const lock(mutex_);
        --role.inflight;
        if (role.inflight == 0) {
            idle_.notify_all();
        }
    }

    enum class Phase : uint8_t { DOWN, STARTING, UP, STOPPING };

    platform::String<> local_address_;
    transport::UdpTransport udp_;
    mutable platform::Mutex mutex_;
    platform::ConditionVariable idle_;
    Phase phase_{Phase::DOWN};
    platform::ThreadId starter_;
    int users_{0};
    MembershipCounts membership_;
    MembershipCounts server_groups_;
    MembershipCounts client_groups_;
    RoleState server_role_{};
    RoleState client_role_{};
    RolePort server_port_;
    RolePort client_port_;
};

Result RolePort::send_message(const Message& message, const transport::Endpoint& endpoint) {
    // A stopped view must not send on the sibling's socket. NOT_CONNECTED is
    // the same result the UDP socket returns when nothing is running.
    if (!socket_->role_running(*role_)) {
        return Result::NOT_CONNECTED;
    }
    return socket_->send_message(message, endpoint);
}

MessagePtr RolePort::receive_message() {
    // Live datagrams are fanned out to the listeners. Draining one view must
    // not consume a datagram still owed to the other role.
    return nullptr;
}

Result RolePort::connect(const transport::Endpoint& endpoint) {
    return socket_->connect(endpoint);
}

Result RolePort::disconnect() { return socket_->disconnect(); }

bool RolePort::is_connected() const {
    return socket_->role_running(*role_) && socket_->socket_connected();
}

transport::Endpoint RolePort::get_local_endpoint() const { return socket_->local_endpoint(); }

void RolePort::set_listener(transport::ITransportListener* listener) {
    socket_->set_role_listener(*role_, listener);
}

Result RolePort::start() { return socket_->start_role(*role_); }

Result RolePort::stop() { return socket_->stop_role(*role_); }

bool RolePort::is_running() const { return socket_->role_running(*role_); }

transport::IMulticastTransport* RolePort::multicast_transport() noexcept {
    return &membership_;
}

Result RoleMembership::join_multicast_group(const platform::String<>& multicast_address) {
    return socket_->join_for(*owned_, multicast_address);
}

Result RoleMembership::leave_multicast_group(const platform::String<>& multicast_address) {
    return socket_->leave_for(*owned_, multicast_address);
}

}  // namespace

struct SdSharedSocket::Impl {
    explicit Impl(const SdConfig& config) : socket(config) {}
    SharedSocket socket;
};

SdSharedSocket::SdSharedSocket(const SdConfig& config)
#ifdef SOMEIP_STATIC_ALLOC
{
    static_assert(sizeof(Impl) <= SOMEIP_PIMPL_SDSHARED_SIZE,
                  "SdSharedSocket::Impl exceeds pimpl storage; increase SOMEIP_PIMPL_SDSHARED_SIZE");
    new (impl_storage_) Impl(config);
}
#else
    : impl_(std::make_unique<Impl>(config)) {
}
#endif

SdSharedSocket::~SdSharedSocket() {
#ifdef SOMEIP_STATIC_ALLOC
    impl()->~Impl();
#endif
}

transport::ITransport& SdSharedSocket::server() { return impl()->socket.server(); }

transport::ITransport& SdSharedSocket::client() { return impl()->socket.client(); }

}  // namespace someip::sd
