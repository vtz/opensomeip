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

#include <gtest/gtest.h>
#include <transport/udp_transport.h>
#include <transport/transport.h>
#include <transport/message_rejection.h>
#include <someip/message.h>
#include <e2e/e2e_protection.h>
#include <e2e/e2e_config.h>
#include <e2e/e2e_receive_policy.h>
#include <platform/buffer_pool.h>
#include <platform/containers.h>
#include <thread>
#include <chrono>
#include <atomic>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
#include "static_pool_init.h"

using namespace someip;
using namespace someip::transport;

/**
 * @brief UDP Transport unit tests
 * @tests REQ_TRANSPORT_001a, REQ_TRANSPORT_001b, REQ_TRANSPORT_001c
 * @tests REQ_TRANSPORT_004a, REQ_TRANSPORT_004b, REQ_TRANSPORT_004c, REQ_TRANSPORT_004d
 * @tests REQ_TRANSPORT_005
 * @tests REQ_PLATFORM_LWIP_001, REQ_PLATFORM_LWIP_002
 * @tests feat_req_someip_800
 * @tests feat_req_someip_801
 * @tests feat_req_someip_802
 * @tests REQ_TRANSPORT_006, REQ_TRANSPORT_010, REQ_TRANSPORT_011
 * @tests REQ_TRANSPORT_012, REQ_TRANSPORT_013, REQ_TRANSPORT_014, REQ_TRANSPORT_015
 * @tests REQ_TRANSPORT_022, REQ_TRANSPORT_023, REQ_TRANSPORT_024
 * @tests REQ_TRANSPORT_026
 * @tests REQ_TRANSPORT_001_E01, REQ_TRANSPORT_001_E02, REQ_TRANSPORT_001_E03
 * @tests REQ_TRANSPORT_006_E01, REQ_TRANSPORT_011_E01, REQ_TRANSPORT_011_E02
 * @tests REQ_TRANSPORT_014_E01
 * @tests REQ_TP_090, REQ_TP_091
 * @tests feat_req_someiptp_785
 */
class UdpTransportTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Default config for most tests
        config.blocking = true;
        config.receive_buffer_size = 65536;
        config.send_buffer_size = 65536;
        config.reuse_address = true;
        config.reuse_port = false;
        config.enable_broadcast = false;
        config.multicast_interface = "";
        config.multicast_ttl = 1;
        config.max_message_size = 1400;
    }

    void TearDown() override {
        // Clean up any running transports
    }

    UdpTransportConfig config;
    Endpoint local_endpoint{"127.0.0.1", 0};  // Port 0 = auto-assign
};

class TestUdpListener : public ITransportListener {
public:
    void on_message_received(MessagePtr message, const Endpoint& sender) override {
        std::scoped_lock lock(mutex_);
        received_messages_.push_back({message, sender});
        cv_.notify_one();
    }

    void on_connection_lost(const Endpoint& /*endpoint*/) override {
        std::scoped_lock lock(mutex_);
        connection_lost_ = true;
        cv_.notify_one();
    }

    void on_connection_established(const Endpoint& /*endpoint*/) override {
        std::scoped_lock lock(mutex_);
        connection_established_ = true;
        cv_.notify_one();
    }

    void on_error(Result error) override {
        std::scoped_lock lock(mutex_);
        last_error_ = error;
        error_count_++;
        cv_.notify_one();
    }

    void on_message_rejected(const MessageRejectionInfo& info) override {
        std::scoped_lock lock(mutex_);
        rejections_.push_back(info);
        cv_.notify_one();
    }

    // Helper methods
    bool wait_for_message(std::chrono::milliseconds timeout = std::chrono::milliseconds(1000)) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [this]() { return !received_messages_.empty(); });
    }

    bool wait_for_error(std::chrono::milliseconds timeout = std::chrono::milliseconds(1000)) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [this]() { return error_count_ > 0; });
    }

    bool wait_for_rejection(std::chrono::milliseconds timeout = std::chrono::milliseconds(1000)) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [this]() { return !rejections_.empty(); });
    }

    bool wait_for_messages(size_t expected_count,
                           std::chrono::milliseconds timeout = std::chrono::milliseconds(1000)) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [this, expected_count]() {
            return received_messages_.size() >= expected_count;
        });
    }

    std::vector<std::pair<MessagePtr, Endpoint>> get_received_messages() {
        std::scoped_lock lock(mutex_);
        return received_messages_;
    }

    void reset() {
        std::scoped_lock lock(mutex_);
        received_messages_.clear();
        connection_lost_ = false;
        connection_established_ = false;
        last_error_ = Result::SUCCESS;
        error_count_ = 0;
        rejections_.clear();
    }

    std::vector<std::pair<MessagePtr, Endpoint>> received_messages_;
    std::vector<MessageRejectionInfo> rejections_;
    std::atomic<bool> connection_lost_{false};
    std::atomic<bool> connection_established_{false};
    std::atomic<Result> last_error_{Result::SUCCESS};
    std::atomic<int> error_count_{0};

private:
    std::mutex mutex_;
    std::condition_variable cv_;
};

// Test basic initialization with default config
TEST_F(UdpTransportTest, InitializationWithDefaultConfig) {
    UdpTransport transport(local_endpoint);

    EXPECT_FALSE(transport.is_running());
    EXPECT_FALSE(transport.is_connected());
    EXPECT_EQ(transport.get_local_endpoint().get_address(), "127.0.0.1");
}

// Test initialization with custom config
TEST_F(UdpTransportTest, InitializationWithCustomConfig) {
    config.blocking = false;
    config.receive_buffer_size = 32768;
    config.send_buffer_size = 32768;
    config.enable_broadcast = true;

    UdpTransport transport(local_endpoint, config);

    EXPECT_FALSE(transport.is_running());
    EXPECT_FALSE(transport.is_connected());
}

// Test initialization with all new config options
TEST_F(UdpTransportTest, InitializationWithFullConfig) {
    config.blocking = true;
    config.receive_buffer_size = 65536;
    config.send_buffer_size = 65536;
    config.reuse_address = true;
    config.reuse_port = true;  // New option
    config.enable_broadcast = false;
    config.multicast_interface = "";  // New option
    config.multicast_ttl = 1;  // New option
    config.max_message_size = 1400;  // New option (SOME/IP spec recommendation)

    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_TRUE(transport.is_running());

    transport.stop();
}

// Test blocking mode transport lifecycle
TEST_F(UdpTransportTest, BlockingModeLifecycle) {
    config.blocking = true;
    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;

    transport.set_listener(&listener);

    // Start transport
    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_TRUE(transport.is_running());
    EXPECT_TRUE(transport.is_connected());  // UDP socket is bound and ready

    // Check that local endpoint got assigned a port
    EXPECT_NE(transport.get_local_endpoint().get_port(), 0);

    // Stop transport
    EXPECT_EQ(transport.stop(), Result::SUCCESS);
    EXPECT_FALSE(transport.is_running());
}

// Test non-blocking mode transport lifecycle
TEST_F(UdpTransportTest, NonBlockingModeLifecycle) {
    config.blocking = false;
    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;

    transport.set_listener(&listener);

    // Start transport
    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_TRUE(transport.is_running());

    // Stop transport
    EXPECT_EQ(transport.stop(), Result::SUCCESS);
    EXPECT_FALSE(transport.is_running());
}

// Test socket configuration options
TEST_F(UdpTransportTest, SocketConfigurationOptions) {
    // Test with broadcast enabled
    config.enable_broadcast = true;
    config.receive_buffer_size = 131072;  // 128KB
    config.send_buffer_size = 131072;

    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_TRUE(transport.is_running());

    transport.stop();
}

