/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_PLATFORM_SCORE_NET_IMPL_H
#define SOMEIP_PLATFORM_SCORE_NET_IMPL_H

/**
 * @brief S-CORE / baselibs networking backend.
 *
 * someip_sendto, someip_recvfrom_with_dest, and someip_setsockopt call
 * score::os::Socket. UdpSocket::TrySendTo and UdpSocket::SetSocketOption are
 * the owned-descriptor wrappers around Socket::sendto and Socket::setsockopt;
 * this backend keeps the someip_* file-descriptor surface, so those calls use
 * Socket directly and recvfrom_with_dest uses Socket::recvmsg. close uses
 * score::os::Unistd. O_NONBLOCK uses score::os::Fcntl. getsockname, select,
 * and shutdown are host calls because Socket does not provide them.
 * score::os::Error is stored in errno for someip_socket_errno().
 */

#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/uio.h>
#include <array>
#include <cstdint>
#include <cstring>

#include "score/os/unistd.h"
#include "score/os/fcntl.h"
#include "score/os/socket.h"

using someip_socket_t = int;
constexpr someip_socket_t SOMEIP_INVALID_SOCKET = -1;

namespace someip::platform::detail {

inline void score_set_errno(const score::os::Error& error) {
    errno = error.GetOsDependentErrorCode();
}

inline score::os::Socket::MessageFlag score_message_flags(int flags) {
    using Flag = score::os::Socket::MessageFlag;
    Flag converted = Flag::kNone;
#ifdef MSG_PEEK
    if ((flags & MSG_PEEK) != 0) {
        converted |= Flag::kPeek;
    }
#endif
#ifdef MSG_WAITALL
    if ((flags & MSG_WAITALL) != 0) {
        converted |= Flag::kWaitAll;
    }
#endif
#ifdef MSG_OOB
    if ((flags & MSG_OOB) != 0) {
        converted |= Flag::kOutOfBand;
    }
#endif
#ifdef MSG_DONTROUTE
    if ((flags & MSG_DONTROUTE) != 0) {
        converted |= Flag::kDONTUseGateway;
    }
#endif
#ifdef MSG_NOSIGNAL
    if ((flags & MSG_NOSIGNAL) != 0) {
        converted |= Flag::kNoSignal;
    }
#endif
#ifdef MSG_EOR
    if ((flags & MSG_EOR) != 0) {
        converted |= Flag::kTerminateRecord;
    }
#endif
#if defined(__linux__) && defined(MSG_ERRQUEUE)
    if ((flags & MSG_ERRQUEUE) != 0) {
        converted |= Flag::kErrorQueue;
    }
#endif
#ifdef MSG_WAITFORONE
    if ((flags & MSG_WAITFORONE) != 0) {
        converted |= Flag::kWaitForOne;
    }
#endif
    return converted;
}

inline bool score_domain(int domain, score::os::Socket::Domain& out) {
    switch (domain) {
    case AF_INET:
        out = score::os::Socket::Domain::kIPv4;
        return true;
    case AF_INET6:
        out = score::os::Socket::Domain::kIPv6;
        return true;
    case AF_UNIX:
        out = score::os::Socket::Domain::kUnix;
        return true;
#if defined(AF_ROUTE) && (!defined(AF_NETLINK) || AF_ROUTE != AF_NETLINK)
    case AF_ROUTE:
        out = score::os::Socket::Domain::kRoute;
        return true;
#endif
#if defined(__linux__)
    case AF_PACKET:
        out = score::os::Socket::Domain::kPacket;
        return true;
    case AF_NETLINK:
        out = score::os::Socket::Domain::kNetlink;
        return true;
#endif
    default:
        return false;
    }
}

}  // namespace someip::platform::detail

/* ---------- Socket lifecycle ----------------------------------------------- */

/** @implements REQ_PLATFORM_SCORE_003, REQ_PAL_NET_CLOSE */
static inline int someip_close_socket(someip_socket_t fd) {
    const auto result = score::os::Unistd::instance().close(fd);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return 0;
}

/** @implements REQ_PAL_NET_SHUTDOWN */
static inline int someip_shutdown_socket(someip_socket_t fd) {
    return ::shutdown(fd, SHUT_RDWR);
}

/** @implements REQ_PAL_NET_NONBLOCK, REQ_PAL_NET_MODE_E01 */
static inline int someip_set_nonblocking(someip_socket_t fd) {
    const auto current = score::os::Fcntl::instance().fcntl(
        fd, score::os::Fcntl::Command::kFileGetStatusFlags);
    if (!current.has_value()) {
        someip::platform::detail::score_set_errno(current.error());
        return -1;
    }
    auto flags = current.value();
    flags |= score::os::Fcntl::Open::kNonBlocking;
    const auto updated = score::os::Fcntl::instance().fcntl(
        fd, score::os::Fcntl::Command::kFileSetStatusFlags, flags);
    if (!updated.has_value()) {
        someip::platform::detail::score_set_errno(updated.error());
        return -1;
    }
    return 0;
}

