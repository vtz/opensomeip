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

#include "transport/udp_transport.h"

#include "common/result.h"
// NOLINTNEXTLINE(misc-include-cleaner) - platform::allocate_message from memory_impl.h
#include "platform/memory.h"
// NOLINTNEXTLINE(misc-include-cleaner) - socket/POSIX types and someip_* helpers from net_impl.h
#include "platform/net.h"
#include "platform/thread.h"
#include "someip/message.h"
#include "tp/tp_manager.h"
#include "tp/tp_types.h"
#include "transport/endpoint.h"
#include "transport/message_rejection.h"
#include "transport/transport.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace someip::transport {

// NOLINTBEGIN(misc-include-cleaner) - sockaddr_in/ip_mreq/INADDR_ANY and someip_* wrappers/macros
// come from platform/net.h -> net_impl.h; misc-include-cleaner cannot trace through this abstraction.

namespace {

/**
 * @brief Joins or leaves (IP_ADD_MEMBERSHIP / IP_DROP_MEMBERSHIP) a multicast group on the
 * interface with address @p interface_address, or on any interface when it is empty.
 */
int set_multicast_membership(someip_socket_t socket_fd, int option, const char* group_address,
                             const platform::String<>& interface_address) {
    const in_addr_t interface_addr = interface_address.empty()
        ? htonl(INADDR_ANY)
        : someip_inet_addr(interface_address.c_str());
#ifdef SOMEIP_MULTICAST_USES_IP_MREQN
    struct ip_mreqn mreq = {};
    mreq.imr_address.s_addr = interface_addr;
#else
    struct ip_mreq mreq = {};
    mreq.imr_interface.s_addr = interface_addr;
#endif
    mreq.imr_multiaddr.s_addr = someip_inet_addr(group_address);
    return someip_setsockopt(socket_fd, IPPROTO_IP, option, &mreq, sizeof(mreq));
}

}  // namespace

/**
 * @brief UDP Transport constructor
 * @implements REQ_TRANSPORT_001a, REQ_TRANSPORT_001b, REQ_TRANSPORT_001c, REQ_TRANSPORT_005, REQ_TRANSPORT_012
 * @satisfies feat_req_someip_800
 * @satisfies feat_req_someip_801
 */
UdpTransport::UdpTransport(const Endpoint& local_endpoint, const UdpTransportConfig& config)
    : local_endpoint_(local_endpoint),
      config_(config),
      running_(false) {
    if (config_.enable_tp && config_.max_message_size > 0) {
        const size_t budget = config_.max_message_size;
        config_.tp_config.max_single_datagram_size =
            budget > static_cast<size_t>(UINT32_MAX)
                ? UINT32_MAX
                : static_cast<uint32_t>(budget);
    }
    if (config_.enable_tp) {
        // A fitting message is one datagram, so the receive buffer has to hold
        // that datagram. max_message_size 0 leaves the budget on
        // tp_config.max_single_datagram_size instead of shrinking the buffer
        // to the segment chunk.
        const auto single =
            static_cast<size_t>(config_.tp_config.max_single_datagram_size);
        const size_t tp_datagram =
            20U + static_cast<size_t>(config_.tp_config.max_segment_size);
        const size_t min_rx = single > tp_datagram ? single : tp_datagram;
        if (config_.receive_buffer_size < min_rx) {
            config_.receive_buffer_size = min_rx;
        }
    }
    if (!local_endpoint_.is_valid()) {
#if defined(__cpp_exceptions) || defined(__EXCEPTIONS)
        throw std::invalid_argument("Invalid local endpoint");
#endif
    }
}

UdpTransport::~UdpTransport() {
    // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall) - intentional cleanup
    stop();
}