// Test message sending (requires two transports)
TEST_F(UdpTransportTest, MessageRoundTrip) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);  // Will get different port

    TestUdpListener sender_listener;
    TestUdpListener receiver_listener;

    sender.set_listener(&sender_listener);
    receiver.set_listener(&receiver_listener);

    // Start both transports
    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    // Get the actual endpoints after binding
    Endpoint sender_endpoint = sender.get_local_endpoint();
    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    // Create and send a message
    Message message;
    message.set_service_id(0x1234);
    message.set_method_id(0x5678);
    message.set_client_id(0x9ABC);
    message.set_session_id(0xDEF0);
    message.set_protocol_version(1);
    message.set_interface_version(1);
    message.set_message_type(MessageType::REQUEST);
    message.set_return_code(ReturnCode::E_OK);

    // Add some payload
    platform::ByteBuffer payload = {0x01, 0x02, 0x03, 0x04};
    message.set_payload(payload);

    // Send message from sender to receiver
    EXPECT_EQ(sender.send_message(message, receiver_endpoint), Result::SUCCESS);

    // Wait for receiver to get the message
    EXPECT_TRUE(receiver_listener.wait_for_message());

    // Verify received message
    ASSERT_EQ(receiver_listener.received_messages_.size(), 1);
    auto [received_msg, actual_sender_endpoint] = receiver_listener.received_messages_[0];

    EXPECT_EQ(received_msg->get_service_id(), 0x1234);
    EXPECT_EQ(received_msg->get_method_id(), 0x5678);
    EXPECT_EQ(received_msg->get_client_id(), 0x9ABC);
    EXPECT_EQ(received_msg->get_session_id(), 0xDEF0);
    EXPECT_EQ(received_msg->get_payload(), payload);

    // Verify sender endpoint information
    EXPECT_EQ(actual_sender_endpoint.get_address(), sender_endpoint.get_address());
    EXPECT_EQ(actual_sender_endpoint.get_port(), sender_endpoint.get_port());

    // Clean up
    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_REJECT_001
 * @tests REQ_TRANSPORT_026
 * @brief A malformed UDP datagram produces one rejection and no message callback
 */
TEST_F(UdpTransportTest, MalformedDatagramNotifiesRejectionNotMessage) {
    config.blocking = true;
    config.enable_tp = false;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    TestUdpListener receiver_listener;
    sender.set_listener(&sender_listener);
    receiver.set_listener(&receiver_listener);

    ASSERT_EQ(sender.start(), Result::SUCCESS);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    Message bad;
    bad.set_service_id(0x1234);
    bad.set_method_id(0x5678);
    bad.set_client_id(0x9ABC);
    bad.set_session_id(0x0001);
    // Protocol Version is not a deserialize failure. An unknown message type is.
    bad.set_interface_version(1);
    bad.set_message_type(static_cast<MessageType>(0x03));
    bad.set_return_code(ReturnCode::E_OK);
    bad.set_payload({0x01, 0x02});

    EXPECT_EQ(sender.send_message(bad, receiver.get_local_endpoint()), Result::SUCCESS);

    EXPECT_TRUE(receiver_listener.wait_for_rejection());
    EXPECT_FALSE(receiver_listener.wait_for_message(std::chrono::milliseconds(150)));
    ASSERT_EQ(receiver_listener.rejections_.size(), 1u);
    EXPECT_EQ(receiver_listener.received_messages_.size(), 0u);
    const MessageRejectionInfo& info = receiver_listener.rejections_[0];
    EXPECT_EQ(info.result, Result::MALFORMED_MESSAGE);
    EXPECT_EQ(info.stage, MessageRejectionStage::DESERIALIZE);
    EXPECT_TRUE(info.has_message_id);
    EXPECT_EQ(info.message_id.service_id, 0x1234);
    EXPECT_EQ(info.message_id.method_id, 0x5678);
    EXPECT_TRUE(info.has_request_id);
    EXPECT_EQ(info.request_id.client_id, 0x9ABC);

    sender.stop();
    receiver.stop();
}

TEST(MessageRejectionIds, ShortWirePrefixReportsMessageIdOnly) {
    const uint8_t wire[] = {0x12, 0x34, 0x56, 0x78, 0xAA, 0xBB};
    MessageRejectionInfo info;
    fill_rejection_ids(info, wire, sizeof(wire));
    EXPECT_TRUE(info.has_message_id);
    EXPECT_EQ(info.message_id.service_id, 0x1234);
    EXPECT_EQ(info.message_id.method_id, 0x5678);
    EXPECT_FALSE(info.has_request_id);
}

// Test non-blocking mode behavior (should not block on receive)
TEST_F(UdpTransportTest, NonBlockingModeBehavior) {
    config.blocking = false;
    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);

    // In non-blocking mode, receive_message should return nullptr when no data
    // (this test may be timing-dependent, but should work in most cases)
    MessagePtr msg = transport.receive_message();
    // We can't guarantee no messages, but if there are none, it should return nullptr quickly

    transport.stop();
}

// Test error handling
TEST_F(UdpTransportTest, ErrorHandling) {
    UdpTransport transport(local_endpoint);
    TestUdpListener listener;
    transport.set_listener(&listener);

    // Try operations on non-started transport
    Message message;
    Endpoint remote_endpoint{"127.0.0.1", 12345};

    EXPECT_EQ(transport.send_message(message, remote_endpoint), Result::NOT_CONNECTED);
    EXPECT_EQ(transport.connect(remote_endpoint), Result::SUCCESS);  // UDP connect is different
    EXPECT_EQ(transport.disconnect(), Result::SUCCESS);
}

// Test invalid endpoint handling
TEST_F(UdpTransportTest, InvalidEndpointHandling) {
    // Invalid address (should throw in constructor)
    Endpoint invalid_endpoint{"999.999.999.999", 12345};
    EXPECT_THROW(UdpTransport transport(invalid_endpoint), std::invalid_argument);

    // Valid transport with invalid remote endpoint (transport not started)
    UdpTransport transport(local_endpoint);
    Message message;
    Endpoint invalid_remote{"invalid.address", 12345};

    // Should fail because transport is not started
    EXPECT_EQ(transport.send_message(message, invalid_remote), Result::NOT_CONNECTED);

    // Start transport and try again - should detect invalid endpoint
    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_EQ(transport.send_message(message, invalid_remote), Result::INVALID_ENDPOINT);
}

// Test multicast functionality
TEST_F(UdpTransportTest, MulticastSupport) {
    UdpTransport transport(local_endpoint);
    TestUdpListener listener;
    transport.set_listener(&listener);

    // Start the transport first
    EXPECT_EQ(transport.start(), Result::SUCCESS);

    // Now test multicast operations
    Result result1 = transport.join_multicast_group("224.0.0.1");
    Result result2 = transport.leave_multicast_group("224.0.0.1");

    // Should succeed since the functionality is implemented
    EXPECT_EQ(result1, Result::SUCCESS);
    EXPECT_EQ(result2, Result::SUCCESS);

    transport.stop();
}

/**
 * @test_case TC_UDP_MC_E01
 * @tests REQ_TRANSPORT_011_E01
 * @brief A failed multicast join returns MULTICAST_ERROR with diagnostics
 *
 * injected_multicast_join_errno skips IP_ADD_MEMBERSHIP, so the failure does
 * not depend on whether the configured interface is assigned on this host.
 */
TEST_F(UdpTransportTest, MulticastJoinFailureIsReportedWithDiagnostics) {
    config.multicast_interface = "203.0.113.1";
    config.injected_multicast_join_errno = 99;

    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_EQ(transport.join_multicast_group("239.255.255.251"), Result::MULTICAST_ERROR);

    auto const error = transport.last_multicast_error();
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->group_address, "239.255.255.251");
    EXPECT_EQ(error->interface_address, "203.0.113.1");
    EXPECT_EQ(error->system_error, 99);

    transport.stop();
}

/**
 * @test_case TC_UDP_MC_E02
 * @tests REQ_TRANSPORT_011_E01
 * @brief A successful join clears previously recorded failure context
 */
