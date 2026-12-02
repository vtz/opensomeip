/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#ifndef SOMEIP_PLATFORM_SCORE_MEMORY_IMPL_H
#define SOMEIP_PLATFORM_SCORE_MEMORY_IMPL_H

/**
 * @brief S-CORE / baselibs memory backend.
 */

namespace someip::platform {

/** @implements REQ_PLATFORM_SCORE_002, REQ_PAL_MEM_ALLOC, REQ_PAL_MEM_INDEPENDENT */
inline MessagePtr allocate_message() {
    return std::make_shared<Message>();
}

inline void release_message(Message* msg) {
    delete msg;  // NOLINT(cppcoreguidelines-owning-memory)
}

}  // namespace someip::platform

#endif // SOMEIP_PLATFORM_SCORE_MEMORY_IMPL_H
