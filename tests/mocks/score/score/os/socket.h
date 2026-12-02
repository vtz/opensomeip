/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_OS_SOCKET_H
#define SOMEIP_TESTS_SCORE_OS_SOCKET_H

#include "score/expected.hpp"
#include "score/os/errno.h"
#include "score_pal_mock.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/select.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace score::os {

class Socket {
public:
    static Socket& instance() noexcept {
        static Socket socket;
        return socket;
    }

    enum class MessageFlag : std::int32_t {
        kNone = 0x00,
        kPeek = 0x01,
        kWaitAll = 0x02,
        kOutOfBand = 0x04,
        kDONTUseGateway = 0x08,
        kNoSignal = 0x10,
        kTerminateRecord = 0x20,
        kErrorQueue = 0x40,
        kWaitForOne = 0x80,
    };

    enum class Domain : std::int32_t {
        kInvalid = 0,
        kUnix,
        kIPv4,
        kIPv6,
        kPacket,
        kNetlink,
        kRoute,
    };

    score::cpp::expected<std::int32_t, Error> socket(Domain /*domain*/,
                                                     std::int32_t /*type*/,
                                                     std::int32_t /*protocol*/) const noexcept {
        return score::cpp::expected<std::int32_t, Error>::success(7);
    }

    score::cpp::expected_blank<Error> bind(std::int32_t /*sockfd*/,
                                           const struct sockaddr* /*addr*/,
                                           socklen_t /*addrlen*/) const noexcept {
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }

    score::cpp::expected_blank<Error> listen(std::int32_t /*sockfd*/,
                                             std::int32_t /*backlog*/) const noexcept {
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }

    score::cpp::expected<std::int32_t, Error> accept(std::int32_t /*sockfd*/,
                                                     struct sockaddr* /*addr*/,
                                                     socklen_t* /*addrlen*/) const noexcept {
        return score::cpp::expected<std::int32_t, Error>::success(8);
    }

    score::cpp::expected_blank<Error> connect(std::int32_t /*sockfd*/,
                                              const struct sockaddr* /*addr*/,
                                              socklen_t /*addrlen*/) const noexcept {
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }

    score::cpp::expected_blank<Error> setsockopt(std::int32_t /*sockfd*/,
                                                 std::int32_t level,
                                                 std::int32_t optname,
                                                 const void* /*optval*/,
                                                 socklen_t /*optlen*/) const noexcept {
        auto& state = score_pal_mock();
        state.setsockopt_calls++;
        state.setsockopt_level = level;
        state.setsockopt_name = optname;
        if (state.setsockopt_errno != 0) {
            return score::cpp::expected_blank<Error>::failure(
                Error::createFromErrno(state.setsockopt_errno));
        }
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }

    score::cpp::expected_blank<Error> getsockopt(std::int32_t /*sockfd*/,
                                                 std::int32_t /*level*/,
                                                 std::int32_t /*optname*/,
                                                 void* /*optval*/,
                                                 socklen_t* /*optlen*/) const noexcept {
        return score::cpp::expected_blank<Error>::success(score::cpp::blank{});
    }

    score::cpp::expected<ssize_t, Error> recv(std::int32_t /*sockfd*/,
                                              void* /*buf*/,
                                              size_t len,
                                              MessageFlag /*flags*/) const noexcept {
        return score::cpp::expected<ssize_t, Error>::success(static_cast<ssize_t>(len));
    }

    score::cpp::expected<ssize_t, Error> recvfrom(std::int32_t /*sockfd*/,
                                                  void* /*buf*/,
                                                  size_t len,
                                                  MessageFlag /*flags*/,
                                                  sockaddr* /*addr*/,
                                                  socklen_t* /*addrlen*/) const noexcept {
        return score::cpp::expected<ssize_t, Error>::success(static_cast<ssize_t>(len));
    }

    score::cpp::expected<ssize_t, Error> sendto(std::int32_t sockfd,
                                                const void* /*buf*/,
                                                size_t len,
                                                MessageFlag /*flags*/,
                                                const struct sockaddr* addr,
                                                socklen_t addrlen) const noexcept {
        auto& state = score_pal_mock();
        state.sendto_calls++;
        state.sendto_fd = sockfd;
        state.sendto_dest_len = 0;
        if (addr != nullptr && addrlen > 0) {
            const auto bytes = addrlen < sizeof(state.sendto_dest)
                                   ? static_cast<unsigned int>(addrlen)
                                   : static_cast<unsigned int>(sizeof(state.sendto_dest));
            std::memcpy(state.sendto_dest, addr, bytes);
            state.sendto_dest_len = bytes;
        }
        if (state.sendto_errno != 0) {
            return score::cpp::expected<ssize_t, Error>::failure(
                Error::createFromErrno(state.sendto_errno));
        }
        return score::cpp::expected<ssize_t, Error>::success(static_cast<ssize_t>(len));
    }