TEST_F(UdpTransportTest, MulticastJoinSuccessClearsDiagnostics) {
    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);

    // Seed diagnostics with a leave of a group that was never joined.
    EXPECT_EQ(transport.leave_multicast_group("224.0.0.1"), Result::MULTICAST_ERROR);
    ASSERT_TRUE(transport.last_multicast_error().has_value());

    EXPECT_EQ(transport.join_multicast_group("224.0.0.1"), Result::SUCCESS);
    EXPECT_FALSE(transport.last_multicast_error().has_value());
    EXPECT_EQ(transport.leave_multicast_group("224.0.0.1"), Result::SUCCESS);

    transport.stop();
}

// Test multicast address validation (per SOME/IP spec, valid range: 224.0.0.0 - 239.255.255.255)
TEST_F(UdpTransportTest, MulticastAddressValidation) {
    UdpTransport transport(local_endpoint);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);

    // Valid multicast addresses (224.0.0.0 - 239.255.255.255)
    EXPECT_EQ(transport.join_multicast_group("224.0.0.1"), Result::SUCCESS);
    EXPECT_EQ(transport.leave_multicast_group("224.0.0.1"), Result::SUCCESS);

    EXPECT_EQ(transport.join_multicast_group("239.255.255.250"), Result::SUCCESS);
    EXPECT_EQ(transport.leave_multicast_group("239.255.255.250"), Result::SUCCESS);

    // SOME/IP SD commonly uses 224.224.224.245
    EXPECT_EQ(transport.join_multicast_group("224.224.224.245"), Result::SUCCESS);
    EXPECT_EQ(transport.leave_multicast_group("224.224.224.245"), Result::SUCCESS);

    // Invalid multicast addresses (should fail)
    EXPECT_EQ(transport.join_multicast_group("192.168.1.1"), Result::INVALID_ENDPOINT);
    EXPECT_EQ(transport.join_multicast_group("255.255.255.255"), Result::INVALID_ENDPOINT);
    EXPECT_EQ(transport.join_multicast_group("10.0.0.1"), Result::INVALID_ENDPOINT);

    transport.stop();
}

// Test multicast with custom TTL setting (per SOME/IP spec, TTL should be configurable)
TEST_F(UdpTransportTest, MulticastTTLConfiguration) {
    config.multicast_ttl = 16;  // Non-default TTL value

    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);

    // Multicast should work with custom TTL
    EXPECT_EQ(transport.join_multicast_group("224.0.0.1"), Result::SUCCESS);
    EXPECT_EQ(transport.leave_multicast_group("224.0.0.1"), Result::SUCCESS);

    transport.stop();
}

// Test multicast with specific interface configuration
TEST_F(UdpTransportTest, MulticastInterfaceConfiguration) {
    config.multicast_interface = "127.0.0.1";  // Use loopback for testing

    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    EXPECT_EQ(transport.start(), Result::SUCCESS);

    // Multicast should work with specific interface
    EXPECT_EQ(transport.join_multicast_group("224.0.0.1"), Result::SUCCESS);
    EXPECT_EQ(transport.leave_multicast_group("224.0.0.1"), Result::SUCCESS);

    transport.stop();
}

// Test SO_REUSEPORT option for multicast SD port sharing
TEST_F(UdpTransportTest, ReusePortConfiguration) {
    config.reuse_port = true;
    config.reuse_address = true;

    // Create first transport on a specific port
    Endpoint endpoint1{"127.0.0.1", 30490};  // SOME/IP SD port
    UdpTransport transport1(endpoint1, config);
    TestUdpListener listener1;
    transport1.set_listener(&listener1);

    EXPECT_EQ(transport1.start(), Result::SUCCESS);

    // Create second transport on the same port (should work with SO_REUSEPORT)
    Endpoint endpoint2{"127.0.0.1", 30490};
    UdpTransport transport2(endpoint2, config);
    TestUdpListener listener2;
    transport2.set_listener(&listener2);

    // With SO_REUSEPORT, both should be able to bind to the same port
    Result result = transport2.start();
    EXPECT_EQ(result, Result::SUCCESS);

    transport1.stop();
    transport2.stop();
}

// Test configuration validation
TEST_F(UdpTransportTest, ConfigurationValidation) {
    // Test various buffer sizes
    config.receive_buffer_size = 1024;  // Minimum reasonable size
    config.send_buffer_size = 1024;
    UdpTransport transport1(local_endpoint, config);

    config.receive_buffer_size = 1048576;  // 1MB - large but reasonable
    config.send_buffer_size = 1048576;
    UdpTransport transport2(local_endpoint, config);

    // Both should initialize successfully
    EXPECT_EQ(transport1.start(), Result::SUCCESS);
    EXPECT_EQ(transport2.start(), Result::SUCCESS);

    transport1.stop();
    transport2.stop();
}

// Test basic thread safety - start/stop from different threads
TEST_F(UdpTransportTest, BasicThreadSafety) {
    config.blocking = true;
    UdpTransport transport(local_endpoint, config);
    TestUdpListener listener;
    transport.set_listener(&listener);

    // Test that we can start and stop the transport safely
    // This is a basic thread safety check
    EXPECT_EQ(transport.start(), Result::SUCCESS);
    EXPECT_TRUE(transport.is_running());

    // Multiple stop calls should be safe
    EXPECT_EQ(transport.stop(), Result::SUCCESS);
    EXPECT_FALSE(transport.is_running());

    // Multiple stop calls should still be safe (idempotent)
    EXPECT_EQ(transport.stop(), Result::SUCCESS);
}

// Test resource cleanup
TEST_F(UdpTransportTest, ResourceCleanup) {
    {
        TestUdpListener listener;
        UdpTransport transport(local_endpoint);
        transport.set_listener(&listener);

        EXPECT_EQ(transport.start(), Result::SUCCESS);
        EXPECT_TRUE(transport.is_running());
    }

    // Create another transport on same endpoint to verify cleanup
    UdpTransport transport2(local_endpoint);
    TestUdpListener listener2;
    transport2.set_listener(&listener2);

    // Should be able to start on same endpoint after cleanup
    EXPECT_EQ(transport2.start(), Result::SUCCESS);
    transport2.stop();
}