/**
 * @brief Send a SOME/IP message via UDP
 * @implements REQ_TRANSPORT_001a, REQ_TRANSPORT_001b, REQ_TRANSPORT_001c
 * @implements REQ_TRANSPORT_001_E01, REQ_TRANSPORT_001_E02, REQ_TRANSPORT_001_E03
 * @implements REQ_TRANSPORT_004a, REQ_TRANSPORT_004b, REQ_TRANSPORT_004c, REQ_TRANSPORT_004d
 * @implements REQ_TP_090
 * @satisfies feat_req_someip_800
 * @satisfies feat_req_someip_804
 */
Result UdpTransport::send_message(const Message& message, const Endpoint& endpoint) {
    if (!is_running()) {
        return Result::NOT_CONNECTED;
    }

    if (!endpoint.is_valid()) {
        return Result::INVALID_ENDPOINT;
    }

    if (config_.enable_tp && tp_manager_ && tp_manager_->needs_segmentation(message)) {
        return send_tp_segments(message, endpoint);
    }

    const platform::ByteBuffer data = message.serialize();

    if (data.size() > MAX_UDP_PAYLOAD) {
        return Result::BUFFER_OVERFLOW;
    }

    return send_data(data, endpoint);
}

Result UdpTransport::send_tp_segments(const Message& message, const Endpoint& endpoint) {
    if (!tp_manager_) {
        return Result::INVALID_MESSAGE;
    }
    tp::TpSegmentVector segments;
    const tp::TpResult tp_result = tp_manager_->segment_and_serialize(message, segments);
    if (tp_result == tp::TpResult::MESSAGE_TOO_LARGE) {
        return Result::BUFFER_OVERFLOW;
    }
    if (tp_result == tp::TpResult::RESOURCE_EXHAUSTED) {
        return Result::RESOURCE_EXHAUSTED;
    }
    if (tp_result != tp::TpResult::SUCCESS) {
        return Result::INVALID_MESSAGE;
    }

    for (const auto& segment : segments) {
        if (segment.payload.empty()) {
            continue;
        }
        const Result sent = send_data(segment.payload, endpoint);
        if (sent != Result::SUCCESS) {
            return sent;
        }
    }
    return Result::SUCCESS;
}

MessagePtr UdpTransport::receive_message() {
    platform::ScopedLock const lock(queue_mutex_);
    if (receive_queue_.empty()) {
        return nullptr;
    }

    MessagePtr message = receive_queue_.front().first;
    receive_queue_.pop();
    return message;
}

MessagePtr UdpTransport::receive_message_with_sender(Endpoint& sender) {
    platform::ScopedLock const lock(queue_mutex_);
    if (receive_queue_.empty()) {
        return nullptr;
    }

    const auto& entry = receive_queue_.front();
    MessagePtr message = entry.first;
    sender = entry.second;
    receive_queue_.pop();
    return message;
}

/** @implements REQ_TRANSPORT_006_E01 */
Result UdpTransport::connect(const Endpoint& endpoint) {
    // UDP is connectionless, so this just validates the endpoint
    if (!endpoint.is_valid()) {
        return Result::INVALID_ENDPOINT;
    }

    // For multicast, join the group
    if (endpoint.get_protocol() == TransportProtocol::MULTICAST_UDP) {
        return configure_multicast(endpoint);
    }

    return Result::SUCCESS;
}

Result UdpTransport::disconnect() {
    // UDP is connectionless, nothing to disconnect
    return Result::SUCCESS;
}

bool UdpTransport::is_connected() const {
    return is_running() && socket_fd_ != SOMEIP_INVALID_SOCKET;
}

Endpoint UdpTransport::get_local_endpoint() const {
    return local_endpoint_;
}

void UdpTransport::set_listener(ITransportListener* listener) {
    listener_.store(listener, std::memory_order_release);
}