    score::cpp::expected<ssize_t, Error> recvmsg(std::int32_t /*sockfd*/,
                                                 msghdr* message,
                                                 MessageFlag /*flags*/) const noexcept {
        auto& state = score_pal_mock();
        state.recvmsg_calls++;
        if (state.recvmsg_errno != 0) {
            return score::cpp::expected<ssize_t, Error>::failure(
                Error::createFromErrno(state.recvmsg_errno));
        }

        const char payload[] = "score";
        ssize_t received = 0;
        if (message != nullptr && message->msg_iov != nullptr && message->msg_iovlen > 0 &&
            message->msg_iov[0].iov_base != nullptr) {
            const size_t capacity = message->msg_iov[0].iov_len;
            const size_t bytes = capacity < (sizeof(payload) - 1) ? capacity : (sizeof(payload) - 1);
            std::memcpy(message->msg_iov[0].iov_base, payload, bytes);
            received = static_cast<ssize_t>(bytes);
        }
        if (message != nullptr && message->msg_name != nullptr &&
            message->msg_namelen >= sizeof(sockaddr_in)) {
            auto* source = static_cast<sockaddr_in*>(message->msg_name);
            std::memset(source, 0, sizeof(*source));
            source->sin_family = AF_INET;
            source->sin_port = htons(30490);
            inet_pton(AF_INET, "192.0.2.1", &source->sin_addr);
            message->msg_namelen = sizeof(*source);
        }
        if (message != nullptr && message->msg_control != nullptr && state.recv_dest_ip[0] != '\0') {
            in_addr destination{};
            if (inet_pton(AF_INET, state.recv_dest_ip, &destination) == 1) {
#if defined(__APPLE__)
                const auto space = static_cast<socklen_t>(CMSG_SPACE(sizeof(destination)));
                if (message->msg_controllen >= space) {
                    std::memset(message->msg_control, 0, space);
                    auto* control = CMSG_FIRSTHDR(message);
                    if (control == nullptr) {
                        return score::cpp::expected<ssize_t, Error>::success(received);
                    }
                    control->cmsg_level = IPPROTO_IP;
                    control->cmsg_type = IP_RECVDSTADDR;
                    control->cmsg_len = CMSG_LEN(sizeof(destination));
                    std::memcpy(CMSG_DATA(control), &destination, sizeof(destination));
                    message->msg_controllen = space;
                }
#elif defined(IP_PKTINFO)
                const auto space = static_cast<socklen_t>(CMSG_SPACE(sizeof(in_pktinfo)));
                if (message->msg_controllen >= space) {
                    std::memset(message->msg_control, 0, space);
                    auto* control = CMSG_FIRSTHDR(message);
                    if (control == nullptr) {
                        return score::cpp::expected<ssize_t, Error>::success(received);
                    }
                    control->cmsg_level = IPPROTO_IP;
                    control->cmsg_type = IP_PKTINFO;
                    control->cmsg_len = CMSG_LEN(sizeof(in_pktinfo));
                    auto* info = reinterpret_cast<in_pktinfo*>(CMSG_DATA(control));
                    std::memset(info, 0, sizeof(*info));
                    info->ipi_addr = destination;
                    message->msg_controllen = space;
                }
#endif
            }
        }
        return score::cpp::expected<ssize_t, Error>::success(received);
    }

    score::cpp::expected<ssize_t, Error> send(std::int32_t /*sockfd*/,
                                              void* /*buf*/,
                                              size_t len,
                                              MessageFlag /*flags*/) const noexcept {
        return score::cpp::expected<ssize_t, Error>::success(static_cast<ssize_t>(len));
    }
};

inline Socket::MessageFlag& operator|=(Socket::MessageFlag& lhs, Socket::MessageFlag rhs) {
    using Underlying = std::underlying_type_t<Socket::MessageFlag>;
    lhs = static_cast<Socket::MessageFlag>(
        static_cast<Underlying>(static_cast<Underlying>(lhs) | static_cast<Underlying>(rhs)));
    return lhs;
}

}  // namespace score::os

inline int score_mock_getsockname(int fd, struct sockaddr* addr, socklen_t* len) {
    auto& state = score_pal_mock();
    state.getsockname_calls++;
    state.getsockname_fd = fd;
    if (state.getsockname_errno != 0) {
        errno = state.getsockname_errno;
        return -1;
    }
    if (addr != nullptr && len != nullptr && state.getsockname_len > 0 &&
        *len >= state.getsockname_len) {
        std::memcpy(addr, state.getsockname_addr, state.getsockname_len);
        *len = static_cast<socklen_t>(state.getsockname_len);
    }
    return 0;
}

inline int score_mock_shutdown(int fd, int how) {
    auto& state = score_pal_mock();
    state.shutdown_calls++;
    state.shutdown_fd = fd;
    state.shutdown_how = how;
    if (state.shutdown_errno != 0) {
        errno = state.shutdown_errno;
        return -1;
    }
    return 0;
}

inline int score_mock_select(int nfds, fd_set* /*readfds*/, fd_set* /*writefds*/,
                             fd_set* /*exceptfds*/, struct timeval* /*timeout*/) {
    auto& state = score_pal_mock();
    state.select_calls++;
    state.select_nfds = nfds;
    if (state.select_errno != 0) {
        errno = state.select_errno;
        return -1;
    }
    return state.select_result;
}

#define SOMEIP_SCORE_MOCK_HOST_CALLS 1
#define getsockname(fd, addr, len) score_mock_getsockname((fd), (addr), (len))
#define shutdown(fd, how) score_mock_shutdown((fd), (how))
#define select(nfds, readfds, writefds, exceptfds, timeout) \
    score_mock_select((nfds), (readfds), (writefds), (exceptfds), (timeout))

#endif // SOMEIP_TESTS_SCORE_OS_SOCKET_H