// Test message size limits per SOME/IP spec (1400 bytes payload recommended to avoid fragmentation)
TEST_F(UdpTransportTest, MessageSizeLimit) {
    config.max_message_size = 1400;  // SOME/IP recommended max

    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    TestUdpListener receiver_listener;

    sender.set_listener(&sender_listener);
    receiver.set_listener(&receiver_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    // Small message (well under 1400 bytes) - should work fine
    Message small_message;
    small_message.set_service_id(0x1234);
    small_message.set_method_id(0x5678);
    small_message.set_client_id(0x9ABC);
    small_message.set_session_id(0xDEF0);
    small_message.set_protocol_version(1);
    small_message.set_interface_version(1);
    small_message.set_message_type(MessageType::REQUEST);
    small_message.set_return_code(ReturnCode::E_OK);

    platform::ByteBuffer small_payload(100, 0xAA);  // 100 bytes
    small_message.set_payload(small_payload);

    EXPECT_EQ(sender.send_message(small_message, receiver_endpoint), Result::SUCCESS);

    // Wait for the message
    EXPECT_TRUE(receiver_listener.wait_for_message());
    EXPECT_EQ(receiver_listener.received_messages_.size(), 1);
    EXPECT_FALSE(receiver_listener.received_messages_[0].first->uses_tp())
        << "Small messages must be sent without the TP flag";

    sender.stop();
    receiver.stop();
}

// Test maximum message size (64KB limit for UDP)
TEST_F(UdpTransportTest, MaxUdpPayloadSize) {
#ifdef SOMEIP_BYTE_POOL_LARGE_COUNT
    GTEST_SKIP() << "Static allocation: large payload round-trip exhausts pool";
#endif
    config.max_message_size = 0;  // Disable size check to test raw UDP limit
    config.enable_tp = false;     // This test is a single datagram, not TP segmentation

    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    TestUdpListener receiver_listener;

    sender.set_listener(&sender_listener);
    receiver.set_listener(&receiver_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    // Large message (close to UDP max of 65507 bytes)
    Message large_message;
    large_message.set_service_id(0x1234);
    large_message.set_method_id(0x5678);
    large_message.set_client_id(0x9ABC);
    large_message.set_session_id(0xDEF1);
    large_message.set_protocol_version(1);
    large_message.set_interface_version(1);
    large_message.set_message_type(MessageType::REQUEST);
    large_message.set_return_code(ReturnCode::E_OK);

    // Create payload that fits within UDP max (accounting for SOME/IP header of 16 bytes)
    platform::ByteBuffer large_payload(60000, 0xBB);  // ~60KB
    if (large_payload.empty()) {
        GTEST_SKIP() << "Static allocation backend cannot allocate 60 KB payload";
    }
    large_message.set_payload(large_payload);

    EXPECT_EQ(sender.send_message(large_message, receiver_endpoint), Result::SUCCESS);

    // Wait for the message
    EXPECT_TRUE(receiver_listener.wait_for_message(std::chrono::milliseconds(2000)));
    EXPECT_EQ(receiver_listener.received_messages_.size(), 1);

    // Verify payload was received correctly
    auto& [received_msg, endpoint] = receiver_listener.received_messages_[0];
    EXPECT_EQ(received_msg->get_payload().size(), 60000);

    sender.stop();
    receiver.stop();
}

// Test multicast join/leave before transport started (should fail)
TEST_F(UdpTransportTest, MulticastBeforeStart) {
    UdpTransport transport(local_endpoint);
    TestUdpListener listener;
    transport.set_listener(&listener);

    // Multicast operations should fail when transport is not started
    EXPECT_EQ(transport.join_multicast_group("224.0.0.1"), Result::NOT_CONNECTED);
    EXPECT_EQ(transport.leave_multicast_group("224.0.0.1"), Result::NOT_CONNECTED);
}

// Test nPDU feature concept - multiple messages in quick succession
// Per SOME/IP spec, the UDP binding shall support transporting more than one message in a UDP packet
TEST_F(UdpTransportTest, MultipleMessagesRapidFire) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    TestUdpListener receiver_listener;

    sender.set_listener(&sender_listener);
    receiver.set_listener(&receiver_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    // Send multiple messages rapidly
    constexpr int NUM_MESSAGES = 10;
    for (int i = 0; i < NUM_MESSAGES; ++i) {
        Message message;
        message.set_service_id(0x1234);
        message.set_method_id(0x5678);
        message.set_client_id(0x9ABC);
        message.set_session_id(static_cast<uint16_t>(i + 1));
        message.set_protocol_version(1);
        message.set_interface_version(1);
        message.set_message_type(MessageType::REQUEST);
        message.set_return_code(ReturnCode::E_OK);

        platform::ByteBuffer payload = {static_cast<uint8_t>(i)};
        message.set_payload(payload);

        EXPECT_EQ(sender.send_message(message, receiver_endpoint), Result::SUCCESS);
    }

    // Wait for all messages to be received
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // Should have received all messages
    EXPECT_EQ(receiver_listener.received_messages_.size(), NUM_MESSAGES);

    // Verify session IDs are correct (in order)
    for (int i = 0; i < NUM_MESSAGES; ++i) {
        EXPECT_EQ(receiver_listener.received_messages_[i].first->get_session_id(),
                  static_cast<uint16_t>(i + 1));
    }

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_E01
 * @tests REQ_TRANSPORT_001_E01
 * @brief Test UDP bind to already-used port
 */
TEST_F(UdpTransportTest, BindToUsedPort) {
    // Bind first transport on ephemeral port
    Endpoint endpoint1{"127.0.0.1", 0};
    UdpTransport first(endpoint1, config);
    ASSERT_EQ(first.start(), Result::SUCCESS);

    // Use the same port for the second transport with reuse disabled
    uint16_t bound_port = first.get_local_endpoint().get_port();
    UdpTransportConfig no_reuse_config = config;
    no_reuse_config.reuse_address = false;
    no_reuse_config.reuse_port = false;
    Endpoint endpoint2{"127.0.0.1", bound_port};
    UdpTransport second(endpoint2, no_reuse_config);
    Result start_result = second.start();
    EXPECT_NE(start_result, Result::SUCCESS)
        << "Binding to an already-used port with reuse disabled should fail";
    if (start_result == Result::SUCCESS) {
        second.stop();
    }

    first.stop();
}

/**
 * @test_case TC_UDP_E02
 * @tests REQ_TRANSPORT_001_E02
 * @brief Test UDP send to invalid address
 */
TEST_F(UdpTransportTest, SendToInvalidAddress) {
    UdpTransport transport(local_endpoint, config);
    EXPECT_EQ(transport.start(), Result::SUCCESS);

    Message msg;
    msg.set_service_id(0x1234);
    msg.set_method_id(0x0001);
    platform::ByteBuffer payload = {0x01, 0x02, 0x03};
    msg.set_payload(payload);

    Endpoint invalid_endpoint{"0.0.0.0", 0};
    auto result = transport.send_message(msg, invalid_endpoint);
    EXPECT_NE(result, Result::SUCCESS) << "Send to 0.0.0.0:0 should fail";

    transport.stop();
}

/**
 * @test_case TC_UDP_E03
 * @tests REQ_TRANSPORT_001_E03
 * @brief Test UDP receive on unbound transport
 */
TEST_F(UdpTransportTest, ReceiveWithoutBind) {
    UdpTransport transport(local_endpoint);
    EXPECT_FALSE(transport.is_running());

    // Attempting to receive on an unbound transport should return nullptr
    auto received = transport.receive_message();
    EXPECT_EQ(received, nullptr) << "Receive on unbound transport should return nullptr";
}

/**
 * @test_case TC_UDP_E04
 * @tests REQ_TRANSPORT_006_E01
 * @brief Test UDP multicast with invalid group address
 */
TEST_F(UdpTransportTest, InvalidMulticastGroup) {
    UdpTransport transport(local_endpoint, config);
    EXPECT_EQ(transport.start(), Result::SUCCESS);

    Result joined = transport.join_multicast_group("192.168.1.1");
    EXPECT_NE(joined, Result::SUCCESS) << "Non-multicast address should be rejected";

    transport.stop();
}

/**
 * @test_case TC_UDP_E05
 * @tests REQ_TRANSPORT_011_E01, REQ_TRANSPORT_011_E02
 * @brief Test UDP message size exceeding max UDP payload
 */
TEST_F(UdpTransportTest, MessageExceedsMtu) {
#ifdef SOMEIP_BYTE_POOL_LARGE_COUNT
    GTEST_SKIP() << "Static allocation: large payload exhausts pool";
#endif
    // Disable the configurable size check to test the raw UDP max-payload rejection
    config.max_message_size = 0;
    config.enable_tp = false;
    UdpTransport transport(local_endpoint, config);
    EXPECT_EQ(transport.start(), Result::SUCCESS);

    Message msg;
    msg.set_service_id(0x1234);
    msg.set_method_id(0x0001);
    platform::ByteBuffer payload(65508, 0xAA);
    if (payload.empty()) {
        GTEST_SKIP() << "Static allocation backend cannot allocate 65 KB payload";
    }
    msg.set_payload(payload);

    Endpoint remote{"127.0.0.1", 12345};
    auto result = transport.send_message(msg, remote);
    EXPECT_NE(result, Result::SUCCESS) << "Message exceeding UDP max payload should be rejected";

    transport.stop();
}

/**
 * @test_case TC_UDP_LISTENER_QUEUE_RETENTION
 * @brief Listener-only mode must not retain messages in receive_queue_ (issue #269)
 *
 * When set_listener() is used without a receive_message() consumer, the internal
 * queue must remain empty. Before the fix, every received datagram was enqueued
 * AND dispatched to the listener, causing unbounded queue growth (memory leak on
 * POSIX, pool exhaustion on FreeRTOS).
 */
TEST_F(UdpTransportTest, ListenerOnlyDoesNotRetainQueueMessages) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    TestUdpListener receiver_listener;

    sender.set_listener(&sender_listener);
    receiver.set_listener(&receiver_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    constexpr int NUM_MESSAGES = 5;
    for (int i = 0; i < NUM_MESSAGES; ++i) {
        Message message;
        message.set_service_id(0x1234);
        message.set_method_id(0x5678);
        message.set_client_id(0x9ABC);
        message.set_session_id(static_cast<uint16_t>(i + 1));
        message.set_protocol_version(1);
        message.set_interface_version(1);
        message.set_message_type(MessageType::REQUEST);
        message.set_return_code(ReturnCode::E_OK);

        platform::ByteBuffer payload = {static_cast<uint8_t>(i)};
        message.set_payload(payload);

        EXPECT_EQ(sender.send_message(message, receiver_endpoint), Result::SUCCESS);
    }

    ASSERT_TRUE(receiver_listener.wait_for_messages(NUM_MESSAGES))
        << "Listener should have received all messages";

    MessagePtr queued = receiver.receive_message();
    EXPECT_EQ(queued, nullptr)
        << "receive_queue_ must be empty in listener-only mode (issue #269)";

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_POLLING_STILL_WORKS
 * @brief Polling mode (no listener) must still deliver messages via receive_message()
 */
TEST_F(UdpTransportTest, PollingModeWithoutListenerWorks) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    sender.set_listener(&sender_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    Message message;
    message.set_service_id(0x1234);
    message.set_method_id(0x5678);
    message.set_client_id(0x9ABC);
    message.set_session_id(0x0001);
    message.set_protocol_version(1);
    message.set_interface_version(1);
    message.set_message_type(MessageType::REQUEST);
    message.set_return_code(ReturnCode::E_OK);

    platform::ByteBuffer payload = {0x01, 0x02, 0x03};
    message.set_payload(payload);

    EXPECT_EQ(sender.send_message(message, receiver_endpoint), Result::SUCCESS);

    MessagePtr received;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
    while (std::chrono::steady_clock::now() < deadline) {
        received = receiver.receive_message();
        if (received) { break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ASSERT_NE(received, nullptr)
        << "Polling mode must still enqueue messages when no listener is set";
    EXPECT_EQ(received->get_service_id(), 0x1234);
    EXPECT_EQ(received->get_session_id(), 0x0001);

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_RECEIVE_WITH_SENDER
 * @brief receive_message_with_sender() exposes the sender endpoint in polling mode
 */
TEST_F(UdpTransportTest, ReceiveMessageWithSenderEndpoint) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    sender.set_listener(&sender_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint sender_endpoint = sender.get_local_endpoint();
    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    Message message;
    message.set_service_id(0xAAAA);
    message.set_method_id(0xBBBB);
    message.set_client_id(0xCCCC);
    message.set_session_id(0x0001);
    message.set_protocol_version(1);
    message.set_interface_version(1);
    message.set_message_type(MessageType::REQUEST);
    message.set_return_code(ReturnCode::E_OK);

    platform::ByteBuffer payload = {0x10, 0x20};
    message.set_payload(payload);

    EXPECT_EQ(sender.send_message(message, receiver_endpoint), Result::SUCCESS);

    Endpoint actual_sender;
    MessagePtr received;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
    while (std::chrono::steady_clock::now() < deadline) {
        received = receiver.receive_message_with_sender(actual_sender);
        if (received) { break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ASSERT_NE(received, nullptr);
    EXPECT_EQ(received->get_service_id(), 0xAAAA);
    EXPECT_EQ(actual_sender.get_address(), sender_endpoint.get_address());
    EXPECT_EQ(actual_sender.get_port(), sender_endpoint.get_port());

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_MODE_SWITCH
 * @brief Messages route correctly across no-listener → listener → cleared-listener transitions
 *
 * Phase 1: No listener set — messages are enqueued for polling.
 * Phase 2: Listener installed — new messages go to listener only; queue empty for new traffic.
 *          Already-queued messages from phase 1 remain drainable via polling.
 * Phase 3: Listener cleared — messages enqueue again for polling.
 */
TEST_F(UdpTransportTest, ModeSwitchPollingToListenerAndBack) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    sender.set_listener(&sender_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    auto send_msg = [&](uint16_t service_id, uint16_t session_id) {
        Message message;
        message.set_service_id(service_id);
        message.set_method_id(0x0001);
        message.set_client_id(0x0001);
        message.set_session_id(session_id);
        message.set_protocol_version(1);
        message.set_interface_version(1);
        message.set_message_type(MessageType::REQUEST);
        message.set_return_code(ReturnCode::E_OK);
        EXPECT_EQ(sender.send_message(message, receiver_endpoint), Result::SUCCESS);
    };

    auto poll_until = [&](std::chrono::milliseconds timeout = std::chrono::milliseconds(2000)) -> MessagePtr {
        MessagePtr received;
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            received = receiver.receive_message();
            if (received) { return received; }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return nullptr;
    };

    // --- Phase 1: polling mode (no listener on receiver) ---
    send_msg(0x1111, 0x0001);

    MessagePtr polled = poll_until();
    ASSERT_NE(polled, nullptr) << "Phase 1: polling must receive the message";
    EXPECT_EQ(polled->get_service_id(), 0x1111);

    // --- Phase 2: install listener ---
    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);

    send_msg(0x2222, 0x0002);

    ASSERT_TRUE(receiver_listener.wait_for_messages(1))
        << "Phase 2: listener must receive the message";
    {
        auto msgs = receiver_listener.get_received_messages();
        EXPECT_EQ(msgs[0].first->get_service_id(), 0x2222);
    }

    MessagePtr stale = receiver.receive_message();
    EXPECT_EQ(stale, nullptr) << "Phase 2: queue must be empty for new listener traffic";

    // --- Phase 3: clear listener → polling resumes ---
    receiver.set_listener(nullptr);

    send_msg(0x3333, 0x0003);

    MessagePtr polled3 = poll_until();
    ASSERT_NE(polled3, nullptr) << "Phase 3: polling must resume after listener cleared";
    EXPECT_EQ(polled3->get_service_id(), 0x3333);

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_QUEUED_BEFORE_LISTENER
 * @brief Messages already queued before listener installation remain drainable via polling
 *
 * Verifies that installing a listener does not discard or redirect messages
 * that are already sitting in receive_queue_.  Two messages are sent before
 * the listener is installed; the first is polled to confirm the receive path
 * is active, leaving the second in the queue.  After listener installation
 * the pre-existing message must still be returned by receive_message().
 */
TEST_F(UdpTransportTest, QueuedMessagesPreservedWhenListenerInstalled) {
    config.blocking = true;
    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener sender_listener;
    sender.set_listener(&sender_listener);

    EXPECT_EQ(sender.start(), Result::SUCCESS);
    EXPECT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    auto make_msg = [](uint16_t service_id, uint16_t session_id) {
        Message m;
        m.set_service_id(service_id);
        m.set_method_id(0x0001);
        m.set_client_id(0x0001);
        m.set_session_id(session_id);
        m.set_protocol_version(1);
        m.set_interface_version(1);
        m.set_message_type(MessageType::REQUEST);
        m.set_return_code(ReturnCode::E_OK);
        return m;
    };

    // Send two messages while no listener is installed (both should be queued)
    Message msg1 = make_msg(0xBEEF, 0x0001);
    Message msg2 = make_msg(0xCAFE, 0x0002);
    EXPECT_EQ(sender.send_message(msg1, receiver_endpoint), Result::SUCCESS);
    EXPECT_EQ(sender.send_message(msg2, receiver_endpoint), Result::SUCCESS);

    // Poll msg1 to confirm the receive path is active; msg2 should also
    // be enqueued by the time msg1 arrives (or shortly after).
    auto poll_until = [&]() -> MessagePtr {
        const auto dl = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
        while (std::chrono::steady_clock::now() < dl) {
            MessagePtr m = receiver.receive_message();
            if (m) { return m; }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return nullptr;
    };

    MessagePtr polled1 = poll_until();
    ASSERT_NE(polled1, nullptr) << "First message must arrive in polling mode";
    EXPECT_EQ(polled1->get_service_id(), 0xBEEF);

    // Brief wait to let the receive loop process msg2 into the queue
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Install listener — msg2 is already queued and must survive
    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);

    // Pre-existing queued message must still be drainable via polling
    MessagePtr polled2 = receiver.receive_message();
    ASSERT_NE(polled2, nullptr) << "Pre-existing queued message must survive listener installation";
    EXPECT_EQ(polled2->get_service_id(), 0xCAFE);

    // New traffic must go to the listener, not the queue
    Message msg3 = make_msg(0xFACE, 0x0003);
    EXPECT_EQ(sender.send_message(msg3, receiver_endpoint), Result::SUCCESS);
    ASSERT_TRUE(receiver_listener.wait_for_messages(1))
        << "New message must go to listener after installation";
    {
        auto msgs = receiver_listener.get_received_messages();
        EXPECT_EQ(msgs[0].first->get_service_id(), 0xFACE);
    }

    MessagePtr leaked = receiver.receive_message();
    EXPECT_EQ(leaked, nullptr) << "Listener traffic must not also be enqueued";

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_TP_REASSEMBLY
 * @tests REQ_TP_090, REQ_TP_091, REQ_TP_078
 * @tests feat_req_someiptp_785
 * @brief Large UDP payload is segmented and delivered as one message with TP flag cleared
 */
TEST_F(UdpTransportTest, TpSegmentsAndReassemblesLargePayload) {
    config.enable_tp = true;
    config.tp_config.max_segment_size = 32;  // TP chunk size, 16-byte aligned
    config.tp_config.max_message_size = 10000;
    // Budget is the serialized message. An 80-byte payload is 96 bytes on
    // the wire, which is past this ceiling, so it is segmented.
    config.max_message_size = Message::get_header_size() + 32;

    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);

    ASSERT_EQ(sender.start(), Result::SUCCESS);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    Endpoint receiver_endpoint = receiver.get_local_endpoint();

    Message large_message;
    large_message.set_service_id(0x1234);
    large_message.set_method_id(0x5678);
    large_message.set_client_id(0x9ABC);
    large_message.set_session_id(0x0001);
    large_message.set_protocol_version(1);
    large_message.set_interface_version(1);
    large_message.set_message_type(MessageType::REQUEST);
    large_message.set_return_code(ReturnCode::E_OK);

    platform::ByteBuffer payload(80);
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<uint8_t>(i & 0xFFU);
    }
    large_message.set_payload(payload);

    EXPECT_EQ(sender.send_message(large_message, receiver_endpoint), Result::SUCCESS);
    ASSERT_TRUE(receiver_listener.wait_for_message(std::chrono::milliseconds(2000)));
    ASSERT_EQ(receiver_listener.received_messages_.size(), 1u);

    const MessagePtr& received = receiver_listener.received_messages_[0].first;
    ASSERT_NE(received, nullptr);
    EXPECT_FALSE(received->uses_tp()) << "Reassembled message must have TP flag cleared";
    EXPECT_EQ(received->get_message_type(), MessageType::REQUEST);
    EXPECT_EQ(received->get_payload().size(), payload.size());
    EXPECT_EQ(received->get_payload(), payload);
    EXPECT_EQ(received->get_service_id(), 0x1234);
    EXPECT_EQ(received->get_session_id(), 0x0001);

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_TP_SMALL_NO_FLAG
 * @tests REQ_TP_090
 * @brief Small UDP messages are not TP-flagged when enable_tp is true
 */
TEST_F(UdpTransportTest, SmallMessageNotTpFlagged) {
    config.enable_tp = true;
    config.tp_config.max_segment_size = 32;

    UdpTransport sender(local_endpoint, config);
    UdpTransport receiver(local_endpoint, config);

    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);

    ASSERT_EQ(sender.start(), Result::SUCCESS);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    Message small_msg;
    small_msg.set_service_id(0x2222);
    small_msg.set_method_id(0x0001);
    small_msg.set_client_id(0x0001);
    small_msg.set_session_id(0x0001);
    small_msg.set_message_type(MessageType::REQUEST);
    small_msg.set_payload(platform::ByteBuffer{0x01, 0x02, 0x03});

    EXPECT_EQ(sender.send_message(small_msg, receiver.get_local_endpoint()), Result::SUCCESS);
    ASSERT_TRUE(receiver_listener.wait_for_message());
    ASSERT_EQ(receiver_listener.received_messages_.size(), 1u);
    EXPECT_FALSE(receiver_listener.received_messages_[0].first->uses_tp());
    EXPECT_EQ(receiver_listener.received_messages_[0].first->get_message_type(),
              MessageType::REQUEST);
    EXPECT_EQ(receiver_listener.received_messages_[0].first->get_payload().size(), 3u);

    sender.stop();
    receiver.stop();
}

namespace {

Message protect_udp_message() {
    Message message(MessageId(0x1234, 0x0007), RequestId(0x0001, 0x0002), MessageType::REQUEST,
                    ReturnCode::E_OK);
    message.set_payload(platform::ByteBuffer{0x0A, 0x0B, 0x0C, 0x0D});
    e2e::E2EConfig e2e_config(0x0100);
    e2e_config.enable_freshness = false;
    e2e::E2EProtection protection;
    EXPECT_EQ(protection.protect(message, e2e_config), Result::SUCCESS);
    return message;
}

e2e::E2EReceiveBinding udp_e2e_binding(e2e::E2EReceivePolicy policy) {
    e2e::E2EReceiveBinding binding;
    binding.service_id = 0x1234;
    binding.method_id = 0x0007;
    binding.data_id = 0x0100;
    binding.policy = policy;
    binding.enable_freshness = false;
    return binding;
}

}  // namespace

/**
 * @test_case TC_UDP_E2E_001
 * @tests REQ_E2E_RECEIVE_001
 * @brief Stack-managed UDP receive validates the default layout and rejects a bad CRC
 */
TEST_F(UdpTransportTest, StackManagedE2ERejectsCorruption) {
    config.blocking = true;
    config.enable_tp = false;
    UdpTransport sender(local_endpoint, config);

    UdpTransportConfig recv_config = config;
    ASSERT_EQ(recv_config.e2e_receive.add(udp_e2e_binding(e2e::E2EReceivePolicy::STACK_MANAGED)),
              Result::SUCCESS);
    UdpTransport receiver(local_endpoint, recv_config);

    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);
    ASSERT_EQ(sender.start(), Result::SUCCESS);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    Message good = protect_udp_message();
    const platform::ByteBuffer payload = good.get_payload();
    ASSERT_EQ(sender.send_message(good, receiver.get_local_endpoint()), Result::SUCCESS);
    ASSERT_TRUE(receiver_listener.wait_for_message());
    ASSERT_EQ(receiver_listener.received_messages_.size(), 1u);
    EXPECT_EQ(receiver_listener.received_messages_[0].first->get_payload(), payload);
    EXPECT_TRUE(receiver_listener.received_messages_[0].first->has_e2e_header());
    EXPECT_TRUE(receiver_listener.rejections_.empty());

    Message bad = protect_udp_message();
    platform::ByteBuffer flipped = bad.get_payload();
    flipped[0] ^= 0xFFU;
    bad.set_payload(flipped);
    ASSERT_EQ(sender.send_message(bad, receiver.get_local_endpoint()), Result::SUCCESS);
    ASSERT_TRUE(receiver_listener.wait_for_rejection());
    ASSERT_EQ(receiver_listener.rejections_.size(), 1u);
    EXPECT_EQ(receiver_listener.rejections_[0].stage, MessageRejectionStage::E2E_INTEGRITY);
    EXPECT_EQ(receiver_listener.rejections_[0].result, Result::INVALID_ARGUMENT);
    EXPECT_EQ(receiver_listener.rejections_[0].message_id.service_id, 0x1234);
    EXPECT_EQ(receiver_listener.rejections_[0].message_id.method_id, 0x0007);
    EXPECT_EQ(receiver_listener.received_messages_.size(), 1u);

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_E2E_002
 * @tests REQ_E2E_RECEIVE_001
 * @brief Application-managed UDP receive exposes a clean payload and E2E metadata
 */
TEST_F(UdpTransportTest, ApplicationManagedE2EExposesMetadata) {
    config.blocking = true;
    config.enable_tp = false;
    UdpTransport sender(local_endpoint, config);

    UdpTransportConfig recv_config = config;
    ASSERT_EQ(
        recv_config.e2e_receive.add(udp_e2e_binding(e2e::E2EReceivePolicy::APPLICATION_MANAGED)),
        Result::SUCCESS);
    UdpTransport receiver(local_endpoint, recv_config);

    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);
    ASSERT_EQ(sender.start(), Result::SUCCESS);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    Message sent = protect_udp_message();
    platform::ByteBuffer flipped = sent.get_payload();
    const platform::ByteBuffer original = flipped;
    flipped[0] ^= 0xFFU;
    sent.set_payload(flipped);
    ASSERT_EQ(sender.send_message(sent, receiver.get_local_endpoint()), Result::SUCCESS);
    ASSERT_TRUE(receiver_listener.wait_for_message());
    ASSERT_TRUE(receiver_listener.rejections_.empty());
    const MessagePtr& received = receiver_listener.received_messages_[0].first;
    EXPECT_EQ(received->get_payload(), flipped);
    EXPECT_EQ(received->get_payload().size(), original.size());
    ASSERT_TRUE(received->get_e2e_header().has_value());

    e2e::E2EConfig e2e_config(0x0100);
    e2e_config.enable_freshness = false;
    e2e::E2EProtection protection;
    EXPECT_EQ(protection.validate(*received, e2e_config), Result::INVALID_ARGUMENT);

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_E2E_003
 * @tests REQ_E2E_RECEIVE_001, REQ_TRANSPORT_026
 * @brief A bound datagram shorter than the SOME/IP header reports wire IDs.
 */
TEST_F(UdpTransportTest, BoundShortDatagramReportsWireIds) {
    config.blocking = true;
    config.enable_tp = false;
    UdpTransportConfig recv_config = config;
    ASSERT_EQ(recv_config.e2e_receive.add(udp_e2e_binding(e2e::E2EReceivePolicy::STACK_MANAGED)),
              Result::SUCCESS);
    UdpTransport receiver(local_endpoint, recv_config);
    TestUdpListener receiver_listener;
    receiver.set_listener(&receiver_listener);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    const someip_socket_t fd = someip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    ASSERT_NE(fd, SOMEIP_INVALID_SOCKET);
    const Endpoint dest = receiver.get_local_endpoint();
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(dest.get_port());
    ASSERT_EQ(someip_inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr), 1);

    // Twelve bytes stop try_deserialize before it writes Message IDs.
    const platform::ByteBuffer wire{0x12, 0x34, 0x00, 0x07, 0x00, 0x00, 0x00, 0x04,
                                     0x00, 0x11, 0x00, 0x22};
    ASSERT_EQ(someip_sendto(fd, wire.data(), wire.size(), 0, reinterpret_cast<sockaddr*>(&addr),
                            sizeof(addr)),
              static_cast<ssize_t>(wire.size()));
    someip_close_socket(fd);

    ASSERT_TRUE(receiver_listener.wait_for_rejection());
    ASSERT_EQ(receiver_listener.rejections_.size(), 1u);
    const MessageRejectionInfo& info = receiver_listener.rejections_[0];
    EXPECT_EQ(info.stage, MessageRejectionStage::DESERIALIZE);
    EXPECT_EQ(info.result, Result::MALFORMED_MESSAGE);
    EXPECT_TRUE(info.has_message_id);
    EXPECT_EQ(info.message_id.service_id, 0x1234);
    EXPECT_EQ(info.message_id.method_id, 0x0007);
    EXPECT_TRUE(info.has_request_id);
    EXPECT_EQ(info.request_id.client_id, 0x0011);
    EXPECT_EQ(info.request_id.session_id, 0x0022);
    EXPECT_TRUE(receiver_listener.received_messages_.empty());

    receiver.stop();
}

namespace {

constexpr size_t kSomeIpHeaderSize = 16;
constexpr size_t kApplicationPayload = 1400;
constexpr size_t kSingleDatagramSize = kSomeIpHeaderSize + kApplicationPayload;

struct CapturedDatagram {
    std::array<uint8_t, 2048> bytes{};
    size_t size{0};
};

class LoopbackPeer {
public:
    LoopbackPeer() {
        fd_ = someip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd_ == SOMEIP_INVALID_SOCKET) {
            return;
        }
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(0);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (someip_bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            someip_close_socket(fd_);
            fd_ = SOMEIP_INVALID_SOCKET;
            return;
        }
        socklen_t len = sizeof(addr);
        if (someip_getsockname(fd_, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
            port_ = ntohs(addr.sin_port);
        }
    }

    ~LoopbackPeer() {
        if (fd_ != SOMEIP_INVALID_SOCKET) {
            someip_close_socket(fd_);
        }
    }

    LoopbackPeer(const LoopbackPeer&) = delete;
    LoopbackPeer& operator=(const LoopbackPeer&) = delete;

    [[nodiscard]] bool ok() const { return fd_ != SOMEIP_INVALID_SOCKET && port_ != 0; }
    [[nodiscard]] uint16_t port() const { return port_; }

    size_t capture(std::array<CapturedDatagram, 8>& out) {
        someip_set_socket_timeout(fd_, SO_RCVTIMEO, 2000);
        size_t count = 0;
        while (count < out.size()) {
            std::array<uint8_t, 2048> buf{};
            sockaddr_in src{};
            socklen_t src_len = sizeof(src);
            const ssize_t got = someip_recvfrom(fd_, buf.data(), buf.size(), 0,
                                                reinterpret_cast<sockaddr*>(&src), &src_len);
            if (got < 0) {
                const int err = someip_socket_errno();
                if (err == SOMEIP_EINTR) {
                    continue;
                }
                break;
            }
            out[count].size = static_cast<size_t>(got);
            std::memcpy(out[count].bytes.data(), buf.data(), out[count].size);
            ++count;
            someip_set_socket_timeout(fd_, SO_RCVTIMEO, 200);
        }
        return count;
    }

private:
    someip_socket_t fd_{SOMEIP_INVALID_SOCKET};
    uint16_t port_{0};
};

Message message_with_payload(MessageType type, uint16_t session, size_t payload_size,
                             uint8_t fill) {
    Message message(MessageId(0x1234, 0x0001), RequestId(0x00A1, session), type, ReturnCode::E_OK);
    message.set_payload(platform::ByteBuffer(payload_size, fill));
    return message;
}

uint32_t read_be32(const uint8_t* bytes) {
    return (static_cast<uint32_t>(bytes[0]) << 24U) |
           (static_cast<uint32_t>(bytes[1]) << 16U) |
           (static_cast<uint32_t>(bytes[2]) << 8U) |
           static_cast<uint32_t>(bytes[3]);
}

void expect_one_unsegmented(const CapturedDatagram& datagram, MessageType type, uint8_t fill) {
    EXPECT_EQ(datagram.size, kSingleDatagramSize);
    if (datagram.size < kSingleDatagramSize) {
        return;
    }
    EXPECT_EQ(datagram.bytes[14], static_cast<uint8_t>(type));
    EXPECT_EQ(datagram.bytes[14] & 0x20U, 0u);
    EXPECT_EQ(read_be32(datagram.bytes.data() + 4), 8u + kApplicationPayload);
    EXPECT_NE(kApplicationPayload % 16u, 0u);
    bool payload_ok = true;
    for (size_t i = 0; i < kApplicationPayload; ++i) {
        if (datagram.bytes[kSomeIpHeaderSize + i] != fill) {
            payload_ok = false;
            break;
        }
    }
    EXPECT_TRUE(payload_ok);
}

}  // namespace

/**
 * @test_case TC_UDP_TP_SINGLE_1400
 * @tests REQ_TP_090
 * @brief A 1400-byte request and a 1400-byte response are each one datagram
 */
TEST(UdpSingleDatagram, PayloadOf1400IsOneDatagram) {
    UdpTransportConfig config;
    EXPECT_EQ(config.max_message_size, someip::tp::DEFAULT_SINGLE_DATAGRAM_SIZE);
    EXPECT_EQ(config.max_message_size, kSingleDatagramSize);
    EXPECT_EQ(config.tp_config.max_segment_size, someip::tp::DEFAULT_MAX_SEGMENT_PAYLOAD);
    EXPECT_EQ(config.tp_config.max_single_datagram_size, someip::tp::DEFAULT_SINGLE_DATAGRAM_SIZE);
#ifdef SOMEIP_STATIC_ALLOC
    EXPECT_FALSE(config.enable_tp);
#else
    EXPECT_TRUE(config.enable_tp);
#endif

    LoopbackPeer peer;
    ASSERT_TRUE(peer.ok());

    UdpTransport sender(Endpoint("127.0.0.1", 0), config);
    ASSERT_EQ(sender.start(), Result::SUCCESS);
    const Endpoint dest("127.0.0.1", peer.port());

    const Message request =
        message_with_payload(MessageType::REQUEST, 0x0001, kApplicationPayload, 0x11);
    ASSERT_EQ(request.get_payload().size(), kApplicationPayload);
    ASSERT_EQ(request.get_total_size(), kSingleDatagramSize);
    ASSERT_EQ(sender.send_message(request, dest), Result::SUCCESS);

    std::array<CapturedDatagram, 8> datagrams{};
    const size_t request_count = peer.capture(datagrams);
    ASSERT_EQ(request_count, 1u);
    expect_one_unsegmented(datagrams[0], MessageType::REQUEST, 0x11);

    const Message response =
        message_with_payload(MessageType::RESPONSE, 0x0001, kApplicationPayload, 0x22);
    ASSERT_EQ(response.get_total_size(), kSingleDatagramSize);
    ASSERT_EQ(sender.send_message(response, dest), Result::SUCCESS);

    const size_t response_count = peer.capture(datagrams);
    ASSERT_EQ(response_count, 1u);
    expect_one_unsegmented(datagrams[0], MessageType::RESPONSE, 0x22);

    sender.stop();
}

/**
 * @test_case TC_UDP_TP_PAST_BUDGET
 * @tests REQ_TP_090, REQ_TP_003
 * @brief A payload one byte past the UDP budget is segmented, and real segments stay aligned
 */
TEST(UdpSingleDatagram, PayloadPastDatagramBudgetIsSegmented) {
    UdpTransportConfig config;
    config.enable_tp = true;
    EXPECT_EQ(config.max_message_size, kSingleDatagramSize);

    LoopbackPeer peer;
    ASSERT_TRUE(peer.ok());

    UdpTransport sender(Endpoint("127.0.0.1", 0), config);
    ASSERT_EQ(sender.start(), Result::SUCCESS);

    constexpr size_t kOverPayload = kApplicationPayload + 1;
    const Message over =
        message_with_payload(MessageType::REQUEST, 0x0002, kOverPayload, 0x33);
    ASSERT_EQ(over.get_payload().size(), kOverPayload);
    ASSERT_EQ(over.get_total_size(), kSingleDatagramSize + 1);
    ASSERT_EQ(sender.send_message(over, Endpoint("127.0.0.1", peer.port())), Result::SUCCESS);

    std::array<CapturedDatagram, 8> datagrams{};
    const size_t count = peer.capture(datagrams);
    ASSERT_GT(count, 1u);

    size_t application_bytes = 0;
    bool saw_non_final = false;
    for (size_t i = 0; i < count; ++i) {
        const CapturedDatagram& datagram = datagrams[i];
        ASSERT_GE(datagram.size, 20u) << "segment " << i;
        EXPECT_EQ(datagram.bytes[14] & 0x20U, 0x20U) << "segment " << i << " TP flag";
        const uint32_t tp_header = read_be32(datagram.bytes.data() + 16);
        const bool more = (tp_header & 0x01U) != 0U;
        const uint32_t offset = (tp_header >> 4U) * 16U;
        const size_t segment_payload = datagram.size - 20U;
        application_bytes += segment_payload;
        if (more) {
            saw_non_final = true;
            EXPECT_EQ(segment_payload % 16U, 0u) << "non-final segment " << i;
            EXPECT_EQ(segment_payload, someip::tp::DEFAULT_MAX_SEGMENT_PAYLOAD);
        }
        if (i == 0) {
            EXPECT_EQ(offset, 0u);
        }
    }
    EXPECT_TRUE(saw_non_final);
    EXPECT_EQ(application_bytes, kOverPayload);

    UdpTransport receiver(Endpoint("127.0.0.1", 0), config);
    TestUdpListener listener;
    receiver.set_listener(&listener);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);
    ASSERT_EQ(sender.send_message(over, receiver.get_local_endpoint()), Result::SUCCESS);
    ASSERT_TRUE(listener.wait_for_message(std::chrono::milliseconds(2000)));
    ASSERT_EQ(listener.received_messages_.size(), 1u);
    const MessagePtr& received = listener.received_messages_[0].first;
    ASSERT_NE(received, nullptr);
    EXPECT_FALSE(received->uses_tp());
    EXPECT_EQ(received->get_message_type(), MessageType::REQUEST);
    EXPECT_EQ(received->get_payload().size(), kOverPayload);
    EXPECT_EQ(received->get_payload(), over.get_payload());

    sender.stop();
    receiver.stop();
}

/**
 * @test_case TC_UDP_TP_ZERO_BUDGET_RX
 * @tests REQ_TP_090
 * @brief max_message_size 0 still receives a datagram that fits the TP budget
 */
TEST(UdpSingleDatagram, ZeroMessageBudgetReceivesFittingDatagram) {
    UdpTransportConfig config;
    config.enable_tp = true;
    config.max_message_size = 0;
    config.tp_config.max_segment_size = 32;
    config.receive_buffer_size = 64;
    EXPECT_EQ(config.tp_config.max_single_datagram_size, someip::tp::DEFAULT_SINGLE_DATAGRAM_SIZE);

    constexpr size_t kPayload = 80;
    const Message message =
        message_with_payload(MessageType::REQUEST, 0x0004, kPayload, 0x44);
    ASSERT_GT(message.get_total_size(), config.receive_buffer_size);
    ASSERT_LE(message.get_total_size(), config.tp_config.max_single_datagram_size);

    UdpTransport sender(Endpoint("127.0.0.1", 0), config);
    UdpTransport receiver(Endpoint("127.0.0.1", 0), config);
    TestUdpListener listener;
    receiver.set_listener(&listener);
    ASSERT_EQ(sender.start(), Result::SUCCESS);
    ASSERT_EQ(receiver.start(), Result::SUCCESS);

    ASSERT_EQ(sender.send_message(message, receiver.get_local_endpoint()), Result::SUCCESS);
    ASSERT_TRUE(listener.wait_for_message(std::chrono::milliseconds(2000)));
    ASSERT_EQ(listener.received_messages_.size(), 1u);
    const MessagePtr& received = listener.received_messages_[0].first;
    ASSERT_NE(received, nullptr);
    EXPECT_FALSE(received->uses_tp());
    EXPECT_EQ(received->get_payload().size(), kPayload);
    EXPECT_EQ(received->get_payload(), message.get_payload());

    sender.stop();
    receiver.stop();
}