/** @implements REQ_TRANSPORT_020, REQ_TRANSPORT_021, REQ_TRANSPORT_022, REQ_TRANSPORT_023 */
Result UdpTransport::start() {
    if (is_running()) {
        return Result::SUCCESS;
    }

    if (config_.enable_tp && !tp_manager_) {
        tp_manager_ = std::make_unique<tp::TpManager>(config_.tp_config);
    }

    Result result = create_socket();
    if (result != Result::SUCCESS) {
        return result;
    }

    result = bind_socket();
    if (result != Result::SUCCESS) {
        someip_close_socket(socket_fd_);
        socket_fd_ = SOMEIP_INVALID_SOCKET;
        return result;
    }

    // Outgoing multicast uses the configured interface before any join.
    apply_multicast_send_options();

    running_ = true;
    receive_thread_.emplace(&UdpTransport::receive_loop, this);
    // POSIX and the RTOS ports leave the thread non-joinable when creation
    // fails. Callers treat a successful start as a running receiver.
    if (!receive_thread_->joinable()) {
        receive_thread_.reset();
        running_ = false;
        someip_close_socket(socket_fd_);
        socket_fd_ = SOMEIP_INVALID_SOCKET;
        return Result::RESOURCE_EXHAUSTED;
    }

    return Result::SUCCESS;
}

/** @implements REQ_TRANSPORT_025 */
Result UdpTransport::stop() {
    // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall) - safe: no override expected
    if (!running_.load()) {
        return Result::SUCCESS;
    }

    running_.store(false, std::memory_order_release);
    listener_.store(nullptr, std::memory_order_release);

    // Close socket to wake up receive thread
    if (socket_fd_ != SOMEIP_INVALID_SOCKET) {
        someip_shutdown_socket(socket_fd_);
        someip_close_socket(socket_fd_);
        socket_fd_ = SOMEIP_INVALID_SOCKET;
    }

    // Wait for receive thread to finish
    if (receive_thread_ && receive_thread_->joinable()) {
        receive_thread_->join();
    }

    return Result::SUCCESS;
}

bool UdpTransport::is_running() const {
    return running_;
}

/** @implements REQ_TRANSPORT_011, REQ_TRANSPORT_011_E01, REQ_TRANSPORT_011_E02 */
Result UdpTransport::join_multicast_group(const platform::String<>& multicast_address) {
    platform::ScopedLock const lock(socket_mutex_);

    if (socket_fd_ == SOMEIP_INVALID_SOCKET) {
        return Result::NOT_CONNECTED;
    }

    if (!is_multicast_address(multicast_address)) {
        return Result::INVALID_ENDPOINT;
    }

    if (config_.injected_multicast_join_errno != 0) {
        MulticastError error;
        error.group_address = multicast_address;
        error.interface_address = config_.multicast_interface;
        error.system_error = config_.injected_multicast_join_errno;
        last_multicast_error_ = error;
        return Result::MULTICAST_ERROR;
    }

    if (set_multicast_membership(socket_fd_, IP_ADD_MEMBERSHIP, multicast_address.c_str(),
                                 config_.multicast_interface) < 0) {
        record_multicast_error(multicast_address, config_.multicast_interface);
        return Result::MULTICAST_ERROR;
    }

    clear_multicast_error();

    // Enable multicast loopback for local testing
    int loop = 1;
    if (someip_setsockopt(socket_fd_, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop)) < 0) {
        // Not critical, continue
    }

    // Set multicast TTL from config
    int ttl = config_.multicast_ttl;
    if (someip_setsockopt(socket_fd_, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl)) < 0) {
        // Not critical, continue
    }

    // Pin outgoing multicast to the configured interface
    if (!config_.multicast_interface.empty()) {
        struct in_addr interface_addr = {};
        interface_addr.s_addr = someip_inet_addr(config_.multicast_interface.c_str());
        if (someip_setsockopt(socket_fd_, IPPROTO_IP, IP_MULTICAST_IF, &interface_addr, sizeof(interface_addr)) < 0) {
            // Not critical, continue
        }
    }

    return Result::SUCCESS;
}