/** @implements REQ_PAL_NET_BLOCK, REQ_PAL_NET_MODE_E01 */
static inline int someip_set_blocking(someip_socket_t fd) {
    const auto current = score::os::Fcntl::instance().fcntl(
        fd, score::os::Fcntl::Command::kFileGetStatusFlags);
    if (!current.has_value()) {
        someip::platform::detail::score_set_errno(current.error());
        return -1;
    }
    auto flags = current.value();
    flags &= ~score::os::Fcntl::Open::kNonBlocking;
    const auto updated = score::os::Fcntl::instance().fcntl(
        fd, score::os::Fcntl::Command::kFileSetStatusFlags, flags);
    if (!updated.has_value()) {
        someip::platform::detail::score_set_errno(updated.error());
        return -1;
    }
    return 0;
}

/* ---------- Socket creation & connection ----------------------------------- */

static inline someip_socket_t someip_socket(int domain, int type, int protocol) {
    score::os::Socket::Domain mapped{};
    if (!someip::platform::detail::score_domain(domain, mapped)) {
        errno = EAFNOSUPPORT;
        return SOMEIP_INVALID_SOCKET;
    }
    const auto result = score::os::Socket::instance().socket(mapped, type, protocol);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return SOMEIP_INVALID_SOCKET;
    }
    return result.value();
}

