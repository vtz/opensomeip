/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

/**
 * PAL conformance tests for the S-CORE backend using fake baselibs headers.
 * The mock directory supplies score::cpp::jthread, score::os::Socket,
 * Unistd, Fcntl, and score::memory::ByteSwap. It does not replace net_impl.h.
 *
 * @tests REQ_PAL_MUTEX_LOCK, REQ_PAL_MUTEX_UNLOCK, REQ_PAL_MUTEX_TRYLOCK, REQ_PAL_MUTEX_NONCOPY
 * @tests REQ_PAL_MUTEX_UNLOCK_E01
 * @tests REQ_PAL_CV_WAIT, REQ_PAL_CV_WAIT_PRED, REQ_PAL_CV_NOTIFY_ONE, REQ_PAL_CV_NOTIFY_ALL
 * @tests REQ_PAL_CV_OWNERSHIP
 * @tests REQ_PAL_THREAD_CREATE, REQ_PAL_THREAD_JOINABLE, REQ_PAL_THREAD_JOIN, REQ_PAL_THREAD_NONCOPY
 * @tests REQ_PAL_THREAD_DTOR_E01
 * @tests REQ_PAL_LOCK_ACQUIRE, REQ_PAL_LOCK_RELEASE, REQ_PAL_LOCK_NONCOPY
 * @tests REQ_PAL_SLEEP_DURATION, REQ_PAL_SLEEP_ZERO
 * @tests REQ_PAL_MEM_ALLOC, REQ_PAL_MEM_INDEPENDENT
 * @tests REQ_PLATFORM_SCORE_001, REQ_PLATFORM_SCORE_002, REQ_PLATFORM_SCORE_003, REQ_PLATFORM_SCORE_004
 * @tests REQ_PLATFORM_SCORE_005
 */

#include "pal_conformance_tests.inc"

#include "platform/byteorder.h"
#include "platform/net.h"
#include "score_pal_mock.h"

#include <cstring>
#include <type_traits>

/**
 * @test_case TC_SCORE_THREAD_CREATE_FAIL
 * @tests REQ_PLATFORM_SCORE_001, REQ_PAL_THREAD_CREATE_E01
 * @brief A failed jthread start leaves started() false.
 */
TEST(ScoreThread, FailedCreateLeavesStartedFalse) {
    score_pal_mock_reset();
    score_pal_mock().fail_jthread = true;
    someip::platform::Thread thread([]() {});
    EXPECT_FALSE(thread.started());
    EXPECT_FALSE(thread.joinable());
    thread.join();
}

/**
 * @test_case TC_SCORE_BUILD_BACKEND
 * @tests REQ_PLATFORM_SCORE_005
 * @brief This binary compiles include/platform/score, the directory SOMEIP_USE_SCORE selects.
 */
TEST(ScoreBuild, MutexStaysStdMutex) {
    EXPECT_TRUE((std::is_same<someip::platform::Mutex, std::mutex>::value));
}

/**
 * @test_case TC_SCORE_SENDTO_DEST
 * @tests REQ_PLATFORM_SCORE_003
 * @brief someip_sendto forwards the destination to score::os::Socket::sendto.
 */
TEST(ScoreNet, SendtoRecordsDestination) {
    score_pal_mock_reset();
    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(30490);
    ASSERT_EQ(inet_pton(AF_INET, "192.0.2.1", &destination.sin_addr), 1);

    const char payload[] = "abc";
    const ssize_t sent = someip_sendto(4, payload, sizeof(payload) - 1, 0,
                                       reinterpret_cast<sockaddr*>(&destination),
                                       sizeof(destination));
    EXPECT_EQ(sent, static_cast<ssize_t>(sizeof(payload) - 1));
    EXPECT_EQ(score_pal_mock().sendto_calls, 1);
    EXPECT_EQ(score_pal_mock().sendto_fd, 4);
    EXPECT_EQ(score_pal_mock().sendto_dest_len, sizeof(destination));
    EXPECT_EQ(std::memcmp(score_pal_mock().sendto_dest, &destination, sizeof(destination)), 0);
}

/**
 * @test_case TC_SCORE_SENDTO_ERRNO
 * @tests REQ_PLATFORM_SCORE_003
 * @brief score::os::Error from sendto is visible through someip_socket_errno().
 */
