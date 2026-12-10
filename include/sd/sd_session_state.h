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

#ifndef SOMEIP_SD_SESSION_STATE_H
#define SOMEIP_SD_SESSION_STATE_H

#include "sd_message.h"

#include "platform/thread.h"

#include <utility>

namespace someip::sd {

/**
 * @brief Multicast and per-peer unicast SD session counters for one source address.
 *
 * Session identity is the pair of source address and destination address.
 * Multicast and unicast are separate sequences. Each sequence starts at
 * 0x0001, increments by one per message, and wraps from 0xFFFF to 0x0001.
 * The reboot flag stays set until that wrap. 0x0000 is never emitted. The
 * reboot flag is sampled before the id is consumed, so the 0xFFFF datagram
 * still carries Reboot=1.
 *
 * Co-located SdClient and SdServer on one source address must borrow the same
 * SdSessionState. SdSharedSocket runs both roles on one UDP socket. Two sockets
 * on that port do not share unicast datagrams, and a peer that sees two
 * sequences from one source treats the second as a reboot. This object must
 * outlive every role that borrows it. A role constructed without one keeps
 * private counters and starts at session 1.
 *
 * commit_multicast and commit_unicast hold the mutex from the session id
 * through the publisher. The publisher serializes the datagram and submits it
 * to the transport, and it must not call back into this object. A later id
 * therefore cannot be sent before an earlier one on the same sequence.
 * Application callbacks run only after commit returns. stamp_multicast and
 * stamp_unicast only allocate an id; they do not order a later send.
 */
class SdSessionState {
public:
    SdSessionState() = default;
    ~SdSessionState() = default;

    SdSessionState(const SdSessionState&) = delete;
    SdSessionState& operator=(const SdSessionState&) = delete;
    SdSessionState(SdSessionState&&) = delete;
    SdSessionState& operator=(SdSessionState&&) = delete;

    /// Next multicast session id. Same wrap and reboot rules as SdSessionIdCounter.
    uint16_t stamp_multicast(SdMessage& message) {
        platform::ScopedLock const lock(mutex_);
        return stamp_multicast_locked(message);
    }

    /**
     * @brief Allocate the next multicast id and run @p publish before releasing it.
     * @return The session id when @p publish returns true, otherwise 0.
     *         A failed publish still consumes the id.
     */
    template <typename Publish>
    uint16_t commit_multicast(SdMessage& message, Publish&& publish) {
        platform::ScopedLock const lock(mutex_);
        const uint16_t session_id = stamp_multicast_locked(message);
        if (!std::forward<Publish>(publish)(session_id)) {
            return 0;
        }
        return session_id;
    }

    /**
     * @brief Next unicast session id for one peer address.
     * @return 0 when the per-peer table cannot take another address.
     */
    uint16_t stamp_unicast(SdMessage& message, const platform::String<>& peer) {
        platform::ScopedLock const lock(mutex_);
        return stamp_unicast_locked(message, peer);
    }

    /**
     * @brief Allocate the next unicast id for @p peer and run @p publish before releasing it.
     * @return 0 when the per-peer table is full or @p publish returns false.
     *         A failed publish still consumes the id.
     */
    template <typename Publish>
    uint16_t commit_unicast(SdMessage& message, const platform::String<>& peer, Publish&& publish) {
        platform::ScopedLock const lock(mutex_);
        const uint16_t session_id = stamp_unicast_locked(message, peer);
        if (session_id == 0 || !std::forward<Publish>(publish)(session_id)) {
            return 0;
        }
        return session_id;
    }

private:
    uint16_t stamp_multicast_locked(SdMessage& message) {
        apply_sd_tx_flags(message, multicast_);
        return multicast_.next();
    }

    uint16_t stamp_unicast_locked(SdMessage& message, const platform::String<>& peer) {
        if (unicast_.size() >= unicast_.max_size() &&
            unicast_.find(peer) == unicast_.end()) {
            return 0;
        }
        auto& counter = unicast_[peer];
        apply_sd_tx_flags(message, counter);
        return counter.next();
    }

    mutable platform::Mutex mutex_;
    SdSessionIdCounter multicast_;
    platform::UnorderedMap<platform::String<>, SdSessionIdCounter, 16> unicast_;
};

}  // namespace someip::sd

#endif  // SOMEIP_SD_SESSION_STATE_H