static inline int someip_bind(someip_socket_t fd, const struct sockaddr* addr,
                              socklen_t addrlen) {
    const auto result = score::os::Socket::instance().bind(fd, addr, addrlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return 0;
}

static inline int someip_listen(someip_socket_t fd, int backlog) {
    const auto result = score::os::Socket::instance().listen(fd, backlog);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return 0;
}

static inline int someip_connect(someip_socket_t fd, const struct sockaddr* addr,
                                 socklen_t addrlen) {
    const auto result = score::os::Socket::instance().connect(fd, addr, addrlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return 0;
}

static inline someip_socket_t someip_accept(someip_socket_t fd,
                                            struct sockaddr* addr,
                                            socklen_t* addrlen) {
    const auto result = score::os::Socket::instance().accept(fd, addr, addrlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return SOMEIP_INVALID_SOCKET;
    }
    return result.value();
}

static inline int someip_getsockname(someip_socket_t fd, struct sockaddr* addr,
                                     socklen_t* addrlen) {
    return ::getsockname(fd, addr, addrlen);
}

/* ---------- I/O multiplexing ----------------------------------------------- */

static inline int someip_select(int nfds, fd_set* readfds, fd_set* writefds,
                                fd_set* exceptfds, struct timeval* timeout) {
    return ::select(nfds, readfds, writefds, exceptfds, timeout);
}

/* ---------- Address conversion --------------------------------------------- */

static inline in_addr_t someip_inet_addr(const char* cp) {
    return ::inet_addr(cp);
}

static inline int someip_inet_pton(int af, const char* src, void* dst) {
    return ::inet_pton(af, src, dst);
}

static inline const char* someip_inet_ntop(int af, const void* src,
                                           char* dst, socklen_t size) {
    return ::inet_ntop(af, src, dst, size);
}

/* ---------- Socket options ------------------------------------------------- */

/** @implements REQ_PLATFORM_SCORE_003 */
static inline int someip_setsockopt(someip_socket_t fd, int level, int optname,
                                    const void* optval, socklen_t optlen) {
    const auto result = score::os::Socket::instance().setsockopt(
        fd, level, optname, optval, optlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return 0;
}

static inline int someip_getsockopt(someip_socket_t fd, int level, int optname,
                                    void* optval, socklen_t* optlen) {
    const auto result = score::os::Socket::instance().getsockopt(
        fd, level, optname, optval, optlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return 0;
}

/* ---------- Data transfer -------------------------------------------------- */

/** @implements REQ_PLATFORM_SCORE_003 */
static inline ssize_t someip_sendto(someip_socket_t fd, const void* buf,
                                    size_t len, int flags,
                                    const struct sockaddr* dest,
                                    socklen_t addrlen) {
    const auto result = score::os::Socket::instance().sendto(
        fd, buf, len, someip::platform::detail::score_message_flags(flags), dest, addrlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return result.value();
}

static inline ssize_t someip_recvfrom(someip_socket_t fd, void* buf,
                                      size_t len, int flags,
                                      struct sockaddr* src,
                                      socklen_t* addrlen) {
    const auto result = score::os::Socket::instance().recvfrom(
        fd, buf, len, someip::platform::detail::score_message_flags(flags), src, addrlen);
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return result.value();
}

/**
 * @brief Enable ancillary destination-address reporting on a UDP socket.
 *
 * Uses IP_PKTINFO (Linux) or IP_RECVDSTADDR (Darwin). Returns 0 on success.
 */
static inline int someip_enable_recv_dest(someip_socket_t fd) {
#if defined(__APPLE__)
    int on = 1;
    return someip_setsockopt(fd, IPPROTO_IP, IP_RECVDSTADDR, &on, sizeof(on));
#elif defined(IP_PKTINFO)
    int on = 1;
    return someip_setsockopt(fd, IPPROTO_IP, IP_PKTINFO, &on, sizeof(on));
#else
    (void)fd;
    return -1;
#endif
}

/**
 * @brief recvfrom that also reports the IPv4 destination of the datagram.
 *
 * dest_ip is filled with a dotted IPv4 string when ancillary data is present;
 * otherwise dest_ip[0] is set to '\\0' (unknown destination).
 * @implements REQ_PLATFORM_SCORE_003
 */
static inline ssize_t someip_recvfrom_with_dest(someip_socket_t fd, void* buf,
                                                size_t len, int flags,
                                                struct sockaddr* src,
                                                socklen_t* addrlen,
                                                char* dest_ip, size_t dest_ip_len) {
    if (dest_ip != nullptr && dest_ip_len > 0) {
        dest_ip[0] = '\0';
    }

    struct iovec iov{};
    iov.iov_base = buf;
    iov.iov_len = len;

    struct msghdr msg{};
    msg.msg_name = src;
    msg.msg_namelen = (addrlen != nullptr) ? *addrlen : 0;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    alignas(struct cmsghdr) std::array<char, 256> cmsg_buf{};
    msg.msg_control = cmsg_buf.data();
    msg.msg_controllen = cmsg_buf.size();

    const auto result = score::os::Socket::instance().recvmsg(
        fd, &msg, someip::platform::detail::score_message_flags(flags));
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    if (addrlen != nullptr) {
        *addrlen = msg.msg_namelen;
    }

    if (dest_ip == nullptr || dest_ip_len == 0) {
        return result.value();
    }

    for (struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg); cmsg != nullptr;
         cmsg = CMSG_NXTHDR(&msg, cmsg)) {
        if (cmsg->cmsg_level != IPPROTO_IP) {
            continue;
        }
#if defined(__APPLE__)
        if (cmsg->cmsg_type == IP_RECVDSTADDR) {
            const auto* addr = reinterpret_cast<const struct in_addr*>(CMSG_DATA(cmsg));
            ::inet_ntop(AF_INET, addr, dest_ip, static_cast<socklen_t>(dest_ip_len));
            break;
        }
#elif defined(IP_PKTINFO)
        if (cmsg->cmsg_type == IP_PKTINFO) {
            const auto* pkt = reinterpret_cast<const struct in_pktinfo*>(CMSG_DATA(cmsg));
            ::inet_ntop(AF_INET, &pkt->ipi_addr, dest_ip, static_cast<socklen_t>(dest_ip_len));
            break;
        }
#endif
    }

    return result.value();
}

static inline ssize_t someip_send(someip_socket_t fd, const void* buf,
                                  size_t len, int flags) {
    const auto result = score::os::Socket::instance().send(
        fd, const_cast<void*>(buf), len, someip::platform::detail::score_message_flags(flags));
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return result.value();
}

static inline ssize_t someip_recv(someip_socket_t fd, void* buf,
                                  size_t len, int flags) {
    const auto result = score::os::Socket::instance().recv(
        fd, buf, len, someip::platform::detail::score_message_flags(flags));
    if (!result.has_value()) {
        someip::platform::detail::score_set_errno(result.error());
        return -1;
    }
    return result.value();
}

/* ---------- Timeout helper ------------------------------------------------- */

static inline int someip_set_socket_timeout(someip_socket_t fd, int optname,
                                            int timeout_ms) {
    struct timeval tv{};
    tv.tv_sec  = timeout_ms / 1000;
    tv.tv_usec = static_cast<long>(timeout_ms % 1000) * 1000L;
    return someip_setsockopt(fd, SOL_SOCKET, optname, &tv, sizeof(tv));
}

/* ---------- Error reporting ------------------------------------------------ */

static inline int someip_socket_errno() { return errno; }

#define SOMEIP_EAGAIN      EAGAIN
#define SOMEIP_EWOULDBLOCK EWOULDBLOCK
#define SOMEIP_EINPROGRESS EINPROGRESS
#define SOMEIP_EBADF       EBADF
#define SOMEIP_EINTR       EINTR
#define SOMEIP_ETIMEDOUT   ETIMEDOUT

#ifdef SOMEIP_SCORE_MOCK_HOST_CALLS
#undef getsockname
#undef shutdown
#undef select
#endif

#endif // SOMEIP_PLATFORM_SCORE_NET_IMPL_H
