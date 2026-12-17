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

#ifndef SOMEIP_SD_SHARED_SOCKET_H
#define SOMEIP_SD_SHARED_SOCKET_H

#include "common/export.h"
#include "sd/sd_types.h"

#ifdef SOMEIP_STATIC_ALLOC
#include "static_config.h"
#include <cstddef>
#else
#include <memory>
#endif

namespace someip::transport {
class ITransport;
}

namespace someip::sd {

/**
 * @brief One bound SD socket shared by a co-located SdServer and SdClient.
 *
 * `server()` and `client()` are exclusive views of that socket. Each view has
 * its own listener and its own start/stop. The UDP socket starts with the
 * first view and stops when the last view stops. A start returns only after
 * the bind has finished. The other view waits for that result when the bind
 * is still in progress, so it does not observe a started socket early. One
 * thread may start a view and then the other after the first start returns.
 * A multicast group stays joined until every role that joined it has left,
 * so one role shutting down does not drop the socket or the other role's
 * membership.
 * Every datagram that did not originate on this socket is delivered whole to
 * both running views. A datagram this socket sent (multicast loopback, or a
 * unicast to itself) is not delivered: the local server's Offer must not
 * become a remote service on the local client.
 *
 * Pass both views the same SdSessionState. The socket must outlive both roles.
 * A transport lent to only one facade stays exclusive; this type is the opt-in
 * for the co-located pair.
 */
class OPENSOMEIP_API SdSharedSocket {
public:
    /**
     * @brief Bind the SD port from @p config when the first view starts.
     *
     * The bind address is 0.0.0.0 and the port is `config.multicast_port`.
     * Multicast joins use `config.unicast_address` as the interface.
     */
    explicit SdSharedSocket(const SdConfig& config);

    ~SdSharedSocket();

    SdSharedSocket(const SdSharedSocket&) = delete;
    SdSharedSocket& operator=(const SdSharedSocket&) = delete;
    SdSharedSocket(SdSharedSocket&&) = delete;
    SdSharedSocket& operator=(SdSharedSocket&&) = delete;

    /// View for SdServer. The server is this view's only listener.
    [[nodiscard]] transport::ITransport& server();

    /// View for SdClient. The client is this view's only listener.
    [[nodiscard]] transport::ITransport& client();

private:
    struct Impl;
#ifdef SOMEIP_STATIC_ALLOC
    /** @implements REQ_PLATFORM_STATIC_005 */
    alignas(alignof(std::max_align_t)) char impl_storage_[SOMEIP_PIMPL_SDSHARED_SIZE];
    Impl* impl() noexcept { return reinterpret_cast<Impl*>(impl_storage_); }
#else
    std::unique_ptr<Impl> impl_;
    Impl* impl() noexcept { return impl_.get(); }
#endif
};

}  // namespace someip::sd

#endif  // SOMEIP_SD_SHARED_SOCKET_H
