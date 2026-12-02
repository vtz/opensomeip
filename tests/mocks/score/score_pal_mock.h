/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_TESTS_SCORE_PAL_MOCK_H
#define SOMEIP_TESTS_SCORE_PAL_MOCK_H

#include <cstdint>
#include <cstring>

/**
 * Scripted calls for the score PAL fakes. The PAL headers do not include this.
 */
struct ScorePalMock {
    int sendto_errno{0};
    int sendto_calls{0};
    int sendto_fd{-1};
    unsigned char sendto_dest[128]{};
    unsigned int sendto_dest_len{0};

    int recvmsg_errno{0};
    int recvmsg_calls{0};
    char recv_dest_ip[16]{"192.0.2.10"};

    int setsockopt_calls{0};
    int setsockopt_errno{0};
    int setsockopt_level{0};
    int setsockopt_name{0};

    int getsockname_calls{0};
    int getsockname_errno{0};
    int getsockname_fd{-1};
    unsigned char getsockname_addr[128]{};
    unsigned int getsockname_len{0};

    int select_calls{0};
    int select_errno{0};
    int select_nfds{0};
    int select_result{1};

    int shutdown_calls{0};
    int shutdown_errno{0};
    int shutdown_fd{-1};
    int shutdown_how{0};

    int close_calls{0};
    int close_errno{0};
    int close_fd{-1};

    int fcntl_get_calls{0};
    int fcntl_set_calls{0};
    int fcntl_errno{0};
    std::uint32_t fcntl_flags{4};

    bool fail_jthread{false};
    bool force_big_endian{false};
};

inline ScorePalMock& score_pal_mock() {
    static ScorePalMock state;
    return state;
}

inline void score_pal_mock_reset() {
    score_pal_mock() = ScorePalMock{};
}

#endif // SOMEIP_TESTS_SCORE_PAL_MOCK_H
