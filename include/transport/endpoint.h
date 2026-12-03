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

#ifndef SOMEIP_TRANSPORT_ENDPOINT_H
#define SOMEIP_TRANSPORT_ENDPOINT_H

#include "common/export.h"

#include "platform/containers.h"

#include <cstdint>
#include <string>

namespace someip::transport {

/**
 * @brief Transport protocol types
 */
enum class TransportProtocol : uint8_t {
    UDP,
    TCP,
    MULTICAST_UDP
};

/**
 * @brief Network endpoint representation
 *
 * This class represents a network endpoint (IP address + port) for SOME/IP communication.
 */
class OPENSOMEIP_API Endpoint {
public:
    /**
     * @brief Unresolved endpoint
     *
     * Default construction is not a remote application destination and not a
     * local bind. The address is empty and the port is 0, so is_valid() is
     * false. Ephemeral local binds use an explicit address with port 0, for
     * example Endpoint("0.0.0.0", 0) or Endpoint("127.0.0.1", 0).
     *
     * @implements REQ_TRANSPORT_006, REQ_TRANSPORT_014
     */
    Endpoint();

    /**
     * @brief Constructor with address and port
     * @param address IP address (IPv4 or IPv6)
     * @param port Port number
     * @param protocol Transport protocol
     */
    Endpoint(const platform::String<>& address, uint16_t port,
             TransportProtocol protocol = TransportProtocol::UDP);

    /**
     * @brief Copy constructor
     */
    Endpoint(const Endpoint& other);

    /**
     * @brief Move constructor
     */
    Endpoint(Endpoint&& other) noexcept;

    /**
     * @brief Assignment operator
     */
    Endpoint& operator=(const Endpoint& other);

    /**
     * @brief Move assignment operator
     */
    Endpoint& operator=(Endpoint&& other) noexcept;

    /**
     * @brief Destructor
     */
    ~Endpoint() = default;

    // Accessors
    const platform::String<>& get_address() const { return address_; }
    void set_address(const platform::String<>& address) { address_ = address; }

    uint16_t get_port() const { return port_; }
    void set_port(uint16_t port) { port_ = port; }

    TransportProtocol get_protocol() const { return protocol_; }
    void set_protocol(TransportProtocol protocol) { protocol_ = protocol; }

    // Utility methods
    bool is_valid() const;
    bool is_multicast() const;
    bool is_ipv4() const;
    bool is_ipv6() const;
    std::string to_string() const;

    // Comparison operators
    bool operator==(const Endpoint& other) const;
    bool operator!=(const Endpoint& other) const;
    bool operator<(const Endpoint& other) const;

    // Hash function for use in unordered containers
    struct OPENSOMEIP_API Hash {
        size_t operator()(const Endpoint& endpoint) const;
    };

private:
    platform::String<> address_;
    uint16_t port_;
    TransportProtocol protocol_;

    // Helper methods
    bool is_valid_ipv4(const platform::String<>& address) const;
    bool is_valid_ipv6(const platform::String<>& address) const;
    bool is_multicast_ipv4(const platform::String<>& address) const;
};

// Predefined endpoints.
// SOMEIP_SD_MULTICAST_ENDPOINT is the SOME/IP-SD multicast destination (port 30490).
// SOMEIP_DEFAULT_UDP_ENDPOINT and SOMEIP_DEFAULT_TCP_ENDPOINT are unresolved
// application endpoints: empty address, port 0, not a remote destination, and
// not the SD port. They are not a substitute application port. An ephemeral
// local bind is an explicit address with port 0.
OPENSOMEIP_API extern const Endpoint SOMEIP_SD_MULTICAST_ENDPOINT;
OPENSOMEIP_API extern const Endpoint SOMEIP_DEFAULT_UDP_ENDPOINT;
OPENSOMEIP_API extern const Endpoint SOMEIP_DEFAULT_TCP_ENDPOINT;

}  // namespace someip::transport

#endif // SOMEIP_TRANSPORT_ENDPOINT_H
