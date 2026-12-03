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

#ifndef SOMEIP_RPC_SERVER_H
#define SOMEIP_RPC_SERVER_H

#include "common/export.h"

#include "platform/buffer_pool.h"
#include "platform/containers.h"
#include "rpc/rpc_types.h"
#include "transport/endpoint.h"
#include "transport/message_rejection.h"
#include "transport/transport.h"

#ifdef SOMEIP_STATIC_ALLOC
#include "static_config.h"
#else
#include <memory>
#endif

namespace someip::transport {
class ServiceDemux;
}

namespace someip::rpc {

/**
 * @brief Forward declaration
 */
class RpcServerImpl;

/**
 * @brief Method handler function type
 *
 * Function signature for handling RPC method calls on the server side.
 * Receives method parameters and returns result with output parameters.
 */
using MethodHandler = platform::Function<RpcResult(
    uint16_t client_id,
    uint16_t session_id,
    const platform::ByteBuffer& input_params,
    platform::ByteBuffer& output_params
)>;

/**
 * @brief SOME/IP RPC Server Interface
 *
 * This interface allows applications to register method handlers and respond
 * to incoming RPC method calls from clients.
 */
class OPENSOMEIP_API RpcServer {
public:
    /**
     * @brief Constructor
     * @param service_id Service identifier this server handles
     * @param interface_version Service major / Interface Version (default 0x01)
     * @param bind_endpoint Local bind address; default 127.0.0.1:30501 (not the SD port)
     */
    explicit RpcServer(uint16_t service_id,
                       uint8_t interface_version = 0x01,
                       const transport::Endpoint& bind_endpoint =
                           transport::Endpoint("127.0.0.1", SOMEIP_DEFAULT_RPC_PORT));

    /**
     * @brief Borrow an exclusive, stopped transport instead of creating UDP.
     * @param service_id Service identifier handled by this server.
     * @param transport Must outlive this server; the server manages start/stop.
     * @param interface_version Service major / Interface Version accepted by this server.
     * @note The supplied backend controls its bind endpoint; no default port is imposed.
     * @see transport::ITransport for the injected-transport lifecycle contract.
     */
    RpcServer(uint16_t service_id, transport::ITransport& transport,
              uint8_t interface_version = 0x01);

    /**
     * @brief Register this service on a shared socket.
     *
     * The demux borrows one UdpTransport or TcpTransport and is its listener.
     * initialize() registers service_id and does not start or stop the
     * transport. A second server with a different service id is added beside
     * this one. A second server with the same service id fails initialize()
     * and leaves the first registration in place. Two instances of one
     * service id need two demuxes on two ports.
     *
     * The demux and the transport must outlive this server. shutdown()
     * removes only this service id. Call it, and do not destroy this server,
     * from a transport callback.
     *
     * @param service_id Service identifier handled by this server.
     * @param demux Shared-socket dispatcher. Include transport/service_demux.h.
     * @param interface_version Service major accepted by this server.
     * @see transport::ServiceDemux
     */
    RpcServer(uint16_t service_id, transport::ServiceDemux& demux,
              uint8_t interface_version = 0x01);

    /**
     * @brief Destructor
     */
    ~RpcServer();

    // Delete copy and move operations
    RpcServer(const RpcServer&) = delete;
    RpcServer& operator=(const RpcServer&) = delete;
    RpcServer(RpcServer&&) = delete;
    RpcServer& operator=(RpcServer&&) = delete;

    /**
     * @brief Initialize the RPC server
     * @return true on success, false on failure
     * @note Serialized with shutdown(). Method registration before initialization is allowed.
     * @warning Do not call lifecycle operations from method/transport callbacks or capture
     *          destructors. Join outstanding API calls before destroying the server.
     */
    bool initialize();

    /**
     * @brief Shutdown the RPC server
     * @note Serialized with initialize() and other shutdown() calls through complete cleanup.
     *       Registration is rejected during teardown and allowed again after it finishes.
     * @warning Must not be called from method/transport callbacks or capture destructors:
     *          stopping the transport waits for callbacks to finish.
     */
    void shutdown();

    /**
     * @brief Result of the last transport start/stop (including failed-start cleanup).
     * @return SUCCESS initially, otherwise the last lifecycle outcome; not a receive error.
     * @note Safe to query during initialize/shutdown; object destruction must be serialized.
     */
    Result get_transport_result() const;

    /**
     * @brief Register a method handler
     *
     * @param method_id Method identifier
     * @param handler Function to handle method calls
     * @param semantics Request/response vs fire-and-forget
     * @return true if registered successfully, false if method already exists
     */
    bool register_method(MethodId method_id, MethodHandler handler,
                         MethodSemantics semantics = MethodSemantics::REQUEST_RESPONSE);

    /**
     * @brief Unregister a method handler
     *
     * @param method_id Method identifier to remove
     * @return true if unregistered, false if method not found
     */
    bool unregister_method(MethodId method_id);

    /**
     * @brief Check if method is registered
     *
     * @param method_id Method identifier
     * @return true if method is registered
     */
    bool is_method_registered(MethodId method_id) const;

    /**
     * @brief Get registered method IDs
     *
     * @return Vector of all registered method IDs
     */
    platform::Vector<MethodId> get_registered_methods() const;

    /**
     * @brief Local bind endpoint (port is assigned after initialize when using 0)
     */
    transport::Endpoint get_local_endpoint() const;

    /**
     * @brief Check if server is initialized and ready
     *
     * @return true if ready to handle RPC calls
     */
    bool is_ready() const;

    /**
     * @brief Observe structural rejections of incoming messages.
     *
     * Additive; default is no handler. Invoked on the transport receive
     * thread. Does not send a SOME/IP error response.
     *
     * @implements REQ_TRANSPORT_026
     */
    void set_message_rejection_handler(
        platform::Function<void(const transport::MessageRejectionInfo&)> handler);

    /**
     * @brief Get server statistics
     *
     * @return Statistics about handled RPC calls
     */
    struct OPENSOMEIP_API Statistics {
        uint32_t total_calls_received{0};
        uint32_t successful_calls{0};
        uint32_t failed_calls{0};
        uint32_t method_not_found_errors{0};
        std::chrono::milliseconds average_processing_time{0};
    };
    Statistics get_statistics() const;

private:
#ifdef SOMEIP_STATIC_ALLOC
    /** @implements REQ_PLATFORM_STATIC_005 */
    alignas(alignof(std::max_align_t)) char impl_storage_[SOMEIP_PIMPL_RPCSERVER_SIZE];
    RpcServerImpl* impl() noexcept { return reinterpret_cast<RpcServerImpl*>(impl_storage_); }
    const RpcServerImpl* impl() const noexcept { return reinterpret_cast<const RpcServerImpl*>(impl_storage_); }
#else
    std::unique_ptr<RpcServerImpl> impl_;
    RpcServerImpl* impl() noexcept { return impl_.get(); }
    const RpcServerImpl* impl() const noexcept { return impl_.get(); }
#endif
};

}  // namespace someip::rpc

#endif // SOMEIP_RPC_SERVER_H