TEST(ScoreNet, SendtoErrorMapsToErrno) {
    score_pal_mock_reset();
    score_pal_mock().sendto_errno = EAGAIN;
    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    const ssize_t sent = someip_sendto(4, "a", 1, 0,
                                       reinterpret_cast<sockaddr*>(&destination),
                                       sizeof(destination));
    EXPECT_EQ(sent, -1);
    EXPECT_EQ(someip_socket_errno(), EAGAIN);
}

/**
 * @test_case TC_SCORE_RECVMSG_DEST
 * @tests REQ_PLATFORM_SCORE_003
 * @brief someip_recvfrom_with_dest uses Socket::recvmsg and keeps the destination.
 */
TEST(ScoreNet, RecvmsgPreservesDestination) {
    score_pal_mock_reset();
    std::strncpy(score_pal_mock().recv_dest_ip, "198.51.100.8",
                 sizeof(score_pal_mock().recv_dest_ip) - 1);

    char buffer[16]{};
    sockaddr_in source{};
    socklen_t source_len = sizeof(source);
    char destination[16]{};
    const ssize_t received = someip_recvfrom_with_dest(
        5, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&source),
        &source_len, destination, sizeof(destination));

    EXPECT_EQ(received, 5);
    EXPECT_EQ(score_pal_mock().recvmsg_calls, 1);
    EXPECT_STREQ(buffer, "score");
    EXPECT_STREQ(destination, "198.51.100.8");
    EXPECT_EQ(source.sin_family, AF_INET);
}

/**
 * @test_case TC_SCORE_RECVMSG_ERRNO
 * @tests REQ_PLATFORM_SCORE_003
 * @brief score::os::Error from recvmsg is visible through someip_socket_errno().
 */
TEST(ScoreNet, RecvmsgErrorMapsToErrno) {
    score_pal_mock_reset();
    score_pal_mock().recvmsg_errno = EINTR;
    char buffer[8]{};
    const ssize_t received = someip_recvfrom_with_dest(
        5, buffer, sizeof(buffer), 0, nullptr, nullptr, nullptr, 0);
    EXPECT_EQ(received, -1);
    EXPECT_EQ(someip_socket_errno(), EINTR);
    EXPECT_EQ(score_pal_mock().recvmsg_calls, 1);
}

/**
 * @test_case TC_SCORE_SETSOCKOPT
 * @tests REQ_PLATFORM_SCORE_003
 * @brief someip_setsockopt calls score::os::Socket::setsockopt.
 */
TEST(ScoreNet, SetsockoptReachesSocket) {
    score_pal_mock_reset();
    int enabled = 1;
    EXPECT_EQ(someip_setsockopt(6, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)), 0);
    EXPECT_EQ(score_pal_mock().setsockopt_calls, 1);
    EXPECT_EQ(score_pal_mock().setsockopt_level, SOL_SOCKET);
    EXPECT_EQ(score_pal_mock().setsockopt_name, SO_REUSEADDR);

    score_pal_mock().setsockopt_errno = EBADF;
    EXPECT_EQ(someip_setsockopt(6, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)), -1);
    EXPECT_EQ(someip_socket_errno(), EBADF);
}

/**
 * @test_case TC_SCORE_HOST_CALLS
 * @tests REQ_PLATFORM_SCORE_003, REQ_PAL_NET_SHUTDOWN
 * @brief getsockname, select, and shutdown run from net_impl.h.
 */
TEST(ScoreNet, GetsocknameSelectShutdown) {
    score_pal_mock_reset();
    sockaddr_in scripted{};
    scripted.sin_family = AF_INET;
    scripted.sin_port = htons(30500);
    ASSERT_EQ(inet_pton(AF_INET, "192.0.2.20", &scripted.sin_addr), 1);
    std::memcpy(score_pal_mock().getsockname_addr, &scripted, sizeof(scripted));
    score_pal_mock().getsockname_len = sizeof(scripted);

    sockaddr_in actual{};
    socklen_t actual_len = sizeof(actual);
    EXPECT_EQ(someip_getsockname(9, reinterpret_cast<sockaddr*>(&actual), &actual_len), 0);
    EXPECT_EQ(score_pal_mock().getsockname_calls, 1);
    EXPECT_EQ(score_pal_mock().getsockname_fd, 9);
    EXPECT_EQ(actual.sin_port, scripted.sin_port);
    EXPECT_EQ(actual.sin_addr.s_addr, scripted.sin_addr.s_addr);

    EXPECT_EQ(someip_select(9, nullptr, nullptr, nullptr, nullptr), 1);
    EXPECT_EQ(score_pal_mock().select_calls, 1);
    EXPECT_EQ(score_pal_mock().select_nfds, 9);

    EXPECT_EQ(someip_shutdown_socket(9), 0);
    EXPECT_EQ(score_pal_mock().shutdown_calls, 1);
    EXPECT_EQ(score_pal_mock().shutdown_fd, 9);
    EXPECT_EQ(score_pal_mock().shutdown_how, SHUT_RDWR);

    score_pal_mock().getsockname_errno = EBADF;
    EXPECT_EQ(someip_getsockname(9, reinterpret_cast<sockaddr*>(&actual), &actual_len), -1);
    EXPECT_EQ(someip_socket_errno(), EBADF);
    score_pal_mock().select_errno = EINTR;
    EXPECT_EQ(someip_select(1, nullptr, nullptr, nullptr, nullptr), -1);
    EXPECT_EQ(someip_socket_errno(), EINTR);
    score_pal_mock().shutdown_errno = ENOTCONN;
    EXPECT_EQ(someip_shutdown_socket(9), -1);
    EXPECT_EQ(someip_socket_errno(), ENOTCONN);
}