/** @implements REQ_TRANSPORT_011_E01, REQ_TRANSPORT_011_E02 */
Result UdpTransport::leave_multicast_group(const platform::String<>& multicast_address) {
    platform::ScopedLock const lock(socket_mutex_);

    if (socket_fd_ == SOMEIP_INVALID_SOCKET) {
        return Result::NOT_CONNECTED;
    }

    if (!is_multicast_address(multicast_address)) {
        return Result::INVALID_ENDPOINT;
    }

    if (set_multicast_membership(socket_fd_, IP_DROP_MEMBERSHIP, multicast_address.c_str(),
                                 config_.multicast_interface) < 0) {
        record_multicast_error(multicast_address, config_.multicast_interface);
        return Result::MULTICAST_ERROR;
    }

    clear_multicast_error();
    return Result::SUCCESS;
}

Result UdpTransport::create_socket() {
    platform::ScopedLock const lock(socket_mutex_);

    socket_fd_ = someip_socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd_ == SOMEIP_INVALID_SOCKET) {
        return Result::NETWORK_ERROR;
    }

    // Set socket options
    if (config_.reuse_address) {
        int reuse = 1;
        if (someip_setsockopt(socket_fd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
            someip_close_socket(socket_fd_);
            socket_fd_ = SOMEIP_INVALID_SOCKET;
            return Result::NETWORK_ERROR;
        }
    }

    // SO_REUSEPORT allows multiple processes to bind to the same port
    // Required for multicast SD when multiple applications share port 30490
#ifdef SO_REUSEPORT
    if (config_.reuse_port) {
        int reuse = 1;
        if (someip_setsockopt(socket_fd_, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) < 0) {
            // Not critical - some systems don't support SO_REUSEPORT
        }
    }
#endif

    if (config_.enable_broadcast) {
        int broadcast = 1;
        if (someip_setsockopt(socket_fd_, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) < 0) {
            someip_close_socket(socket_fd_);
            socket_fd_ = SOMEIP_INVALID_SOCKET;
            return Result::NETWORK_ERROR;
        }
    }

    // Set buffer sizes (non-critical - may fail in restricted environments like CI/containers)
    int rcvbuf = static_cast<int>(config_.receive_buffer_size);
    if (someip_setsockopt(socket_fd_, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf)) < 0) {
        // Not critical - continue with default buffer size
    }

    int sndbuf = static_cast<int>(config_.send_buffer_size);
    if (someip_setsockopt(socket_fd_, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf)) < 0) {
        // Not critical - continue with default buffer size
    }

    // Set blocking/non-blocking mode
    if (!config_.blocking) {
        if (someip_set_nonblocking(socket_fd_) < 0) {
            someip_close_socket(socket_fd_);
            socket_fd_ = SOMEIP_INVALID_SOCKET;
            return Result::NETWORK_ERROR;
        }
    } else if (config_.enable_tp) {
        int timeout_ms = 100;
        const auto reassembly_ms = config_.tp_config.reassembly_timeout.count();
        if (reassembly_ms > 0 && reassembly_ms < timeout_ms) {
            timeout_ms = static_cast<int>(reassembly_ms);
        }
        (void)someip_set_socket_timeout(socket_fd_, SO_RCVTIMEO, timeout_ms);
    }

    // Destination address for multicast vs unicast filtering (POSIX only).
    static_cast<void>(someip_enable_recv_dest(socket_fd_));

    return Result::SUCCESS;
}

void UdpTransport::apply_multicast_send_options() {
    platform::ScopedLock const lock(socket_mutex_);
    if (socket_fd_ == SOMEIP_INVALID_SOCKET) {
        return;
    }

    // macOS accepts these options as unsigned char; Linux accepts int.
    auto set_byte_option = [this](int option, int value) {
        int const as_int = value;
        if (someip_setsockopt(socket_fd_, IPPROTO_IP, option, &as_int, sizeof(as_int)) == 0) {
            return;
        }
        auto const as_byte = static_cast<unsigned char>(value);
        static_cast<void>(someip_setsockopt(socket_fd_, IPPROTO_IP, option, &as_byte, sizeof(as_byte)));
    };

    set_byte_option(IP_MULTICAST_LOOP, 1);
    set_byte_option(IP_MULTICAST_TTL, config_.multicast_ttl);

    if (!config_.multicast_interface.empty()) {
        struct in_addr interface_addr = {};
        interface_addr.s_addr = someip_inet_addr(config_.multicast_interface.c_str());
        static_cast<void>(someip_setsockopt(socket_fd_, IPPROTO_IP, IP_MULTICAST_IF, &interface_addr,
                                            sizeof(interface_addr)));
    }
}