/**
 * @test_case TC_SCORE_CLOSE_NONBLOCK
 * @tests REQ_PLATFORM_SCORE_003, REQ_PAL_NET_CLOSE, REQ_PAL_NET_NONBLOCK, REQ_PAL_NET_BLOCK
 * @brief close uses Unistd and O_NONBLOCK uses Fcntl.
 */
TEST(ScoreNet, CloseAndNonblock) {
    score_pal_mock_reset();
    EXPECT_EQ(someip_set_nonblocking(3), 0);
    EXPECT_EQ(score_pal_mock().fcntl_get_calls, 1);
    EXPECT_EQ(score_pal_mock().fcntl_set_calls, 1);
    EXPECT_NE(score_pal_mock().fcntl_flags & 32U, 0U);

    EXPECT_EQ(someip_set_blocking(3), 0);
    EXPECT_EQ(score_pal_mock().fcntl_flags & 32U, 0U);

    EXPECT_EQ(someip_close_socket(3), 0);
    EXPECT_EQ(score_pal_mock().close_calls, 1);
    EXPECT_EQ(score_pal_mock().close_fd, 3);

    score_pal_mock().close_errno = EIO;
    EXPECT_EQ(someip_close_socket(3), -1);
    EXPECT_EQ(someip_socket_errno(), EIO);

    score_pal_mock().fcntl_errno = EBADF;
    EXPECT_EQ(someip_set_nonblocking(3), -1);
    EXPECT_EQ(someip_socket_errno(), EBADF);
}

/**
 * @test_case TC_SCORE_BYTE_ROUNDTRIP
 * @tests REQ_PLATFORM_SCORE_004, REQ_PAL_BYTE_HTONS, REQ_PAL_BYTE_NTOHS, REQ_PAL_BYTE_HTONL, REQ_PAL_BYTE_NTOHL
 * @brief 16-bit and 32-bit values round-trip, and a big-endian host does not swap.
 */
TEST(ScoreByteOrder, SixteenAndThirtyTwoBitRoundTrip) {
    score_pal_mock_reset();
    EXPECT_FALSE(score::memory::IsSystemBigEndian());
    EXPECT_EQ(someip_htons(0x1234), static_cast<std::uint16_t>(0x3412));
    EXPECT_EQ(someip_ntohs(static_cast<std::uint16_t>(0x3412)), static_cast<std::uint16_t>(0x1234));
    EXPECT_EQ(someip_htonl(0x12345678U), 0x78563412U);
    EXPECT_EQ(someip_ntohl(0x78563412U), 0x12345678U);
    EXPECT_EQ(someip_ntohs(someip_htons(0x1234)), static_cast<std::uint16_t>(0x1234));
    EXPECT_EQ(someip_ntohl(someip_htonl(0x12345678U)), 0x12345678U);

    score_pal_mock().force_big_endian = true;
    EXPECT_TRUE(score::memory::IsSystemBigEndian());
    EXPECT_EQ(someip_htons(0x1234), static_cast<std::uint16_t>(0x1234));
    EXPECT_EQ(someip_ntohs(0x1234), static_cast<std::uint16_t>(0x1234));
    EXPECT_EQ(someip_htonl(0x12345678U), 0x12345678U);
    EXPECT_EQ(someip_ntohl(0x12345678U), 0x12345678U);
    score_pal_mock().force_big_endian = false;
}