/** @implements REQ_TRANSPORT_014, REQ_TRANSPORT_014_E01 */
Result UdpTransport::bind_socket() {
    platform::ScopedLock const lock(socket_mutex_);

    sockaddr_in addr = create_sockaddr(local_endpoint_);
    if (someip_bind(socket_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        return Result::NETWORK_ERROR;
    }

    // Get the actual port assigned by the OS (important for port 0)
    socklen_t addr_len = sizeof(addr);
    if (someip_getsockname(socket_fd_, reinterpret_cast<sockaddr*>(&addr), &addr_len) == 0) {
        local_endpoint_ = sockaddr_to_endpoint(addr);
    }

    return Result::SUCCESS;
}

/** @implements REQ_TRANSPORT_011, REQ_TRANSPORT_011_E01, REQ_TRANSPORT_011_E02 */
Result UdpTransport::configure_multicast(const Endpoint& endpoint) {
    if (!is_multicast_address(endpoint.get_address())) {
        return Result::INVALID_ENDPOINT;
    }

    platform::ScopedLock const lock(socket_mutex_);

    if (socket_fd_ == SOMEIP_INVALID_SOCKET) {
        return Result::NOT_CONNECTED;
    }

    if (set_multicast_membership(socket_fd_, IP_ADD_MEMBERSHIP, endpoint.get_address().c_str(),
                                 config_.multicast_interface) < 0) {
        record_multicast_error(endpoint.get_address(), config_.multicast_interface);
        return Result::MULTICAST_ERROR;
    }

    clear_multicast_error();
    return Result::SUCCESS;
}

void UdpTransport::record_multicast_error(const platform::String<>& multicast_address,
                                          const platform::String<>& interface_address) {
    MulticastError error;
    error.group_address = multicast_address;
    error.interface_address = interface_address;
    error.system_error = someip_socket_errno();
    last_multicast_error_ = error;
}

void UdpTransport::clear_multicast_error() {
    last_multicast_error_.reset();
}

std::optional<MulticastError> UdpTransport::last_multicast_error() const {
    platform::ScopedLock const lock(socket_mutex_);
    return last_multicast_error_;
}

/** @implements REQ_TRANSPORT_010, REQ_TP_091, REQ_TRANSPORT_026
 *  @satisfies feat_req_someiptp_785 */
void UdpTransport::receive_loop() {
    platform::ByteBuffer buffer(config_.receive_buffer_size);
    if (buffer.data() == nullptr) { return; }

    while (running_) {
        if (tp_manager_) {
            tp_manager_->process_timeouts();
        }

        Endpoint sender;
        Endpoint destination;
        size_t bytes_received = 0;
        const Result result = receive_data(buffer, sender, destination, bytes_received);

        if (tp_manager_) {
            tp_manager_->process_timeouts();
        }

        if (result == Result::SUCCESS && bytes_received > 0) {
            MessagePtr const message = platform::allocate_message();
            if (!message) {
                MessageRejectionInfo info;
                info.sender = sender;
                info.result = Result::OUT_OF_MEMORY;
                info.stage = MessageRejectionStage::DESERIALIZE;
                fill_rejection_ids(info, buffer.data(), bytes_received);
                notify_rejection(info);
                continue;
            }

            bool delivered = false;
            const bool tp_datagram = config_.enable_tp && tp_manager_ &&
                bytes_received >= 15 &&
                (buffer.data()[14] & 0x20U) != 0U;

            if (tp_datagram) {
                const uint32_t sender_ipv4 = ntohl(someip_inet_addr(sender.get_address().c_str()));
                Result ingest_error = Result::SUCCESS;
                if (tp_manager_->ingest_datagram(buffer.data(), bytes_received, *message,
                                                 sender_ipv4, sender.get_port(),
                                                 &ingest_error)) {
                    // E2E is checked on the reassembled message, not on a segment.
                    if (config_.e2e_receive.empty()) {
                        delivered = true;
                    } else {
                        const platform::ByteBuffer wire = message->serialize();
                        const e2e::E2EReceiveOutcome e2e_outcome = e2e::receive_if_e2e_protected(
                            config_.e2e_receive, wire.data(), wire.size(), *message);
                        if (e2e_outcome.status == e2e::E2EReceiveStatus::REJECTED) {
                            MessageRejectionInfo info;
                            info.sender = sender;
                            info.result = e2e_outcome.result;
                            info.stage = e2e_outcome.integrity_failure
                                             ? MessageRejectionStage::E2E_INTEGRITY
                                             : MessageRejectionStage::DESERIALIZE;
                            fill_rejection_ids(info, *message, wire.size());
                            notify_rejection(info);
                        } else {
                            delivered = true;
                        }
                    }
                } else if (ingest_error != Result::SUCCESS) {
                    MessageRejectionInfo info;
                    info.sender = sender;
                    info.result = ingest_error;
                    info.stage = MessageRejectionStage::TP_REASSEMBLY;
                    fill_rejection_ids(info, buffer.data(), bytes_received);
                    notify_rejection(info);
                }
                // Incomplete reassembly is not a rejection; wait for more segments.
            } else {
                const e2e::E2EReceiveOutcome e2e_outcome = e2e::receive_if_e2e_protected(
                    config_.e2e_receive, buffer.data(), bytes_received, *message);
                if (e2e_outcome.status == e2e::E2EReceiveStatus::REJECTED) {
                    MessageRejectionInfo info;
                    info.sender = sender;
                    info.result = e2e_outcome.result;
                    info.stage = e2e_outcome.integrity_failure
                                     ? MessageRejectionStage::E2E_INTEGRITY
                                     : MessageRejectionStage::DESERIALIZE;
                    // try_deserialize can fail before it writes Message IDs.
                    if (e2e_outcome.integrity_failure) {
                        fill_rejection_ids(info, *message, bytes_received);
                    } else {
                        fill_rejection_ids(info, buffer.data(), bytes_received);
                    }
                    notify_rejection(info);
                } else if (e2e_outcome.status == e2e::E2EReceiveStatus::ACCEPTED ||
                           message->deserialize(buffer.data(), bytes_received)) {
                    delivered = true;
                } else {
                    MessageRejectionInfo info;
                    info.sender = sender;
                    info.result = Result::MALFORMED_MESSAGE;
                    info.stage = MessageRejectionStage::DESERIALIZE;
                    fill_rejection_ids(info, buffer.data(), bytes_received);
                    notify_rejection(info);
                }
            }

            if (delivered) {
                auto* l = listener_.load(std::memory_order_acquire);
                if (l != nullptr) {
                    l->on_message_received(message, sender, destination);
                } else {
                    platform::ScopedLock const lock(queue_mutex_);
                    receive_queue_.emplace(message, sender);
                    queue_cv_.notify_one();
                }
            }
        } else if (result == Result::NOT_CONNECTED) {
            // Socket was closed, exit loop
            break;
        } else if (result == Result::TIMEOUT) {
            if (!config_.blocking) {
                platform::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        } else {
            if (auto* l = listener_.load(std::memory_order_acquire)) {
                l->on_error(result);
            }

            if (!config_.blocking) {
                platform::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    }
}

/** @implements REQ_TRANSPORT_026 */
void UdpTransport::notify_rejection(const MessageRejectionInfo& info) {
    if (auto* l = listener_.load(std::memory_order_acquire)) {
        l->on_message_rejected(info);
    }
}

/** @implements REQ_TRANSPORT_001_E01, REQ_TRANSPORT_001_E02, REQ_TRANSPORT_001_E03 */
Result UdpTransport::send_data(const platform::ByteBuffer& data, const Endpoint& endpoint) {
    platform::ScopedLock const lock(socket_mutex_);

    if (socket_fd_ == SOMEIP_INVALID_SOCKET) {
        return Result::NOT_CONNECTED;
    }

    const sockaddr_in dest_addr = create_sockaddr(endpoint);
    ssize_t sent = someip_sendto(socket_fd_, data.data(), data.size(), 0,
                                 reinterpret_cast<const sockaddr*>(&dest_addr),
                                 sizeof(dest_addr));
    while (sent < 0 && someip_socket_errno() == SOMEIP_EINTR) {
        sent = someip_sendto(socket_fd_, data.data(), data.size(), 0,
                             reinterpret_cast<const sockaddr*>(&dest_addr),
                             sizeof(dest_addr));
    }

    if (sent < 0) {
        return Result::NETWORK_ERROR;
    }

    if (static_cast<size_t>(sent) != data.size()) {
        return Result::BUFFER_OVERFLOW;
    }

    return Result::SUCCESS;
}

/** @implements REQ_TRANSPORT_010 */
Result UdpTransport::receive_data(platform::ByteBuffer& data, Endpoint& sender,
                                  Endpoint& destination, size_t& bytes_received) {
    sockaddr_in src_addr = {};
    socklen_t addr_len = sizeof(src_addr);

    bytes_received = 0;
    destination = Endpoint("", 0);

    std::array<char, INET_ADDRSTRLEN> dest_ip{};
    ssize_t received = someip_recvfrom_with_dest(
        socket_fd_, data.data(), data.size(), 0,
        reinterpret_cast<sockaddr*>(&src_addr), &addr_len,
        dest_ip.data(), dest_ip.size());
    while (received < 0 && someip_socket_errno() == SOMEIP_EINTR) {
        received = someip_recvfrom_with_dest(
            socket_fd_, data.data(), data.size(), 0,
            reinterpret_cast<sockaddr*>(&src_addr), &addr_len,
            dest_ip.data(), dest_ip.size());
    }

    if (received < 0) {
        int const err = someip_socket_errno();

        if (err == SOMEIP_EBADF) {
            return Result::NOT_CONNECTED;
        }

        if (err == SOMEIP_EAGAIN || err == SOMEIP_EWOULDBLOCK || err == SOMEIP_ETIMEDOUT) {
            return Result::TIMEOUT;
        }

        return Result::NETWORK_ERROR;
    }

    sender = sockaddr_to_endpoint(src_addr);
    bytes_received = static_cast<size_t>(received);

    if (dest_ip[0] != '\0') {
        const bool multicast = is_multicast_address(dest_ip.data());
        destination = Endpoint(dest_ip.data(), local_endpoint_.get_port(),
                               multicast ? TransportProtocol::MULTICAST_UDP
                                         : TransportProtocol::UDP);
    }

    return Result::SUCCESS;
}

sockaddr_in UdpTransport::create_sockaddr(const Endpoint& endpoint) const {
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(endpoint.get_port());
    addr.sin_addr.s_addr = someip_inet_addr(endpoint.get_address().c_str());
    return addr;
}

Endpoint UdpTransport::sockaddr_to_endpoint(const sockaddr_in& addr) const {
    std::array<char, INET_ADDRSTRLEN> ip_str{};
    someip_inet_ntop(AF_INET, &addr.sin_addr, ip_str.data(), ip_str.size());

    return Endpoint(ip_str.data(), ntohs(addr.sin_port), TransportProtocol::UDP);
}

bool UdpTransport::is_multicast_address(const platform::String<>& address) const {
    in_addr_t const addr = someip_inet_addr(address.c_str());
    if (addr == INADDR_NONE) {
        return false;
    }

    // Check if address is in multicast range (224.0.0.0 - 239.255.255.255)
    uint32_t const host_addr = ntohl(addr);
    return (host_addr >= 0xE0000000) && (host_addr <= 0xEFFFFFFF);
}

// NOLINTEND(misc-include-cleaner)

}  // namespace someip::transport
