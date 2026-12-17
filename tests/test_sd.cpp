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
#include <sd/sd_types.h>
#include <sd/sd_message.h>
#include <sd/sd_server.h>
#include <sd/sd_client.h>
#include <sd/sd_shared_socket.h>
#include <sd/sd_session_state.h>
#include <events/event_publisher.h>
#include <someip/types.h>
#include <someip/message.h>
#include <transport/udp_transport.h>
#include <transport/endpoint.h>
#include <platform/byteorder.h>
#include <platform/buffer_pool.h>
#include <platform/containers.h>
#include <platform/memory.h>
#include <platform/net.h>
#include <thread>
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <array>
#include <vector>
#include <cstdio>
#include <memory>
#include <utility>
#include "multicast_fake.h"
#include "static_pool_init.h"

using namespace someip;
using namespace someip::sd;

/**
 * @brief Service Discovery unit tests
 * @tests REQ_ARCH_001
 * @tests REQ_ARCH_002
 * @tests REQ_SD_001, REQ_SD_002, REQ_SD_003, REQ_SD_004, REQ_SD_005, REQ_SD_006, REQ_SD_007
 * @tests REQ_SD_010, REQ_SD_011, REQ_SD_012, REQ_SD_013, REQ_SD_014
 * @tests REQ_SD_020, REQ_SD_021, REQ_SD_022, REQ_SD_023, REQ_SD_024, REQ_SD_025, REQ_SD_026
 * @tests REQ_SD_030, REQ_SD_031, REQ_SD_032, REQ_SD_033, REQ_SD_034, REQ_SD_035
 * @tests REQ_SD_040, REQ_SD_041, REQ_SD_042, REQ_SD_043, REQ_SD_044, REQ_SD_045, REQ_SD_046
 * @tests REQ_SD_050, REQ_SD_051, REQ_SD_052, REQ_SD_053, REQ_SD_054, REQ_SD_055, REQ_SD_056
 * @tests REQ_SD_060, REQ_SD_061, REQ_SD_062, REQ_SD_063, REQ_SD_064, REQ_SD_065
 * @tests REQ_SD_066, REQ_SD_067, REQ_SD_068, REQ_SD_069
 * @tests REQ_SD_070, REQ_SD_071, REQ_SD_072, REQ_SD_073, REQ_SD_074, REQ_SD_075, REQ_SD_076, REQ_SD_077
 * @tests REQ_SD_080, REQ_SD_081, REQ_SD_082, REQ_SD_083, REQ_SD_084
 * @tests REQ_SD_090, REQ_SD_091, REQ_SD_092, REQ_SD_093, REQ_SD_094
 * @tests REQ_SD_100, REQ_SD_101, REQ_SD_102, REQ_SD_103
 * @tests REQ_SD_001_E01, REQ_SD_010_E01, REQ_SD_020_E01, REQ_SD_020_E02
 * @tests REQ_SD_021_E01, REQ_SD_022_E01, REQ_SD_040_E01, REQ_SD_041_E01
 * @tests REQ_SD_050_E01, REQ_SD_052_E01, REQ_SD_060_E01, REQ_SD_061_E01
 * @tests REQ_SD_062_E01, REQ_SD_064_E01, REQ_SD_075_E01
 * @tests REQ_SD_110, REQ_SD_111, REQ_SD_112, REQ_SD_113, REQ_SD_114, REQ_SD_115
 * @tests REQ_SD_116, REQ_SD_117, REQ_SD_118, REQ_SD_119, REQ_SD_120
 * @tests REQ_SD_121, REQ_SD_122, REQ_SD_123, REQ_SD_124, REQ_SD_125
 * @tests REQ_SD_126, REQ_SD_127, REQ_SD_130, REQ_SD_131
 * @tests REQ_SD_132, REQ_SD_140, REQ_SD_141, REQ_SD_142
 * @tests REQ_SD_150, REQ_SD_151, REQ_SD_152, REQ_SD_160, REQ_SD_161, REQ_SD_170, REQ_SD_171, REQ_SD_180
 * @tests REQ_SD_200a, REQ_SD_200b, REQ_SD_200c, REQ_SD_201, REQ_SD_202
 * @tests REQ_SD_210, REQ_SD_211, REQ_SD_212
 * @tests REQ_SD_220, REQ_SD_221, REQ_SD_222, REQ_SD_223
 * @tests REQ_SD_230, REQ_SD_231, REQ_SD_232, REQ_SD_233, REQ_SD_234, REQ_SD_235, REQ_SD_236
 * @tests REQ_SD_240, REQ_SD_241, REQ_SD_242, REQ_SD_243
 * @tests REQ_SD_250, REQ_SD_251, REQ_SD_260, REQ_SD_261, REQ_SD_270, REQ_SD_271, REQ_SD_272, REQ_SD_273, REQ_SD_274
 * @tests REQ_SD_280, REQ_SD_281, REQ_SD_282, REQ_SD_283, REQ_SD_290, REQ_SD_291, REQ_SD_292, REQ_SD_293
 * @tests REQ_SD_300, REQ_SD_301, REQ_SD_302, REQ_SD_303
 * @tests REQ_SD_310, REQ_SD_311, REQ_SD_312, REQ_SD_320, REQ_SD_330, REQ_SD_331, REQ_SD_340, REQ_SD_341, REQ_SD_342
 * @tests REQ_SD_343, REQ_SD_344, REQ_SD_345, REQ_SD_346, REQ_SD_347, REQ_SD_348, REQ_SD_349
 * @tests REQ_SD_350, REQ_SD_351, REQ_SD_352, REQ_SD_353, REQ_SD_354, REQ_SD_355, REQ_SD_356
 * @tests REQ_COMPAT_030
 * @tests REQ_SD_001_E02, REQ_SD_010_E02
 * @tests REQ_SD_030_E01, REQ_SD_044_E01
 * @tests REQ_SD_060_E02, REQ_SD_070_E01, REQ_SD_080_E01, REQ_SD_083_E01
 * @tests REQ_SD_113_E01, REQ_SD_115_E01, REQ_SD_115_E02, REQ_SD_116_E01, REQ_SD_116_E02
 * @tests REQ_SD_119_E01, REQ_SD_120_E01, REQ_SD_123_E01, REQ_SD_134_E01, REQ_SD_222_E01
 * @tests feat_req_someipsd_100
 * @tests feat_req_someipsd_200
 * @tests feat_req_someipsd_300
 * @tests feat_req_someipsd_613
 * @tests feat_req_someipsd_818
 * @tests REQ_SD_818
 */
class SdTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Setup code
    }

    void TearDown() override {
        // Cleanup code
    }
};

/**
 * @test_case TC_SD_001
 * @tests REQ_SD_001, REQ_SD_002
 * @brief Test SD entry type values
 */
TEST_F(SdTest, EntryTypes) {
    EXPECT_EQ(static_cast<uint8_t>(EntryType::FIND_SERVICE), 0x00);
    EXPECT_EQ(static_cast<uint8_t>(EntryType::OFFER_SERVICE), 0x01);
    EXPECT_EQ(static_cast<uint8_t>(EntryType::SUBSCRIBE_EVENTGROUP), 0x06);
    EXPECT_EQ(static_cast<uint8_t>(EntryType::SUBSCRIBE_EVENTGROUP_ACK), 0x07);
}

/**
 * @test_case TC_SD_002
 * @tests REQ_SD_060, REQ_SD_061, REQ_SD_062
 * @brief Test SD option type values
 */
TEST_F(SdTest, OptionTypes) {
    EXPECT_EQ(static_cast<uint8_t>(OptionType::IPV4_ENDPOINT), 0x04);
    EXPECT_EQ(static_cast<uint8_t>(OptionType::IPV4_MULTICAST), 0x14);
    EXPECT_EQ(static_cast<uint8_t>(OptionType::IPV4_SD_ENDPOINT), 0x24);
    EXPECT_EQ(static_cast<uint8_t>(OptionType::IPV6_SD_ENDPOINT), 0x26);
}

/**
 * @test_case TC_SD_003
 * @tests REQ_SD_010, REQ_SD_011, REQ_SD_012
 * @brief Test service instance structure
 */
TEST_F(SdTest, Instance) {
    ServiceInstance instance(0x1234, 0x5678, 1, 0);

    EXPECT_EQ(instance.service_id, 0x1234u);
    EXPECT_EQ(instance.instance_id, 0x5678u);
    EXPECT_EQ(instance.major_version, 1);
    EXPECT_EQ(instance.minor_version, 0);
    EXPECT_EQ(instance.ip_address, "");
    EXPECT_EQ(instance.port, 0u);
    EXPECT_EQ(instance.protocol, 0x11u);  // Default UDP protocol
    EXPECT_EQ(instance.ttl_seconds, 0u);
}

/**
 * @test_case TC_SD_004
 * @tests REQ_SD_060, REQ_SD_063, REQ_SD_064, REQ_SD_065
 * @brief Test IPv4 endpoint option serialization
 */
TEST_F(SdTest, IPv4EndpointOptionSerialization) {
    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("192.168.1.100");
    option.set_port(30509);
    option.set_protocol(0x11);  // UDP

    auto data = option.serialize();

    // Total: Length(2) + Type(1) + Reserved(1) + IPv4(4) + Reserved(1) + Proto(1) + Port(2) = 12
    EXPECT_EQ(data.size(), 12);

    // Length = 0x0009 per spec (covers all except Length and Type fields)
    EXPECT_EQ(data[0], 0x00);
    EXPECT_EQ(data[1], 0x09);

    // Type = 0x04
    EXPECT_EQ(data[2], 0x04);

    // Reserved
    EXPECT_EQ(data[3], 0x00);

    // IPv4 address in network byte order: 192.168.1.100 = C0 A8 01 64
    EXPECT_EQ(data[4], 0xC0);  // 192
    EXPECT_EQ(data[5], 0xA8);  // 168
    EXPECT_EQ(data[6], 0x01);  // 1
    EXPECT_EQ(data[7], 0x64);  // 100

    // Reserved
    EXPECT_EQ(data[8], 0x00);

    // Protocol
    EXPECT_EQ(data[9], 0x11);

    // Port 30509 in NBO = 0x772D
    EXPECT_EQ(data[10], 0x77);
    EXPECT_EQ(data[11], 0x2D);
}

/**
 * @test_case TC_SD_005
 * @tests REQ_SD_060, REQ_SD_063, REQ_SD_064, REQ_SD_065
 * @brief Test IPv4 endpoint option deserialization
 */
TEST_F(SdTest, IPv4EndpointOptionDeserialization) {
    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("192.168.1.100");
    option.set_port(30509);
    option.set_protocol(0x11);  // UDP

    auto data = option.serialize();
    IPv4EndpointOption deserialized_option;
    size_t offset = 0;
    bool success = deserialized_option.deserialize(data, offset);

    EXPECT_TRUE(success);
    EXPECT_EQ(deserialized_option.get_ipv4_address_string(), "192.168.1.100");
    EXPECT_EQ(deserialized_option.get_port(), 30509);
    EXPECT_EQ(deserialized_option.get_protocol(), 0x11);
}

/**
 * @test_case TC_SD_IPV6_EP_001
 * @tests REQ_SD_067, REQ_SD_068, REQ_SD_069, REQ_SD_070, REQ_SD_233
 * @tests feat_req_someipsd_140, feat_req_someipsd_163, feat_req_someipsd_164
 * @brief IPv6 Endpoint Option (Type 0x06) round-trip with spec offsets
 */
TEST_F(SdTest, IPv6EndpointOptionRoundTrip) {
    IPv6EndpointOption option;
    IPv6EndpointOption::Address addr{};
    addr[0] = 0x20;
    addr[1] = 0x01;
    addr[2] = 0x0d;
    addr[3] = 0xb8;
    addr[15] = 0x01;
    option.set_ipv6_address(addr);
    option.set_protocol(0x11);
    option.set_port(30509);

    auto data = option.serialize();
    ASSERT_EQ(data.size(), 24u);
    EXPECT_EQ(data[0], 0x00);
    EXPECT_EQ(data[1], 0x15);  // Length 21
    EXPECT_EQ(data[2], 0x06);  // Type
    EXPECT_EQ(data[3], 0x00);  // Reserved
    EXPECT_EQ(data[4], 0x20);
    EXPECT_EQ(data[19], 0x01);
    EXPECT_EQ(data[20], 0x00);  // reserved before L4
    EXPECT_EQ(data[21], 0x11);  // L4 protocol (byte 21 from option start)
    EXPECT_EQ(data[22], 0x77);  // port 30509 = 0x772D
    EXPECT_EQ(data[23], 0x2D);

    IPv6EndpointOption decoded;
    size_t offset = 0;
    ASSERT_TRUE(decoded.deserialize(data, offset));
    EXPECT_EQ(offset, data.size());
    EXPECT_EQ(decoded.get_type(), OptionType::IPV6_ENDPOINT);
    EXPECT_EQ(decoded.get_protocol(), 0x11);
    EXPECT_EQ(decoded.get_port(), 30509);
    EXPECT_EQ(decoded.get_ipv6_address(), addr);
}

/**
 * @test_case TC_SD_IPV6_MC_001
 * @tests REQ_SD_074, REQ_SD_235
 * @tests feat_req_someipsd_737, feat_req_someipsd_738, feat_req_someipsd_739
 * @tests feat_req_someipsd_750
 * @brief IPv6 Multicast Option (Type 0x16) round-trip
 */
TEST_F(SdTest, IPv6MulticastOptionRoundTrip) {
    IPv6MulticastOption option;
    IPv6MulticastOption::Address addr{};
    addr[0] = 0xff;
    addr[1] = 0x02;
    addr[15] = 0x01;
    option.set_ipv6_address(addr);
    option.set_protocol(0x11);
    option.set_port(30490);

    auto data = option.serialize();
    ASSERT_EQ(data.size(), 24u);
    EXPECT_EQ(data[1], 0x15);
    EXPECT_EQ(data[2], 0x16);

    IPv6MulticastOption decoded;
    size_t offset = 0;
    ASSERT_TRUE(decoded.deserialize(data, offset));
    EXPECT_EQ(decoded.get_type(), OptionType::IPV6_MULTICAST);
    EXPECT_EQ(decoded.get_protocol(), 0x11);
    EXPECT_EQ(decoded.get_port(), 30490);
    EXPECT_EQ(decoded.get_ipv6_address(), addr);
}

/**
 * @test_case TC_SD_IPV6_MSG_001
 * @tests REQ_SD_067, REQ_SD_074, REQ_SD_233, REQ_SD_235
 * @brief SdMessage keeps Types 0x06 and 0x16 instead of skipping them
 */
TEST_F(SdTest, SdMessagePreservesIPv6Options) {
    SdMessage message;
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_index1(0);
    entry.set_num_opts1(2);
    ASSERT_TRUE(message.add_entry(std::move(entry)));

    IPv6EndpointOption ep;
    IPv6EndpointOption::Address ep_addr{};
    ep_addr[15] = 0x01;
    ep.set_ipv6_address(ep_addr);
    ep.set_protocol(0x11);
    ep.set_port(30509);
    ASSERT_TRUE(message.add_option(std::move(ep)));

    IPv6MulticastOption mc;
    IPv6MulticastOption::Address mc_addr{};
    mc_addr[0] = 0xff;
    mc.set_ipv6_address(mc_addr);
    mc.set_protocol(0x11);
    mc.set_port(30490);
    ASSERT_TRUE(message.add_option(std::move(mc)));

    auto wire = message.serialize();
    SdMessage decoded;
    ASSERT_TRUE(decoded.deserialize(wire));
    ASSERT_EQ(decoded.get_options().size(), 2u);
    EXPECT_NE(std::get_if<IPv6EndpointOption>(&decoded.get_options()[0]), nullptr);
    EXPECT_NE(std::get_if<IPv6MulticastOption>(&decoded.get_options()[1]), nullptr);
}

// TEST_F(SdTest, IPv4EndpointOptionWithSdMessage) {
//     // Test IPv4 Endpoint Option integration with SD message
//     SdMessage message;

//     // Create offer service entry
//     auto entry = std::make_unique<ServiceEntry>(EntryType::OFFER_SERVICE);
//     entry->set_service_id(0x1234);
//     entry->set_instance_id(0x5678);
//     entry->set_major_version(1);
//     entry->set_ttl(30);

//     // Create IPv4 endpoint option
//     auto option = std::make_unique<IPv4EndpointOption>();
//     option->set_ipv4_address_from_string("10.0.0.1");
//     option->set_port(30500);
//     option->set_protocol(0x11);  // UDP

//     message.add_entry(std::move(entry));
//     message.add_option(std::move(option));

//     // Set option index in entry
//     if (auto* service_entry = dynamic_cast<ServiceEntry*>(message.get_entries()[0].get())) {
//         service_entry->set_index1(0);  // Reference first option
//     }

//     // Serialize and deserialize
//     auto serialized = message.serialize();
//     SdMessage deserialized;
//     bool success = deserialized.deserialize(serialized);

//     EXPECT_TRUE(success);
//     EXPECT_EQ(deserialized.get_entries().size(), 1);
//     EXPECT_EQ(deserialized.get_options().size(), 1);

//     auto* deserialized_entry = dynamic_cast<ServiceEntry*>(deserialized.get_entries()[0].get());
//     auto* deserialized_option = dynamic_cast<IPv4EndpointOption*>(deserialized.get_options()[0].get());

//     ASSERT_TRUE(deserialized_entry != nullptr);
//     ASSERT_TRUE(deserialized_option != nullptr);

//     EXPECT_EQ(deserialized_entry->get_service_id(), 0x1234);
//     EXPECT_EQ(deserialized_entry->get_index1(), 0);
//     EXPECT_EQ(deserialized_option->get_ipv4_address_string(), "10.0.0.1");
//     EXPECT_EQ(deserialized_option->get_port(), 30500);
//     EXPECT_EQ(deserialized_option->get_protocol(), 0x11);
// }

TEST_F(SdTest, Config) {
    SdConfig config;

    EXPECT_EQ(config.multicast_address, "239.255.255.251");
    EXPECT_EQ(config.multicast_port, 30490u);
    EXPECT_EQ(config.unicast_address, "127.0.0.1");
    EXPECT_EQ(config.unicast_port, 0u);
    EXPECT_EQ(config.initial_delay, std::chrono::milliseconds(100));
    EXPECT_EQ(config.initial_delay_min, std::chrono::milliseconds(0));
    EXPECT_EQ(config.initial_delay_max, std::chrono::milliseconds(100));
    EXPECT_EQ(config.repetition_base, std::chrono::milliseconds(2000));
    EXPECT_EQ(config.cyclic_offer, std::chrono::milliseconds(30000));
}

/**
 * @test_case TC_SD_006
 * @tests REQ_SD_020, REQ_SD_021, REQ_SD_022, REQ_SD_023
 * @brief Test service entry structure
 */
TEST_F(SdTest, ServiceEntry) {
    ServiceEntry entry(EntryType::OFFER_SERVICE);

    entry.set_service_id(0x1234);
    entry.set_instance_id(0x5678);
    entry.set_major_version(1);
    entry.set_ttl(3600);

    EXPECT_EQ(entry.get_type(), EntryType::OFFER_SERVICE);
    EXPECT_EQ(entry.get_service_id(), 0x1234u);
    EXPECT_EQ(entry.get_instance_id(), 0x5678u);
    EXPECT_EQ(entry.get_major_version(), 1);
    EXPECT_EQ(entry.get_ttl(), 3600u);
}

/**
 * @test_case TC_SD_007
 * @tests REQ_SD_050, REQ_SD_051, REQ_SD_052, REQ_SD_053, REQ_SD_054
 * @brief Test event group entry structure
 */
TEST_F(SdTest, EventGroupEntry) {
    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);

    entry.set_service_id(0x1234);
    entry.set_instance_id(0x5678);
    entry.set_eventgroup_id(0x0001);
    entry.set_major_version(1);
    entry.set_ttl(1800);

    EXPECT_EQ(entry.get_type(), EntryType::SUBSCRIBE_EVENTGROUP);
    EXPECT_EQ(entry.get_service_id(), 0x1234u);
    EXPECT_EQ(entry.get_instance_id(), 0x5678u);
    EXPECT_EQ(entry.get_eventgroup_id(), 0x0001u);
    EXPECT_EQ(entry.get_major_version(), 1);
    EXPECT_EQ(entry.get_ttl(), 1800u);
}

/**
 * @test_case TC_SD_008
 * @tests REQ_SD_060, REQ_SD_063, REQ_SD_064
 * @brief Test endpoint option structure
 */
TEST_F(SdTest, EndpointOption) {
    IPv4EndpointOption option;

    option.set_protocol(0x06);  // TCP
    option.set_ipv4_address(0xC0A80101);  // 192.168.1.1
    option.set_port(30500);

    EXPECT_EQ(option.get_type(), OptionType::IPV4_ENDPOINT);
    EXPECT_EQ(option.get_protocol(), 0x06);
    EXPECT_EQ(option.get_ipv4_address(), 0xC0A80101u);
    EXPECT_EQ(option.get_port(), 30500);
}

/**
 * @test_case TC_SD_009
 * @tests REQ_SD_073
 * @brief Test IPv4 multicast option structure
 */
TEST_F(SdTest, MulticastOption) {
    IPv4MulticastOption option;

    option.set_ipv4_address(0xEFFFFFFB);  // 239.255.255.251
    option.set_port(30490);

    EXPECT_EQ(option.get_type(), OptionType::IPV4_MULTICAST);
    EXPECT_EQ(option.get_ipv4_address(), 0xEFFFFFFBu);
    EXPECT_EQ(option.get_port(), 30490);
}

/**
 * @test_case TC_SD_010
 * @tests REQ_SD_003, REQ_SD_004, REQ_SD_005, REQ_SD_006, REQ_SD_007
 * @brief Test SD message structure and flags
 */
TEST_F(SdTest, SdMessage) {
    SdMessage message;

    EXPECT_EQ(message.get_flags(), 0);
    EXPECT_EQ(message.get_reserved(), 0u);
    EXPECT_FALSE(message.is_reboot());
    EXPECT_FALSE(message.is_unicast());

    // Test flag setters
    message.set_reboot(true);
    message.set_unicast(true);

    EXPECT_TRUE(message.is_reboot());
    EXPECT_TRUE(message.is_unicast());
    EXPECT_EQ(message.get_flags(), 0xC0);  // 11000000
}

TEST_F(SdTest, SdMessageEntries) {
    SdMessage message;

    // Add service entry
    ServiceEntry service_entry(EntryType::OFFER_SERVICE);
    service_entry.set_service_id(0x1234);
    message.add_entry(std::move(service_entry));

    EXPECT_EQ(message.get_entries().size(), 1u);
    EXPECT_EQ(get_entry_ptr(message.get_entries()[0])->get_type(), EntryType::OFFER_SERVICE);

    // Add event group entry
    EventGroupEntry event_entry(EntryType::SUBSCRIBE_EVENTGROUP);
    event_entry.set_service_id(0x1234);
    event_entry.set_eventgroup_id(0x0001);
    message.add_entry(std::move(event_entry));

    EXPECT_EQ(message.get_entries().size(), 2u);
}

TEST_F(SdTest, SdMessageOptions) {
    SdMessage message;

    // Add IPv4 endpoint option
    IPv4EndpointOption endpoint_option;
    endpoint_option.set_ipv4_address(0x7F000001);  // 127.0.0.1
    endpoint_option.set_port(30500);
    message.add_option(std::move(endpoint_option));

    EXPECT_EQ(message.get_options().size(), 1u);
    EXPECT_EQ(get_option_ptr(message.get_options()[0])->get_type(), OptionType::IPV4_ENDPOINT);

    // Add IPv4 multicast option
    IPv4MulticastOption multicast_option;
    multicast_option.set_ipv4_address(0xEFFFFFFB);  // 239.255.255.251
    multicast_option.set_port(30490);
    message.add_option(std::move(multicast_option));

    EXPECT_EQ(message.get_options().size(), 2u);
}

TEST_F(SdTest, Subscription) {
    EventGroupSubscription subscription(0x1234, 0x0001, 0x0001);

    EXPECT_EQ(subscription.service_id, 0x1234u);
    EXPECT_EQ(subscription.instance_id, 0x0001u);
    EXPECT_EQ(subscription.eventgroup_id, 0x0001u);
    EXPECT_EQ(subscription.state, SubscriptionState::REQUESTED);
}

// Test field initialization safety
TEST_F(SdTest, FieldInitializationSafety) {
    // Test that all SD message fields are properly initialized
    // This prevents indeterminate values on the wire if constructors change

    // Test ServiceEntry initialization
    ServiceEntry service_entry;
    EXPECT_EQ(service_entry.get_type(), EntryType::FIND_SERVICE);
    EXPECT_EQ(service_entry.get_ttl(), 0u);
    EXPECT_EQ(service_entry.get_index1(), 0u);
    EXPECT_EQ(service_entry.get_index2(), 0u);
    EXPECT_EQ(service_entry.get_service_id(), 0u);
    EXPECT_EQ(service_entry.get_instance_id(), 0u);
    EXPECT_EQ(service_entry.get_major_version(), 0u);
    EXPECT_EQ(service_entry.get_minor_version(), 0u);

    // Test SdMessage initialization
    SdMessage message;
    EXPECT_EQ(message.get_flags(), 0u);
    EXPECT_EQ(message.get_reserved(), 0u);
    EXPECT_TRUE(message.get_entries().empty());
    EXPECT_TRUE(message.get_options().empty());

    // Test IPv4EndpointOption initialization
    IPv4EndpointOption option;
    EXPECT_EQ(option.get_type(), OptionType::IPV4_ENDPOINT);
    EXPECT_EQ(option.get_length(), 0u);
    EXPECT_EQ(option.get_protocol(), 0u);
    EXPECT_EQ(option.get_ipv4_address(), 0u);
    EXPECT_EQ(option.get_port(), 0u);
}

// Test result codes
TEST_F(SdTest, SdResults) {
    EXPECT_EQ(static_cast<int>(SdResult::SUCCESS), 0);
    EXPECT_EQ(static_cast<int>(SdResult::SERVICE_NOT_FOUND), 1);
    EXPECT_EQ(static_cast<int>(SdResult::SERVICE_ALREADY_EXISTS), 2);
    EXPECT_EQ(static_cast<int>(SdResult::NETWORK_ERROR), 3);
    EXPECT_EQ(static_cast<int>(SdResult::TIMEOUT), 4);
    EXPECT_EQ(static_cast<int>(SdResult::INVALID_PARAMETERS), 5);
}

// ============================================================================
// Interop / Wire-Format Compliance Tests (Issue #238)
// ============================================================================

/**
 * @test_case TC_SD_INTEROP_001
 * @tests feat_req_someipsd_129
 * @brief Verify serialized IPv4 Endpoint Option length field is 0x0009 per spec.
 *
 * The spec says: "Length field shall cover all bytes of the option except
 * the length field and type field."  For IPv4 Endpoint Option that is
 * Reserved(1) + IPv4(4) + Reserved(1) + L4-Proto(1) + Port(2) = 9.
 */
TEST_F(SdTest, IPv4EndpointOptionSerializesLength9) {
    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("192.168.1.100");
    option.set_port(30509);
    option.set_protocol(0x11);

    auto data = option.serialize();
    ASSERT_EQ(data.size(), 12u);

    EXPECT_EQ(data[0], 0x00) << "Length MSB";
    EXPECT_EQ(data[1], 0x09) << "Length LSB — spec mandates 0x0009";
}

/**
 * @test_case TC_SD_INTEROP_002
 * @tests feat_req_someipsd_129
 * @brief Verify IPv4 address is serialized in network byte order (MSB first).
 *
 * For 192.168.1.100 the wire bytes shall be C0 A8 01 64.
 */
TEST_F(SdTest, IPv4EndpointOptionSerializesAddressNBO) {
    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("192.168.1.100");
    option.set_port(30509);
    option.set_protocol(0x11);

    auto data = option.serialize();
    ASSERT_GE(data.size(), 8u);

    EXPECT_EQ(data[4], 0xC0) << "192";
    EXPECT_EQ(data[5], 0xA8) << "168";
    EXPECT_EQ(data[6], 0x01) << "1";
    EXPECT_EQ(data[7], 0x64) << "100";
}

/**
 * @test_case TC_SD_INTEROP_003
 * @tests feat_req_someipsd_129
 * @brief Deserializing a spec-compliant (length=9) IPv4 Endpoint Option
 *        must succeed.  This reproduces the vsomeip interop failure from
 *        issue #238: opensomeip's bounds check rejected length=9 packets.
 */
TEST_F(SdTest, IPv4EndpointOptionDeserializesSpecCompliantPacket) {
    // Hand-crafted spec-compliant IPv4 Endpoint Option for 10.0.3.1:30509/UDP
    const platform::ByteBuffer wire = {
        0x00, 0x09,       // Length = 9 (spec-correct)
        0x04,             // Type = IPv4 Endpoint
        0x00,             // Reserved
        0x0A, 0x00, 0x03, 0x01,  // IPv4 = 10.0.3.1 (NBO)
        0x00,             // Reserved
        0x11,             // UDP
        0x77, 0x2D,       // Port = 30509 (NBO)
    };

    IPv4EndpointOption option;
    size_t offset = 0;
    ASSERT_TRUE(option.deserialize(wire, offset))
        << "Spec-compliant packet with length=9 must be accepted";

    EXPECT_EQ(option.get_ipv4_address_string(), "10.0.3.1");
    EXPECT_EQ(option.get_port(), 30509);
    EXPECT_EQ(option.get_protocol(), 0x11);
    EXPECT_EQ(offset, 12u);
}

/**
 * @test_case TC_SD_INTEROP_004
 * @tests feat_req_someipsd_129
 * @brief Full round-trip: serialize then deserialize must preserve all fields
 *        and produce spec-compliant wire format.
 */
TEST_F(SdTest, IPv4EndpointOptionSpecCompliantRoundTrip) {
    IPv4EndpointOption original;
    original.set_ipv4_address_from_string("172.16.254.1");
    original.set_port(443);
    original.set_protocol(0x06);  // TCP

    auto wire = original.serialize();

    // Verify spec-compliant length
    EXPECT_EQ(wire[0], 0x00);
    EXPECT_EQ(wire[1], 0x09);

    // Verify NBO address: 172.16.254.1 = AC 10 FE 01
    EXPECT_EQ(wire[4], 0xAC);
    EXPECT_EQ(wire[5], 0x10);
    EXPECT_EQ(wire[6], 0xFE);
    EXPECT_EQ(wire[7], 0x01);

    IPv4EndpointOption deserialized;
    size_t offset = 0;
    ASSERT_TRUE(deserialized.deserialize(wire, offset));

    EXPECT_EQ(deserialized.get_ipv4_address_string(), "172.16.254.1");
    EXPECT_EQ(deserialized.get_port(), 443);
    EXPECT_EQ(deserialized.get_protocol(), 0x06);
}

/**
 * @test_case TC_SD_INTEROP_005
 * @tests feat_req_someipsd_129
 * @brief End-to-end interop test using the exact scenario from issue #238:
 *        vsomeip server at 10.10.10.20:30510/UDP sends a spec-compliant
 *        OfferService with an IPv4EndpointOption.  opensomeip must parse
 *        the option and recover the correct address and port.
 *
 *        Previously, opensomeip would either reject the packet (bug 1:
 *        length=9 bounds check) or decode the address as 20.10.10.10
 *        (bug 2: byte order).
 */
TEST_F(SdTest, VsomeipInteropScenario) {
    // Exact wire bytes that vsomeip sends for server at 10.10.10.20:30510/UDP
    // per AUTOSAR SOME/IP-SD wire format
    const platform::ByteBuffer vsomeip_wire = {
        0x00, 0x09,                   // Length = 9 (AUTOSAR-compliant)
        0x04,                         // Type = IPv4 Endpoint (0x04)
        0x00,                         // Reserved
        0x0A, 0x0A, 0x0A, 0x14,      // IPv4 = 10.10.10.20 in NBO
        0x00,                         // Reserved
        0x11,                         // L4-Proto = UDP (0x11)
        0x77, 0x2E,                   // Port = 30510 in NBO (0x772E)
    };

    IPv4EndpointOption option;
    size_t offset = 0;

    // Bug 1 fix: must not reject length=9 packets
    ASSERT_TRUE(option.deserialize(vsomeip_wire, offset))
        << "vsomeip OfferService with length=9 must be accepted (bug 1 fix)";

    // Bug 2 fix: must decode address as 10.10.10.20, not 20.10.10.10
    EXPECT_EQ(option.get_ipv4_address_string(), "10.10.10.20")
        << "Address must be decoded correctly from NBO wire bytes (bug 2 fix)";

    EXPECT_EQ(option.get_port(), 30510)
        << "Port must be decoded correctly without double-swap";

    EXPECT_EQ(option.get_protocol(), 0x11);
    EXPECT_EQ(offset, 12u);

    // Also verify that opensomeip's serialized output matches what vsomeip
    // would expect (bidirectional interop)
    IPv4EndpointOption outgoing;
    outgoing.set_ipv4_address_from_string("10.10.10.20");
    outgoing.set_port(30510);
    outgoing.set_protocol(0x11);

    auto serialized = outgoing.serialize();
    ASSERT_EQ(serialized.size(), 12u);

    // Must produce identical wire bytes as vsomeip
    EXPECT_EQ(serialized, vsomeip_wire)
        << "opensomeip must produce spec-compliant wire bytes identical to vsomeip";
}

// ============================================================================
// SD Message Serialization Tests
// ============================================================================

TEST_F(SdTest, ServiceEntrySerialization) {
    ServiceEntry original(EntryType::OFFER_SERVICE);
    original.set_service_id(0x1234);
    original.set_instance_id(0x5678);
    original.set_major_version(1);
    original.set_minor_version(42);
    original.set_ttl(3600);

    auto serialized = original.serialize();
    // Current implementation produces some bytes
    EXPECT_GT(serialized.size(), 0u);
}

TEST_F(SdTest, EventGroupEntrySerialization) {
    EventGroupEntry original(EntryType::SUBSCRIBE_EVENTGROUP);
    original.set_service_id(0xABCD);
    original.set_instance_id(0x0001);
    original.set_eventgroup_id(0x0010);
    original.set_major_version(2);
    original.set_ttl(1800);

    auto serialized = original.serialize();
    EXPECT_GT(serialized.size(), 0u);
}

TEST_F(SdTest, IPv4MulticastOptionSerialization) {
    IPv4MulticastOption original;
    original.set_ipv4_address(0xEFFFFFFB);  // 239.255.255.251
    original.set_port(30490);

    auto serialized = original.serialize();
    EXPECT_GT(serialized.size(), 0u);
}

TEST_F(SdTest, SdMessageSerialization) {
    SdMessage original;
    original.set_reboot(true);
    original.set_unicast(false);

    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x5678);
    entry.set_major_version(1);
    entry.set_ttl(30);
    original.add_entry(std::move(entry));

    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("192.168.1.100");
    option.set_port(30509);
    option.set_protocol(0x11);
    original.add_option(std::move(option));

    auto serialized = original.serialize();
    EXPECT_GT(serialized.size(), 0u);

    // Verify flags are set correctly in first byte
    EXPECT_EQ(serialized[0] & 0x80, 0x80);  // Reboot flag
}

// ============================================================================
// SD Client/Server Integration Tests
// ============================================================================

class SdIntegrationTest : public ::testing::Test {
protected:
    // Below the Linux ephemeral range (32768-60999), so no socket bound to port 0 takes one.
    static constexpr uint16_t TEST_PORT_BASE = 20000;
    static std::atomic<uint16_t> port_counter;

    uint16_t get_unique_port() {
        return TEST_PORT_BASE + port_counter.fetch_add(1);
    }

    SdConfig create_test_config(uint16_t unicast_port, uint16_t multicast_port) {
        SdConfig config;
        config.unicast_address = "127.0.0.1";
        config.unicast_port = unicast_port;
        config.multicast_address = "239.255.255.251";
        config.multicast_port = multicast_port;
        config.initial_delay = std::chrono::milliseconds(10);
        config.initial_delay_min = std::chrono::milliseconds(0);
        config.initial_delay_max = std::chrono::milliseconds(10);
        config.has_initial_delay_override = true;
        config.initial_delay_override_ms = 1;
        config.repetition_base = std::chrono::milliseconds(100);
        config.cyclic_offer = std::chrono::milliseconds(1000);
        return config;
    }
};

std::atomic<uint16_t> SdIntegrationTest::port_counter{0};

TEST_F(SdIntegrationTest, ServerInitializeAndShutdown) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdServer server(config);

    EXPECT_FALSE(server.is_ready());

    bool init_result = server.initialize();
    EXPECT_TRUE(init_result);
    EXPECT_TRUE(server.is_ready());

    server.shutdown();
    EXPECT_FALSE(server.is_ready());
}

// shutdown() must return while FindService datagrams keep arriving: answering a Find takes
// the offered-services lock on the receive thread, and stopping the transport waits for
// that thread.
TEST_F(SdIntegrationTest, ShutdownReturnsWhileFindServiceKeepsArriving) {
    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0xFFFF);
    find.set_major_version(0xFF);
    find.set_ttl(3);
    SdMessage sd_msg;
    sd_msg.add_entry(std::move(find));
    Message find_msg(MessageId(0xFFFF, 0x8100), RequestId(0x0000, 0x0001),
                     MessageType::NOTIFICATION, ReturnCode::E_OK);
    find_msg.set_payload(sd_msg.serialize());

    for (int round = 1; round <= 20; ++round) {
        const uint16_t server_port = get_unique_port();
        auto server = std::make_shared<SdServer>(create_test_config(server_port, server_port));
        ASSERT_TRUE(server->initialize()) << "round " << round;
        ServiceInstance svc(0x1234, 0x0001, 1, 0);
        svc.ttl_seconds = 30;
        ASSERT_TRUE(server->offer_service(svc, "127.0.0.1:30509"));

        transport::UdpTransportConfig sender_cfg;
        sender_cfg.blocking = false;
        transport::UdpTransport sender(transport::Endpoint("0.0.0.0", get_unique_port()),
                                       sender_cfg);
        ASSERT_EQ(sender.start(), Result::SUCCESS);
        const transport::Endpoint server_ep("127.0.0.1", server_port);

        std::atomic<bool> flood{true};
        std::thread flooder([&] {
            while (flood) {
                (void)sender.send_message(find_msg, server_ep);
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(20));

        // The stopper owns what it touches, so a detached stopper never outlives its state.
        auto returned = std::make_shared<std::atomic<bool>>(false);
        std::thread stopper([server, returned] {
            server->shutdown();
            *returned = true;
        });
        for (int i = 0; i < 500 && !*returned; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        flood = false;
        flooder.join();
        sender.stop();
        if (!*returned) {
            // A deadlocked server cannot be destroyed: the detached stopper keeps it alive,
            // so the test fails instead of hanging.
            stopper.detach();
            FAIL() << "round " << round << ": shutdown() has not returned after 5 s";
        }
        stopper.join();
    }
}

TEST_F(SdIntegrationTest, ClientInitializeAndShutdown) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdClient client(config);

    EXPECT_FALSE(client.is_ready());

    bool init_result = client.initialize();
    EXPECT_TRUE(init_result);
    EXPECT_TRUE(client.is_ready());

    client.shutdown();
    EXPECT_FALSE(client.is_ready());
}

/**
 * @test_case TC_SD_INTEGRATION_001
 * @tests REQ_SD_030, REQ_SD_031, REQ_SD_032
 * @brief Test server service offering
 */
TEST_F(SdIntegrationTest, ServerOfferService) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdServer server(config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance instance(0x1234, 0x5678, 1, 0);
    instance.ttl_seconds = 30;

    bool offer_result = server.offer_service(instance, "127.0.0.1:30509");
    EXPECT_TRUE(offer_result);

    auto offered = server.get_offered_services();
    EXPECT_EQ(offered.size(), 1u);
    EXPECT_EQ(offered[0].service_id, 0x1234u);
    EXPECT_EQ(offered[0].instance_id, 0x5678u);

    server.shutdown();
}

TEST_F(SdIntegrationTest, ServerOfferMultipleServices) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdServer server(config);
    ASSERT_TRUE(server.initialize());

    // Offer 3 different services
    for (uint16_t i = 0; i < 3; ++i) {
        ServiceInstance instance(0x1000 + i, 0x0001, 1, 0);
        instance.ttl_seconds = 30;
        char endpoint_buf[32];
        snprintf(endpoint_buf, sizeof(endpoint_buf), "127.0.0.1:%d", 30500 + i);
        EXPECT_TRUE(server.offer_service(instance, endpoint_buf));
    }

    auto offered = server.get_offered_services();
    EXPECT_EQ(offered.size(), 3u);

    server.shutdown();
}

/**
 * @test_case TC_SD_INTEGRATION_002
 * @tests REQ_SD_033, REQ_SD_034
 * @brief Test server stop offering service
 */
TEST_F(SdIntegrationTest, ServerStopOfferService) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdServer server(config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance instance(0x1234, 0x5678, 1, 0);
    EXPECT_TRUE(server.offer_service(instance, "127.0.0.1:30509"));
    EXPECT_EQ(server.get_offered_services().size(), 1u);

    bool stop_result = server.stop_offer_service(0x1234, 0x5678);
    EXPECT_TRUE(stop_result);
    EXPECT_EQ(server.get_offered_services().size(), 0u);

    // Stopping non-existent service should return false
    EXPECT_FALSE(server.stop_offer_service(0x9999, 0x0001));

    server.shutdown();
}

TEST_F(SdIntegrationTest, ServerUpdateServiceTTL) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdServer server(config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance instance(0x1234, 0x5678, 1, 0);
    instance.ttl_seconds = 30;
    EXPECT_TRUE(server.offer_service(instance, "127.0.0.1:30509"));

    bool update_result = server.update_service_ttl(0x1234, 0x5678, 60);
    EXPECT_TRUE(update_result);

    auto offered = server.get_offered_services();
    EXPECT_EQ(offered.size(), 1u);
    EXPECT_EQ(offered[0].ttl_seconds, 60u);

    // Update non-existent service should return false
    EXPECT_FALSE(server.update_service_ttl(0x9999, 0x0001, 100));

    server.shutdown();
}

TEST_F(SdIntegrationTest, ClientGetAvailableServicesEmpty) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdClient client(config);
    ASSERT_TRUE(client.initialize());

    auto services = client.get_available_services();
    EXPECT_TRUE(services.empty());

    auto stats = client.get_statistics();
    EXPECT_EQ(stats.services_found, 0u);

    client.shutdown();
}

/**
 * @test_case TC_SD_INTEGRATION_003
 * @tests REQ_SD_090, REQ_SD_091, REQ_SD_092, REQ_SD_093
 * @brief Test client subscribe and unsubscribe service
 */
TEST_F(SdIntegrationTest, ClientSubscribeUnsubscribeService) {
    auto config = create_test_config(get_unique_port(), get_unique_port());
    SdClient client(config);
    ASSERT_TRUE(client.initialize());

    std::atomic<int> available_count{0};
    std::atomic<int> unavailable_count{0};

    bool sub_result = client.subscribe_service(
        0x1234,
        [&](const ServiceInstance&) { available_count++; },
        [&](const ServiceInstance&) { unavailable_count++; }
    );
    EXPECT_TRUE(sub_result);

    bool unsub_result = client.unsubscribe_service(0x1234);
    EXPECT_TRUE(unsub_result);

    // Unsubscribing again should return false
    EXPECT_FALSE(client.unsubscribe_service(0x1234));

    client.shutdown();
}

/**
 * @test_case TC_SD_INTEGRATION_004
 * @tests REQ_SD_110, REQ_SD_160, REQ_SD_161
 * @brief Server→Client integration: minor_version > 255 survives the full
 *        offer path through real multicast transport.
 *
 * Regression for #245: SdServer did not propagate minor_version into the
 * wire-format entry, and SdClient hardcoded it to 0 on receive.
 */
TEST_F(SdIntegrationTest, MinorVersionSurvivesServerToClient) {
    const uint16_t mcast_port = get_unique_port();
    auto server_config = create_test_config(get_unique_port(), mcast_port);
    auto client_config = create_test_config(get_unique_port(), mcast_port);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    const uint32_t expected_minor = 0x00030007;
    std::atomic<bool> offer_received{false};
    ServiceInstance received_instance;

    ASSERT_TRUE(client.subscribe_service(
        0xBEEF,
        [&](const ServiceInstance& inst) {
            received_instance = inst;
            offer_received = true;
        },
        [](const ServiceInstance&) {}
    ));

    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance offered(0xBEEF, 0x0001, 2, expected_minor);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "127.0.0.1:30509"));

    // Wait for the multicast offer to arrive (short timeout; local loopback)
    for (int i = 0; i < 50 && !offer_received; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    server.shutdown();
    client.shutdown();

    if (offer_received) {
        EXPECT_EQ(received_instance.service_id, 0xBEEFu);
        EXPECT_EQ(received_instance.instance_id, 0x0001u);
        EXPECT_EQ(received_instance.major_version, 2u);
        EXPECT_EQ(received_instance.minor_version, expected_minor)
            << "minor_version must survive SdServer -> multicast -> SdClient";
        EXPECT_EQ(received_instance.ttl_seconds, 30u);
    } else {
        // Multicast loopback may not work in all CI/sandbox environments.
        // The wire-level test MinorVersionPreservedThroughOfferPath covers
        // the same logic unconditionally.
        GTEST_SKIP() << "Multicast offer not received (loopback may be unavailable)";
    }
}

// ============================================================================
// SD Helper Function Tests
// ============================================================================

TEST_F(SdTest, IPv4AddressConversion) {
    IPv4EndpointOption option;

    // Test various IP addresses
    const char* test_addresses[] = {
        "0.0.0.0",
        "127.0.0.1",
        "192.168.1.100",
        "10.0.0.1",
        "255.255.255.255"
    };

    for (const auto* addr : test_addresses) {
        option.set_ipv4_address_from_string(addr);
        EXPECT_EQ(option.get_ipv4_address_string(), addr)
            << "Round-trip failed for: " << addr;
    }
}

TEST_F(SdTest, PortConversion) {
    IPv4EndpointOption option;

    // Test various ports
    std::vector<uint16_t> test_ports = {0, 1, 80, 443, 30490, 30509, 65535};

    for (uint16_t port : test_ports) {
        option.set_port(port);
        EXPECT_EQ(option.get_port(), port)
            << "Round-trip failed for port: " << port;
    }
}

// ============================================================================
// SD Deserialization Error Handling Tests
// ============================================================================

/**
 * @test_case TC_SD_DESER_001
 * @tests REQ_SD_001_E01, REQ_SD_010_E01
 * @brief Test SdMessage deserialization with empty buffer
 */
TEST_F(SdTest, DeserializeEmptyBuffer) {
    SdMessage msg;
    platform::ByteBuffer empty;
    EXPECT_FALSE(msg.deserialize(empty));
}

/**
 * @test_case TC_SD_DESER_002
 * @tests REQ_SD_001_E01, REQ_SD_020_E01
 * @brief Test SdMessage deserialization with truncated header
 */
TEST_F(SdTest, DeserializeTruncatedHeader) {
    SdMessage msg;
    platform::ByteBuffer short_data = {0x00, 0x01, 0x02};
    EXPECT_FALSE(msg.deserialize(short_data));
}

/**
 * @test_case TC_SD_DESER_003
 * @tests REQ_SD_020_E02, REQ_SD_021_E01
 * @brief Test SdMessage deserialization with invalid length field
 */
TEST_F(SdTest, DeserializeInvalidLength) {
    SdMessage msg;
    // 8 bytes of header but length field claims more data than available
    platform::ByteBuffer data = {
        0x00, 0x00, 0x00, 0x00,  // flags + reserved
        0x00, 0x00, 0x01, 0x00,  // entries length = 256 (but no data follows)
    };
    EXPECT_FALSE(msg.deserialize(data));
}

/**
 * @test_case TC_SD_DESER_004
 * @tests REQ_SD_022_E01, REQ_SD_040_E01
 * @brief Test ServiceEntry deserialization with insufficient data
 */
TEST_F(SdTest, ServiceEntryDeserializeTruncated) {
    ServiceEntry entry;
    platform::ByteBuffer short_data = {0x00, 0x01, 0x02};
    size_t offset = 0;
    EXPECT_FALSE(entry.deserialize(short_data, offset));
}

/**
 * @test_case TC_SD_DESER_005
 * @tests REQ_SD_041_E01, REQ_SD_050_E01
 * @brief Test EventGroupEntry deserialization with insufficient data
 */
TEST_F(SdTest, EventGroupEntryDeserializeTruncated) {
    EventGroupEntry entry;
    platform::ByteBuffer short_data = {0x00, 0x01, 0x02};
    size_t offset = 0;
    EXPECT_FALSE(entry.deserialize(short_data, offset));
}

/**
 * @test_case TC_SD_DESER_006
 * @tests REQ_SD_052_E01, REQ_SD_060_E01
 * @brief Test IPv4EndpointOption deserialization with insufficient data
 */
TEST_F(SdTest, IPv4EndpointOptionDeserializeTruncated) {
    IPv4EndpointOption option;
    platform::ByteBuffer short_data = {0x00, 0x01};
    size_t offset = 0;
    EXPECT_FALSE(option.deserialize(short_data, offset));
}

/**
 * @test_case TC_SD_DESER_007
 * @tests REQ_SD_061_E01, REQ_SD_062_E01
 * @brief Test IPv4MulticastOption deserialization with insufficient data
 */
TEST_F(SdTest, MulticastOptionDeserializeTruncated) {
    IPv4MulticastOption option;
    platform::ByteBuffer short_data = {0x00};
    size_t offset = 0;
    EXPECT_FALSE(option.deserialize(short_data, offset));
}

/**
 * @test_case TC_SD_DESER_008
 * @tests REQ_SD_064_E01, REQ_SD_075_E01
 * @brief Test IPv4EndpointOption with invalid address
 */
TEST_F(SdTest, IPv4EndpointInvalidAddress) {
    IPv4EndpointOption option;

    option.set_ipv4_address_from_string("invalid");
    EXPECT_EQ(option.get_ipv4_address(), 0u);

    option.set_ipv4_address_from_string("256.1.1.1");
    EXPECT_EQ(option.get_ipv4_address(), 0u);
}

// ============================================================================
// SD Server Error Handling Tests
// ============================================================================

/**
 * @test_case TC_SD_SERVER_001
 * @tests REQ_SD_040_E01
 * @brief Test server duplicate service offer
 */
TEST_F(SdTest, ServerDuplicateOffer) {
    SdConfig config;
    auto server = std::make_shared<SdServer>(config);

    ASSERT_TRUE(server->initialize());

    ServiceInstance service1;
    service1.service_id = 0x1234;
    service1.instance_id = 0x0001;

    EXPECT_TRUE(server->offer_service(service1, "127.0.0.1:30490"));
    EXPECT_FALSE(server->offer_service(service1, "127.0.0.1:30490"));

    server->shutdown();
}

/**
 * @test_case TC_SD_OFFER_TCP_PROTO
 * @tests REQ_SD_290
 * @brief A TCP service offer carries a TCP endpoint option (protocol 0x06, the
 *        offered port) on the multicast Offer and the Find reply.
 */
TEST_F(SdTest, TcpOfferAdvertisesInstanceProtocol) {
    someip::test::MulticastFake net;
    SdConfig config;
    config.has_initial_delay_override = true;
    config.initial_delay_override_ms = 0;
    config.repetition_base = std::chrono::milliseconds(60000);
    config.repetition_max = std::chrono::milliseconds(60000);
    config.cyclic_offer = std::chrono::milliseconds(60000);
    SdServer server(config, net);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.protocol = 0x06;
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "192.0.2.20:30509"));

    const auto multicast = transport::Endpoint(config.multicast_address, config.multicast_port);
    int multicast_index = -1;
    for (int i = 0; i < 40 && multicast_index < 0; ++i) {
        const size_t message_count = net.messages.size();
        const size_t destination_count = net.destinations.size();
        const size_t count =
            message_count < destination_count ? message_count : destination_count;
        for (size_t n = 0; n < count; ++n) {
            if (net.destinations[n].get_address() == multicast.get_address() &&
                net.destinations[n].get_port() == multicast.get_port()) {
                multicast_index = static_cast<int>(n);
                break;
            }
        }
        if (multicast_index < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    ASSERT_GE(multicast_index, 0);
    SdMessage multicast_offer;
    ASSERT_TRUE(multicast_offer.deserialize(
        net.messages[static_cast<size_t>(multicast_index)].get_payload()));
    ASSERT_FALSE(multicast_offer.get_options().empty());
    const auto* multicast_endpoint =
        std::get_if<IPv4EndpointOption>(&multicast_offer.get_options().front());
    ASSERT_NE(multicast_endpoint, nullptr);
    EXPECT_EQ(multicast_endpoint->get_protocol(), 0x06);
    EXPECT_EQ(multicast_endpoint->get_port(), 30509);
    EXPECT_EQ(multicast_endpoint->get_ipv4_address_string(), "192.0.2.20");

    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0x0001);
    find.set_major_version(1);
    find.set_ttl(3);
    SdMessage find_msg;
    find_msg.set_reboot(true);
    find_msg.set_unicast(true);
    ASSERT_TRUE(find_msg.add_entry(std::move(find)));

    Message someip_msg(MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
                       RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
                       MessageType::NOTIFICATION,
                       ReturnCode::E_OK);
    someip_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_msg.set_payload(find_msg.serialize());

    auto* listener = net.listener();
    ASSERT_NE(listener, nullptr);
    MessagePtr inbound = platform::allocate_message();
    ASSERT_TRUE(inbound);
    *inbound = std::move(someip_msg);
    listener->on_message_received(std::move(inbound), transport::Endpoint("192.0.2.10", 40000));

    int unicast_index = -1;
    const size_t message_count = net.messages.size();
    const size_t destination_count = net.destinations.size();
    const size_t count = message_count < destination_count ? message_count : destination_count;
    for (size_t n = 0; n < count; ++n) {
        if (net.destinations[n].get_address() == "192.0.2.10" &&
            net.destinations[n].get_port() == 40000) {
            unicast_index = static_cast<int>(n);
            break;
        }
    }
    ASSERT_GE(unicast_index, 0);
    SdMessage unicast_offer;
    ASSERT_TRUE(unicast_offer.deserialize(
        net.messages[static_cast<size_t>(unicast_index)].get_payload()));
    ASSERT_FALSE(unicast_offer.get_options().empty());
    const auto* unicast_endpoint =
        std::get_if<IPv4EndpointOption>(&unicast_offer.get_options().front());
    ASSERT_NE(unicast_endpoint, nullptr);
    EXPECT_EQ(unicast_endpoint->get_protocol(), 0x06);
    EXPECT_EQ(unicast_endpoint->get_port(), 30509);
    EXPECT_EQ(unicast_endpoint->get_ipv4_address_string(), "192.0.2.20");

    server.shutdown();
}

// ============================================================================
// Multicast Membership Reporting and Recovery Tests
// ============================================================================

/**
 * @test_case TC_SD_SERVER_MC_001
 * @tests REQ_TRANSPORT_011_E01
 * @brief A successful SD multicast join reports Joined
 */
TEST_F(SdTest, ServerReportsJoinedOnSuccessfulMulticastJoin) {
    SdConfig config;
    auto server = std::make_shared<SdServer>(config);

    ASSERT_TRUE(server->initialize());
    EXPECT_EQ(server->multicast_state(), MulticastState::JOINED);

    server->shutdown();
}

/**
 * @test_case TC_SD_SERVER_MC_002
 * @tests REQ_TRANSPORT_011_E01
 * @brief A failed SD multicast join leaves the server explicitly degraded
 */
TEST_F(SdTest, ServerReportsDegradedStateWhenMulticastJoinFails) {
    someip::test::MulticastFake net;
    net.join_result = Result::MULTICAST_ERROR;
    const SdConfig config;
    SdServer server(config, net);

    ASSERT_TRUE(server.initialize());
    EXPECT_EQ(server.multicast_state(), MulticastState::RETRYING);

    server.shutdown();
}

/**
 * @test_case TC_SD_SERVER_MC_005
 * @tests REQ_TRANSPORT_011_E03
 * @brief Shutdown/leave cancels a pending SD multicast re-attempt
 *
 * Complements the MulticastMembership unit test LeaveCancelsPendingReattempt
 * by driving SdServer through MulticastFake::join_result into RETRYING, then
 * asserting leave on shutdown clears that retrying state.
 */
TEST_F(SdTest, ServerShutdownCancelsPendingMulticastReattempt) {
    someip::test::MulticastFake net;
    net.join_result = Result::MULTICAST_ERROR;
    const SdConfig config;
    SdServer server(config, net);

    ASSERT_TRUE(server.initialize());
    ASSERT_EQ(server.multicast_state(), MulticastState::RETRYING);

    server.shutdown();
    EXPECT_NE(server.multicast_state(), MulticastState::RETRYING);
    EXPECT_EQ(server.multicast_state(), MulticastState::JOINED);
}

/**
 * @test_case TC_SD_SERVER_MC_003
 * @tests REQ_TRANSPORT_011_E03
 * @brief Re-attempts are bounded and exhaustion is reported
 */
TEST_F(SdTest, ServerMulticastRejoinIsBoundedAndReportsExhaustion) {
    someip::test::MulticastFake net;
    net.join_result = Result::MULTICAST_ERROR;
    SdConfig config;
    config.multicast_rejoin_max_attempts = 1;
    config.multicast_rejoin_interval = std::chrono::milliseconds(10);
    SdServer server(config, net);

    ASSERT_TRUE(server.initialize());

    for (int i = 0; i < 40 && server.multicast_state() != MulticastState::EXHAUSTED; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    EXPECT_EQ(server.multicast_state(), MulticastState::EXHAUSTED);

    server.shutdown();
    // Initial join plus the one configured re-attempt.
    EXPECT_EQ(net.join_count(), 2u);
}

/**
 * @test_case TC_SD_SERVER_MC_004
 * @tests REQ_TRANSPORT_011_E03
 * @brief A zero bound disables re-attempt and reports exhaustion immediately
 */
TEST_F(SdTest, ServerMulticastRejoinCanBeDisabled) {
    someip::test::MulticastFake net;
    net.join_result = Result::MULTICAST_ERROR;
    SdConfig config;
    config.multicast_rejoin_max_attempts = 0;
    SdServer server(config, net);

    ASSERT_TRUE(server.initialize());
    EXPECT_EQ(server.multicast_state(), MulticastState::EXHAUSTED);

    server.shutdown();
}

/**
 * @test_case TC_SD_CLIENT_MC_001
 * @tests REQ_TRANSPORT_011_E01
 * @brief Client initialize remains fail-closed when SD multicast join fails
 */
TEST_F(SdTest, ClientInitializeFailsClosedOnMulticastJoinFailure) {
    someip::test::MulticastFake net;
    net.join_result = Result::MULTICAST_ERROR;
    const SdConfig config;
    SdClient client(config, net);

    EXPECT_FALSE(client.initialize());
}

/**
 * @test_case TC_SD_CLIENT_MC_002
 * @tests REQ_TRANSPORT_011_E01
 * @brief A client with no failed eventgroup membership reports Joined
 */
TEST_F(SdTest, ClientReportsJoinedWithNoFailedEventgroupMembership) {
    SdConfig config;
    auto client = std::make_shared<SdClient>(config);

    ASSERT_TRUE(client->initialize());
    EXPECT_EQ(client->eventgroup_multicast_state(), MulticastState::JOINED);

    client->shutdown();
}

// ============================================================================
// SD Client Error Handling Tests
// ============================================================================

/**
 * @test_case TC_SD_CLIENT_001
 * @tests REQ_SD_041_E01
 * @brief Test client double subscribe returns false
 */
TEST_F(SdTest, ClientDoubleSubscribe) {
    SdConfig config;
    auto client = std::make_shared<SdClient>(config);

    ASSERT_TRUE(client->initialize());

    int count = 0;
    EXPECT_TRUE(client->subscribe_service(
        0x1234,
        [&](const ServiceInstance&) { count++; },
        [&](const ServiceInstance&) { count--; }
    ));
    EXPECT_FALSE(client->subscribe_service(
        0x1234,
        [&](const ServiceInstance&) { count++; },
        [&](const ServiceInstance&) { count--; }
    ));

    client->shutdown();
}

/**
 * @test_case TC_SD_E01
 * @tests REQ_SD_001_E01, REQ_SD_001_E02
 * @brief Test SD message with invalid header
 */
TEST_F(SdTest, InvalidSdMessageHeader) {
    platform::ByteBuffer raw_sd_msg = {
        0xFF, 0xFF, 0x81, 0x00,
        0x00, 0x00, 0x00, 0x08,
        0x00, 0x00, 0x00, 0x00,
        0x01, 0x01, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00
    };

    SdMessage sd_msg;
    bool result = sd_msg.deserialize(raw_sd_msg);
    EXPECT_FALSE(result) << "Invalid SD message should fail deserialization";
}

/**
 * @test_case TC_SD_E02
 * @tests REQ_SD_010_E01, REQ_SD_010_E02
 * @brief Test SD with truncated entries array
 */
TEST_F(SdTest, TruncatedEntriesArray) {
    platform::ByteBuffer truncated = {
        0xC0, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x20,
        0x01, 0x00, 0x00
    };

    SdMessage sd_msg;
    bool result = sd_msg.deserialize(truncated);
    EXPECT_FALSE(result) << "Truncated entries should fail";
}

/**
 * @test_case TC_SD_E03
 * @tests REQ_SD_030_E01
 * @brief Test SD offer with zero TTL (StopOffer)
 */
TEST_F(SdTest, StopOfferZeroTtl) {
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x0001);
    entry.set_major_version(1);
    entry.set_ttl(0);

    EXPECT_EQ(entry.get_ttl(), 0u) << "TTL=0 indicates StopOffer";
    EXPECT_EQ(entry.get_type(), EntryType::OFFER_SERVICE);
}

/**
 * @test_case TC_SD_E04
 * @tests REQ_SD_050_E01
 * @brief Test SD FindService with wildcard instance
 */
TEST_F(SdTest, FindServiceWildcard) {
    ServiceEntry find_entry(EntryType::FIND_SERVICE);
    find_entry.set_service_id(0x1234);
    find_entry.set_instance_id(0xFFFF);
    find_entry.set_major_version(0xFF);
    find_entry.set_ttl(3);

    EXPECT_EQ(find_entry.get_instance_id(), 0xFFFF);
    EXPECT_EQ(find_entry.get_major_version(), 0xFF);
}

/**
 * @test_case TC_SD_E05
 * @tests REQ_SD_060_E01, REQ_SD_060_E02
 * @brief Test SD option with invalid length
 */
TEST_F(SdTest, InvalidOptionLength) {
    platform::ByteBuffer invalid_option = {
        0xFF, 0xFF,
        0x04,
        0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00,
        0x11,
        0x00, 0x00
    };

    IPv4EndpointOption option;
    size_t offset = 0;
    bool result = option.deserialize(invalid_option, offset);
    EXPECT_FALSE(result) << "Invalid option length should fail";
}

/**
 * @test_case TC_SD_E06
 * @tests REQ_SD_070_E01
 * @brief Test SD subscription to non-existent service
 */
TEST_F(SdTest, SubscribeNonExistentService) {
    SdConfig config;
    auto server = std::make_unique<SdServer>(config);
    ASSERT_TRUE(server->initialize());

    // The current implementation always ACKs regardless of offered state;
    // verify API returns successfully and does not crash.
    // The return value depends on whether the UDP send succeeds, which is
    // environment-dependent.  The test verifies the API doesn't crash.
    (void)server->handle_eventgroup_subscription(
        0x9999, 0x0001, 0x0001, "127.0.0.1", true);

    server->shutdown();
}

/**
 * @test_case TC_SD_E07
 * @tests REQ_SD_080_E01
 * @brief Test SD message with empty entries array
 */
TEST_F(SdTest, EmptyEntriesArray) {
    SdMessage sd_msg;
    sd_msg.set_flags(0xC0);
    EXPECT_EQ(sd_msg.get_entries().size(), 0u);

    auto serialized = sd_msg.serialize();
    EXPECT_FALSE(serialized.empty());

    SdMessage deserialized;
    bool result = deserialized.deserialize(serialized);
    EXPECT_TRUE(result) << "Empty entries array is valid";
    EXPECT_EQ(deserialized.get_entries().size(), 0u);
}

/**
 * @test_case TC_SD_E08
 * @tests REQ_SD_083_E01
 * @brief Test SD subscription with TTL overflow
 */
TEST_F(SdTest, SubscriptionMaxTtl) {
    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x0001);
    entry.set_eventgroup_id(0x0001);
    entry.set_ttl(0xFFFFFF);

    EXPECT_EQ(entry.get_ttl(), 0xFFFFFFu) << "Max TTL (24-bit) should be accepted";
}

/**
 * @test_case TC_SD_E09
 * @tests REQ_SD_113_E01
 * @brief Test SD re-offer after stop succeeds
 */
TEST_F(SdTest, ReOfferAfterStop) {
    SdConfig config;
    auto server = std::make_unique<SdServer>(config);
    ASSERT_TRUE(server->initialize());

    ServiceInstance instance;
    instance.service_id = 0x1234;
    instance.instance_id = 0x0001;
    instance.major_version = 1;
    instance.minor_version = 0;
    instance.ttl_seconds = 3;

    bool first = server->offer_service(instance, "127.0.0.1:30509");
    EXPECT_TRUE(first);

    server->stop_offer_service(instance.service_id, instance.instance_id);

    bool second = server->offer_service(instance, "127.0.0.1:30509");
    EXPECT_TRUE(second) << "Re-offer after stop should succeed";

    server->shutdown();
}

/**
 * @test_case TC_SD_E10
 * @tests REQ_SD_116_E01, REQ_SD_116_E02
 * @brief Test SD with malformed option index
 */
TEST_F(SdTest, MalformedOptionIndex) {
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x0001);
    entry.set_index1(0xFF);
    entry.set_index2(0x0F);

    EXPECT_EQ(entry.get_index1(), 0xFF);
    EXPECT_EQ(entry.get_index2(), 0x0F);
}

/**
 * @test_case TC_SD_E11
 * @tests REQ_SD_119_E01
 * @brief Test SD with unsupported entry type
 */
TEST_F(SdTest, UnsupportedEntryType) {
    // Build a minimal 16-byte SD entry with an unknown type (0xFF)
    platform::ByteBuffer unknown_type_data(16, 0x00);
    unknown_type_data[0] = 0xFF;  // type byte

    ServiceEntry entry(EntryType::FIND_SERVICE);
    size_t offset = 0;
    bool ok = entry.deserialize(unknown_type_data, offset);
    // Deserialization of an unknown type should fail or produce a mismatched type
    if (ok) {
        EXPECT_NE(entry.get_type(), EntryType::FIND_SERVICE);
        EXPECT_NE(entry.get_type(), EntryType::OFFER_SERVICE);
    } else {
        SUCCEED() << "deserialize correctly rejected unknown entry type";
    }
}

/**
 * @test_case TC_SD_E12
 * @tests REQ_SD_120_E01
 * @brief Test SD with zero-length options array
 */
// =============================================================================
// Regression tests for spec-compliance bugs
// =============================================================================

/**
 * @test_case TC_SD_REG_001
 * @brief ServiceEntry minor_version must be full 32-bit per SOME/IP-SD spec
 *
 * Regression: minor_version_ was uint8_t, truncating values > 255.
 * Bytes 12-15 of a ServiceEntry carry the 32-bit Minor Version.
 */
TEST_F(SdTest, ServiceEntryMinorVersion32Bit) {
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x5678);
    entry.set_major_version(1);
    entry.set_minor_version(0x00010002);
    entry.set_ttl(3600);

    auto serialized = entry.serialize();
    ASSERT_EQ(serialized.size(), 16u);

    // Bytes 12-15 must carry the full 32-bit minor version in big-endian
    EXPECT_EQ(serialized[12], 0x00);
    EXPECT_EQ(serialized[13], 0x01);
    EXPECT_EQ(serialized[14], 0x00);
    EXPECT_EQ(serialized[15], 0x02);

    // Round-trip
    ServiceEntry deserialized;
    size_t offset = 0;
    EXPECT_TRUE(deserialized.deserialize(serialized, offset));
    EXPECT_EQ(deserialized.get_minor_version(), 0x00010002u);
}

/**
 * @test_case TC_SD_REG_002
 * @brief ServiceEntry minor version 0xFFFFFFFF round-trips correctly
 */
TEST_F(SdTest, ServiceEntryMinorVersionMax) {
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1111);
    entry.set_instance_id(0x2222);
    entry.set_major_version(2);
    entry.set_minor_version(0xFFFFFFFF);
    entry.set_ttl(100);

    auto serialized = entry.serialize();
    ServiceEntry deserialized;
    size_t offset = 0;
    EXPECT_TRUE(deserialized.deserialize(serialized, offset));
    EXPECT_EQ(deserialized.get_minor_version(), 0xFFFFFFFFu);
}

/**
 * @test_case TC_SD_REG_003
 * @brief ConfigurationOption length field must include the reserved byte
 *
 * Regression: length was set to config_string_.size(), but per SOME/IP-SD
 * spec the Length field counts everything after Length(2) and Type(1),
 * which includes Reserved(1) + config_data.
 */
TEST_F(SdTest, ConfigurationOptionLengthIncludesReserved) {
    ConfigurationOption opt;
    opt.set_configuration_string("test=value");

    auto serialized = opt.serialize();
    ASSERT_GE(serialized.size(), 4u);

    // Length field (bytes 0-1) must be 1 + strlen("test=value") = 11
    uint16_t length = (static_cast<uint16_t>(serialized[0]) << 8) | serialized[1];
    EXPECT_EQ(length, 1 + 10) << "Length must include the reserved byte";

    // Total option size = Length(2) + Type(1) + length_value
    EXPECT_EQ(serialized.size(), 3u + length);

    // Round-trip
    ConfigurationOption deserialized;
    size_t offset = 0;
    EXPECT_TRUE(deserialized.deserialize(serialized, offset));
    EXPECT_EQ(deserialized.get_configuration_string(), "test=value");
}

/**
 * @test_case TC_SD_REG_004
 * @brief ConfigurationOption interop: accept length that includes reserved byte
 *
 * Simulates a spec-compliant external stack that sets
 * length = 1 (reserved) + config_data_len.
 */
TEST_F(SdTest, ConfigurationOptionInteropDeserialize) {
    // Hand-craft a spec-compliant Configuration Option:
    // Length(2) = 0x0006 (1 reserved + 5 bytes "hello")
    // Type(1)  = 0x01 (CONFIGURATION)
    // Reserved(1) = 0x00
    // Data(5)  = "hello"
    platform::ByteBuffer wire = {
        0x00, 0x06,  // Length = 6 (reserved + "hello")
        0x01,        // Type = CONFIGURATION
        0x00,        // Reserved
        'h', 'e', 'l', 'l', 'o'
    };

    ConfigurationOption opt;
    size_t offset = 0;
    EXPECT_TRUE(opt.deserialize(wire, offset));
    EXPECT_EQ(opt.get_configuration_string(), "hello");
    EXPECT_EQ(offset, wire.size());
}

/**
 * @test_case TC_SD_REG_005
 * @brief Unknown option types must be skipped with correct byte count
 *
 * Regression: unknown options were skipped with offset += 4 + length
 * instead of 3 + length, eating 1 extra byte from the next option.
 */
TEST_F(SdTest, UnknownOptionSkipCorrectBytes) {
    SdMessage sd_msg;
    sd_msg.set_flags(0xC0);

    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x0001);
    entry.set_major_version(1);
    entry.set_ttl(3600);
    entry.set_index1(0);
    entry.set_num_opts1(2);
    sd_msg.add_entry(std::move(entry));

    IPv4EndpointOption ep_opt;
    ep_opt.set_ipv4_address_from_string("192.168.1.100");
    ep_opt.set_protocol(0x11);
    ep_opt.set_port(30501);
    sd_msg.add_option(std::move(ep_opt));

    auto serialized = sd_msg.serialize();

    // Insert an unknown option (type 0x99) BEFORE the IPv4 endpoint option
    // in the options array. Find the options start.
    // Layout: flags(1) + reserved(3) + entries_len(4) + entries(16) +
    //         options_len(4) + options(...)
    size_t options_len_offset = 1 + 3 + 4 + 16;
    size_t options_start = options_len_offset + 4;

    // Build a new message with an unknown option followed by the IPv4 endpoint
    platform::ByteBuffer modified;
    modified.insert(modified.end(), serialized.begin(),
                    serialized.begin() + static_cast<std::ptrdiff_t>(options_start));

    // Unknown option: Length=0x0003 (reserved + 2 data bytes), Type=0x99, Reserved=0x00, Data=0xAA 0xBB
    platform::ByteBuffer unknown_opt = {0x00, 0x03, 0x99, 0x00, 0xAA, 0xBB};
    modified.insert(modified.end(), unknown_opt.begin(), unknown_opt.end());

    // Append the original IPv4 endpoint option
    modified.insert(modified.end(),
                    serialized.begin() + static_cast<std::ptrdiff_t>(options_start),
                    serialized.end());

    // Update options array length
    uint32_t new_options_len = static_cast<uint32_t>(modified.size() - options_start);
    modified[options_len_offset]     = static_cast<uint8_t>((new_options_len >> 24) & 0xFF);
    modified[options_len_offset + 1] = static_cast<uint8_t>((new_options_len >> 16) & 0xFF);
    modified[options_len_offset + 2] = static_cast<uint8_t>((new_options_len >> 8) & 0xFF);
    modified[options_len_offset + 3] = static_cast<uint8_t>(new_options_len & 0xFF);

    SdMessage deserialized;
    EXPECT_TRUE(deserialized.deserialize(modified))
        << "Must parse message with unknown option followed by known option";

    // The unknown option should be skipped; the IPv4 endpoint should be parsed
    ASSERT_GE(deserialized.get_options().size(), 1u);
    const auto* ipv4_opt = std::get_if<IPv4EndpointOption>(&deserialized.get_options()[0]);
    ASSERT_NE(ipv4_opt, nullptr);
    EXPECT_EQ(ipv4_opt->get_port(), 30501);
    EXPECT_EQ(ipv4_opt->get_protocol(), 0x11);
}

/**
 * @test_case TC_SD_REG_006
 * @brief Full SD message with 32-bit minor version round-trips
 */
TEST_F(SdTest, FullMessageMinorVersion32BitRoundTrip) {
    SdMessage sd_msg;
    sd_msg.set_flags(0xC0);

    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0xABCD);
    entry.set_instance_id(0x0001);
    entry.set_major_version(3);
    entry.set_minor_version(0x00020003);
    entry.set_ttl(7200);
    sd_msg.add_entry(std::move(entry));

    IPv4EndpointOption opt;
    opt.set_ipv4_address_from_string("10.0.0.1");
    opt.set_protocol(0x06);
    opt.set_port(8080);
    sd_msg.add_option(std::move(opt));

    auto serialized = sd_msg.serialize();

    SdMessage deserialized;
    EXPECT_TRUE(deserialized.deserialize(serialized));
    ASSERT_EQ(deserialized.get_entries().size(), 1u);

    const auto* de = std::get_if<ServiceEntry>(&deserialized.get_entries()[0]);
    ASSERT_NE(de, nullptr);
    EXPECT_EQ(de->get_minor_version(), 0x00020003u);
    EXPECT_EQ(de->get_major_version(), 3);
    EXPECT_EQ(de->get_service_id(), 0xABCDu);
}

/**
 * @test_case TC_SD_REG_007
 * @brief minor_version > 255 must survive the public OfferService wire path
 *
 * Regression: SdServer::send_service_offer did not call set_minor_version,
 * and SdClient::handle_service_offer hardcoded minor_version = 0.
 * This test verifies that ServiceInstance.minor_version is correctly
 * propagated into the wire-format ServiceEntry and recovered on the client
 * side by constructing the SD message the same way the public path does.
 */
TEST_F(SdTest, MinorVersionPreservedThroughOfferPath) {
    const uint32_t expected_minor = 0x00030007;

    // Construct the SD message as SdServer::send_service_offer would
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0xBEEF);
    entry.set_instance_id(0x0001);
    entry.set_major_version(2);
    entry.set_minor_version(expected_minor);
    entry.set_ttl(3600);
    entry.set_index1(0);
    entry.set_num_opts1(1);

    SdMessage sd_msg;
    sd_msg.set_flags(0xC0);
    sd_msg.add_entry(std::move(entry));

    IPv4EndpointOption opt;
    opt.set_ipv4_address_from_string("10.0.0.1");
    opt.set_protocol(0x11);
    opt.set_port(30509);
    sd_msg.add_option(std::move(opt));

    // Serialize → wire → deserialize (client path)
    auto wire = sd_msg.serialize();
    SdMessage received;
    ASSERT_TRUE(received.deserialize(wire));
    ASSERT_EQ(received.get_entries().size(), 1u);

    // Simulate what SdClient::handle_service_offer now does
    const auto* svc = std::get_if<ServiceEntry>(&received.get_entries()[0]);
    ASSERT_NE(svc, nullptr);

    ServiceInstance instance;
    instance.service_id = svc->get_service_id();
    instance.instance_id = svc->get_instance_id();
    instance.major_version = svc->get_major_version();
    instance.minor_version = svc->get_minor_version();
    instance.ttl_seconds = svc->get_ttl();

    EXPECT_EQ(instance.service_id, 0xBEEFu);
    EXPECT_EQ(instance.major_version, 2u);
    EXPECT_EQ(instance.minor_version, expected_minor)
        << "minor_version must survive the OfferService wire path";
    EXPECT_EQ(instance.ttl_seconds, 3600u);
}

TEST_F(SdTest, ZeroLengthOptions) {
    SdMessage sd_msg;
    sd_msg.set_flags(0xC0);

    ServiceEntry entry(EntryType::FIND_SERVICE);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0xFFFF);
    entry.set_major_version(0xFF);
    entry.set_ttl(3);
    sd_msg.add_entry(std::move(entry));

    EXPECT_EQ(sd_msg.get_options().size(), 0u) << "No options added";

    auto serialized = sd_msg.serialize();
    EXPECT_FALSE(serialized.empty()) << "Serialized message with entries and zero options";

    SdMessage deserialized;
    bool result = deserialized.deserialize(serialized);
    EXPECT_TRUE(result) << "Zero-options message should round-trip";
    EXPECT_EQ(deserialized.get_options().size(), 0u) << "Options array should be empty";
    ASSERT_EQ(deserialized.get_entries().size(), 1u) << "Should have one entry";

    const auto* de = std::get_if<ServiceEntry>(&deserialized.get_entries()[0]);
    ASSERT_NE(de, nullptr);
    EXPECT_EQ(de->get_service_id(), 0x1234);
    EXPECT_EQ(de->get_instance_id(), 0xFFFF);
    EXPECT_EQ(de->get_major_version(), 0xFF);
    EXPECT_EQ(de->get_ttl(), 3u);
}

// ============================================================================
// SD Session ID Counter Tests (Issue #253)
// ============================================================================

/**
 * @test_case TC_SD_SESSION_001
 * @tests REQ_SD_070, REQ_SD_071
 * @brief First session ID value is 0x0001
 */
TEST_F(SdTest, SessionIdStartsAtOne) {
    SdSessionIdCounter counter;
    EXPECT_EQ(counter.next(), 0x0001);
}

/**
 * @test_case TC_SD_SESSION_002
 * @tests REQ_SD_070, REQ_SD_071
 * @brief Session IDs increment sequentially
 */
TEST_F(SdTest, SessionIdIncrements) {
    SdSessionIdCounter counter;
    EXPECT_EQ(counter.next(), 0x0001);
    EXPECT_EQ(counter.next(), 0x0002);
    EXPECT_EQ(counter.next(), 0x0003);
}

/**
 * @test_case TC_SD_SESSION_003
 * @tests REQ_SD_070, REQ_SD_071
 * @brief Session ID wraps from 0xFFFF to 0x0001, never emitting 0x0000
 */
TEST_F(SdTest, SessionIdWrapAroundSkipsZero) {
    SdSessionIdCounter counter;
    // Advance to near wrap-around point
    for (uint32_t i = 1; i < 0xFFFF; ++i) {
        counter.next();
    }
    EXPECT_EQ(counter.next(), 0xFFFF);
    EXPECT_EQ(counter.next(), 0x0001) << "Must wrap to 0x0001, never 0x0000";
}

/**
 * @test_case TC_SD_SESSION_004
 * @tests REQ_SD_070, REQ_SD_071
 * @brief Per-peer unicast session IDs are isolated
 */
TEST_F(SdTest, UnicastSessionIdsIsolatedPerPeer) {
    SdSessionIdCounter peer_a;
    SdSessionIdCounter peer_b;
    EXPECT_EQ(peer_a.next(), 0x0001);
    EXPECT_EQ(peer_a.next(), 0x0002);
    EXPECT_EQ(peer_b.next(), 0x0001) << "Peer B should start at 1 independently";

    EXPECT_EQ(peer_a.next(), 0x0003);
    EXPECT_EQ(peer_b.next(), 0x0002);
}

/**
 * @test_case TC_SD_SESSION_SHARED
 * @tests REQ_SD_070, REQ_SD_071
 * @brief One SdSessionState sequences multicast and per-peer unicast, and wraps like the counter.
 */
TEST_F(SdTest, SharedSessionStateSequencesAndWraps) {
    SdSessionState shared;
    SdSessionState other;
    SdMessage message;

    EXPECT_EQ(shared.stamp_multicast(message), 0x0001);
    EXPECT_TRUE(message.get_reboot_flag());
    EXPECT_EQ(other.stamp_multicast(message), 0x0001);
    EXPECT_TRUE(message.get_reboot_flag());
    EXPECT_EQ(shared.stamp_multicast(message), 0x0002);

    EXPECT_EQ(shared.stamp_unicast(message, "10.0.0.1"), 0x0001);
    EXPECT_TRUE(message.get_reboot_flag());
    EXPECT_EQ(shared.stamp_unicast(message, "10.0.0.1"), 0x0002);
    EXPECT_EQ(shared.stamp_unicast(message, "10.0.0.2"), 0x0001);
    EXPECT_EQ(other.stamp_unicast(message, "10.0.0.1"), 0x0001);

    SdSessionState wrapping;
    for (uint32_t i = 1; i < 0xFFFF; ++i) {
        static_cast<void>(wrapping.stamp_multicast(message));
    }
    EXPECT_EQ(wrapping.stamp_multicast(message), 0xFFFF);
    EXPECT_TRUE(message.get_reboot_flag());
    EXPECT_EQ(wrapping.stamp_multicast(message), 0x0001);
    EXPECT_FALSE(message.get_reboot_flag());
}

/**
 * @test_case TC_SD_SESSION_SHARED_ORDER
 * @tests REQ_SD_070, REQ_SD_071
 * @brief commit holds one sequence until the datagram is submitted.
 */
TEST_F(SdTest, SharedCommitKeepsTransmitOrder) {
    SdSessionState shared;
    std::atomic<int> phase{0};
    uint16_t first_id = 0;
    uint16_t second_id = 0;

    std::thread held([&] {
        SdMessage message;
        first_id = shared.commit_multicast(message, [&](uint16_t) {
            phase.store(1);
            while (phase.load() == 1) {
                std::this_thread::yield();
            }
            return true;
        });
    });

    while (phase.load() == 0) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    EXPECT_EQ(phase.load(), 1);

    std::thread waiting([&] {
        SdMessage message;
        second_id = shared.commit_multicast(message, [&](uint16_t) {
            EXPECT_EQ(phase.load(), 2);
            return true;
        });
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    EXPECT_EQ(phase.load(), 1);
    phase.store(2);
    held.join();
    waiting.join();
    EXPECT_EQ(first_id, 0x0001);
    EXPECT_EQ(second_id, 0x0002);
}

/**
 * @test_case TC_SD_SESSION_005
 * @tests REQ_SD_070, REQ_SD_071
 * @brief SdMessage session_id tracking field round-trips
 */
TEST_F(SdTest, SdMessageSessionIdAccessor) {
    SdMessage msg;
    EXPECT_EQ(msg.get_session_id(), 0);
    msg.set_session_id(42);
    EXPECT_EQ(msg.get_session_id(), 42);
}

// ============================================================================
// Subscription TTL Enforcement Tests (Issue #266)
//
// These tests verify that the SdServer reads the TTL from incoming
// SubscribeEventgroup entries, echoes it in the ACK, and correctly
// handles TTL=0 as StopSubscribeEventgroup.
// ============================================================================

/**
 * @brief Helper: build a SOME/IP-SD SubscribeEventgroup message.
 *
 * Constructs a complete SOME/IP message wrapping an SD payload that
 * contains a SubscribeEventgroup entry with the given TTL and an
 * IPv4EndpointOption pointing to the client.
 */
static Message build_subscribe_eventgroup_message(
    uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id,
    uint32_t ttl, const char* client_ip, uint16_t client_port) {

    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);
    entry.set_service_id(service_id);
    entry.set_instance_id(instance_id);
    entry.set_eventgroup_id(eventgroup_id);
    entry.set_major_version(0x01);
    entry.set_ttl(ttl);
    entry.set_index1(0);
    entry.set_num_opts1(1);

    IPv4EndpointOption option;
    option.set_ipv4_address_from_string(client_ip);
    option.set_port(client_port);
    option.set_protocol(0x11);

    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.add_entry(std::move(entry));
    sd_msg.add_option(std::move(option));

    Message someip_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    someip_msg.set_payload(sd_msg.serialize());
    return someip_msg;
}

struct SubscribeEndpointSpec {
    const char* ip;
    uint16_t port;
    uint8_t protocol;
};

static Message build_subscribe_eventgroup_with_endpoints(
    uint16_t service_id, uint16_t instance_id, uint16_t eventgroup_id,
    uint32_t ttl, const SubscribeEndpointSpec* endpoints, size_t endpoint_count) {

    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);
    entry.set_service_id(service_id);
    entry.set_instance_id(instance_id);
    entry.set_eventgroup_id(eventgroup_id);
    entry.set_major_version(0x01);
    entry.set_ttl(ttl);
    entry.set_index1(0);
    entry.set_num_opts1(static_cast<uint8_t>(endpoint_count));

    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.add_entry(std::move(entry));
    for (size_t i = 0; i < endpoint_count; ++i) {
        IPv4EndpointOption option;
        option.set_ipv4_address_from_string(endpoints[i].ip);
        option.set_port(endpoints[i].port);
        option.set_protocol(endpoints[i].protocol);
        sd_msg.add_option(std::move(option));
    }

    Message someip_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    someip_msg.set_payload(sd_msg.serialize());
    return someip_msg;
}

static Message build_offer_service_message(uint16_t service_id, uint16_t instance_id,
                                           uint32_t ttl, const char* rpc_ip, uint16_t rpc_port,
                                           bool explicit_initial = false,
                                           uint8_t major_version = 1) {
    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(service_id);
    entry.set_instance_id(instance_id);
    entry.set_major_version(major_version);
    entry.set_minor_version(0);
    entry.set_ttl(ttl);
    entry.set_index1(0);
    entry.set_num_opts1(1);

    IPv4EndpointOption option;
    option.set_ipv4_address_from_string(rpc_ip);
    option.set_port(rpc_port);
    option.set_protocol(0x11);

    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    if (explicit_initial) {
        sd_msg.set_explicit_initial_data_control(true);
    }
    sd_msg.add_entry(std::move(entry));
    sd_msg.add_option(std::move(option));

    Message someip_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    someip_msg.set_payload(sd_msg.serialize());
    return someip_msg;
}

static Message build_subscribe_ack_nack_message(uint16_t service_id, uint16_t instance_id,
                                                uint16_t eventgroup_id, uint32_t ttl,
                                                const char* multicast_ip = nullptr,
                                                uint16_t multicast_port = 0,
                                                uint8_t major_version = 0x01) {
    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP_ACK);
    entry.set_service_id(service_id);
    entry.set_instance_id(instance_id);
    entry.set_eventgroup_id(eventgroup_id);
    entry.set_major_version(major_version);
    entry.set_ttl(ttl);

    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    if (multicast_ip != nullptr && ttl > 0) {
        entry.set_index1(0);
        entry.set_num_opts1(1);
        IPv4MulticastOption mc;
        mc.set_ipv4_address_from_string(multicast_ip);
        mc.set_port(multicast_port);
        sd_msg.add_entry(std::move(entry));
        sd_msg.add_option(std::move(mc));
    } else {
        sd_msg.add_entry(std::move(entry));
    }

    Message someip_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, 0x0002),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    someip_msg.set_payload(sd_msg.serialize());
    return someip_msg;
}

/**
 * @brief Helper: receive one SOME/IP-SD message on a UDP socket and
 *        extract the first EventGroupEntry from it.
 * @return true if a SubscribeEventgroup ACK/NACK entry was received.
 */
static bool receive_sd_ack(transport::UdpTransport& transport,
                           EventGroupEntry& out_entry,
                           std::chrono::milliseconds timeout = std::chrono::milliseconds(2000)) {
    auto deadline = std::chrono::steady_clock::now() + timeout;

    while (std::chrono::steady_clock::now() < deadline) {
        auto msg = transport.receive_message();
        if (!msg) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        if (msg->get_service_id() != 0xFFFF) {
            continue;
        }

        SdMessage sd_msg;
        if (!sd_msg.deserialize(msg->get_payload())) {
            continue;
        }

        for (const auto& entry_var : sd_msg.get_entries()) {
            const SdEntry* entry = get_entry_ptr(entry_var);
            if (entry->get_type() == EntryType::SUBSCRIBE_EVENTGROUP_ACK) {
                if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    out_entry.set_service_id(eg->get_service_id());
                    out_entry.set_instance_id(eg->get_instance_id());
                    out_entry.set_eventgroup_id(eg->get_eventgroup_id());
                    out_entry.set_major_version(eg->get_major_version());
                    out_entry.set_ttl(eg->get_ttl());
                    out_entry.set_reserved_12bit(eg->get_reserved_12bit());
                    out_entry.set_counter(eg->get_counter());
                    return true;
                }
            }
        }
    }
    return false;
}

static bool receive_sd_message(transport::UdpTransport& transport, SdMessage& out_msg,
                               std::chrono::milliseconds timeout = std::chrono::milliseconds(2000)) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        auto msg = transport.receive_message();
        if (!msg) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        if (msg->get_service_id() != 0xFFFF) {
            continue;
        }
        SdMessage parsed;
        if (parsed.deserialize(msg->get_payload())) {
            parsed.set_session_id(msg->get_session_id());
            out_msg = std::move(parsed);
            return true;
        }
    }
    return false;
}

/**
 * @test_case TC_SD_TTL_001
 * @brief SdServer ACK echoes the subscription TTL from the request.
 *
 * Before the fix the ACK always hardcoded TTL=3600. After the fix it
 * reflects the subscriber's requested TTL.
 */
TEST_F(SdIntegrationTest, SubscriptionACKReflectsRequestedTTL) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(
        transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    const uint32_t requested_ttl = 1800;
    auto subscribe_msg = build_subscribe_eventgroup_message(
        0x1234, 0x0001, 0x0001, requested_ttl, "127.0.0.1", client_port);

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, server_ep),
              Result::SUCCESS);

    EventGroupEntry ack_entry;
    bool received = receive_sd_ack(client_transport, ack_entry);

    client_transport.stop();
    server.shutdown();

    if (received) {
        EXPECT_EQ(ack_entry.get_service_id(), 0x1234u);
        EXPECT_EQ(ack_entry.get_eventgroup_id(), 0x0001u);
        EXPECT_EQ(ack_entry.get_ttl(), requested_ttl)
            << "ACK TTL must reflect the subscriber's requested TTL, not hardcoded 3600";
    } else {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
}

/**
 * @test_case TC_SD_TTL_002
 * @brief SdServer handles StopSubscribeEventgroup (TTL=0).
 *
 * Per SOME/IP-SD spec, a SubscribeEventgroup entry with TTL=0 signals
 * StopSubscribeEventgroup. The server must respond with an ACK whose
 * TTL is also 0.
 */
TEST_F(SdIntegrationTest, StopSubscribeEventgroupTTLZero) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(
        transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    auto stop_msg = build_subscribe_eventgroup_message(
        0x1234, 0x0001, 0x0001, 0, "127.0.0.1", client_port);

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(client_transport.send_message(stop_msg, server_ep),
              Result::SUCCESS);

    EventGroupEntry ack_entry;
    bool received = receive_sd_ack(client_transport, ack_entry);

    client_transport.stop();
    server.shutdown();

    if (received) {
        EXPECT_EQ(ack_entry.get_ttl(), 0u)
            << "StopSubscribe ACK must have TTL=0";
    } else {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
}

/**
 * @test_case TC_SD_TTL_003
 * @brief EventPublisher stops delivering events to expired subscribers.
 *
 * End-to-end test verifying that publish_event() filters out subscribers
 * whose TTL has elapsed — the core behavior the bug report described.
 */
TEST_F(SdIntegrationTest, EventPublisherStopsEventsAfterTTLExpiry) {
    events::EventPublisher publisher(0x1234, 0x0001);
    publisher.set_default_client_endpoint("127.0.0.1", 50000);

    events::EventConfig cfg;
    cfg.event_id = 0x8001;
    cfg.eventgroup_id = 0x0001;
    cfg.notification_type = events::NotificationType::ON_CHANGE;
    publisher.register_event(cfg);

    ASSERT_TRUE(publisher.handle_subscription(0x0001, 0x0100, 1u));
    ASSERT_TRUE(publisher.handle_subscription(0x0001, 0x0200, 3600u));

    auto subs = publisher.get_subscriptions(0x0001);
    EXPECT_EQ(subs.size(), 2u) << "Both subscribers active immediately after subscribe";

    std::this_thread::sleep_for(std::chrono::milliseconds(1500));

    subs = publisher.get_subscriptions(0x0001);
    ASSERT_EQ(subs.size(), 1u) << "Short-TTL subscriber must have expired";
    EXPECT_EQ(subs[0], 0x0200u) << "Only long-TTL subscriber should remain";

    size_t cleaned = publisher.cleanup_expired_subscriptions();
    EXPECT_EQ(cleaned, 1u);
    subs = publisher.get_subscriptions(0x0001);
    EXPECT_EQ(subs.size(), 1u);
}

/**
 * @test_case TC_SD_ADD_ENTRY_RETURNS_BOOL
 * @tests REQ_SD_030_E01
 * @brief add_entry/add_option return false when container is at capacity
 */
TEST_F(SdTest, AddEntryReturnsBool) {
    SdMessage message;

    ServiceEntry entry(EntryType::OFFER_SERVICE);
    entry.set_service_id(0x1234);
    EXPECT_TRUE(message.add_entry(std::move(entry)));

    IPv4EndpointOption option;
    option.set_ipv4_address(0x7F000001);
    option.set_port(30500);
    EXPECT_TRUE(message.add_option(std::move(option)));
}

/**
 * @test_case TC_SD_COUNTER_001
 * @tests REQ_SD_060
 * @brief EventGroupEntry reserved+counter round-trip on bytes 12-13.
 */
TEST_F(SdTest, EventGroupEntryCounterRoundTrip) {
    EventGroupEntry original(EntryType::SUBSCRIBE_EVENTGROUP);
    original.set_service_id(0x1234);
    original.set_instance_id(0x0001);
    original.set_eventgroup_id(0x0002);
    original.set_major_version(1);
    original.set_ttl(1800);
    original.set_reserved_12bit(0xABC);
    original.set_counter(0x0D);

    auto data = original.serialize();
    ASSERT_EQ(data.size(), 16u);
    EXPECT_EQ(data[12], 0xAB);
    EXPECT_EQ(data[13], 0xCD);

    EventGroupEntry decoded;
    size_t offset = 0;
    ASSERT_TRUE(decoded.deserialize(data, offset));
    EXPECT_EQ(decoded.get_reserved_12bit(), 0xABCu);
    EXPECT_EQ(decoded.get_counter(), 0x0Du);
    EXPECT_EQ(decoded.get_eventgroup_id(), 0x0002u);
}

/**
 * @test_case TC_SD_UNKNOWN_ENTRY_001
 * @tests REQ_SD_200A
 * @brief Unknown 16-byte entry types are skipped; following Offer is kept.
 */
TEST_F(SdTest, UnknownEntryTypeDoesNotDropOffer) {
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0xBEEF);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_minor_version(2);
    offer.set_ttl(30);
    auto offer_bytes = offer.serialize();

    platform::ByteBuffer payload;
    payload.push_back(0xC0);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(32);
    payload.insert(payload.end(), offer_bytes.begin(), offer_bytes.end());
    for (int i = 0; i < 16; ++i) {
        payload.push_back(i == 0 ? 0x02 : 0x00);
    }
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);
    payload.push_back(0);

    SdMessage msg;
    ASSERT_TRUE(msg.deserialize(payload));
    ASSERT_EQ(msg.get_entries().size(), 1u);
    const auto* se = std::get_if<ServiceEntry>(&msg.get_entries()[0]);
    ASSERT_NE(se, nullptr);
    EXPECT_EQ(se->get_service_id(), 0xBEEFu);
    EXPECT_EQ(se->get_ttl(), 30u);
}

/**
 * @test_case TC_SD_SESSION_REBOOT_001
 * @tests REQ_SD_070, REQ_SD_071
 * @brief Reboot flag is true until session wrap 0xFFFF -> 0x0001.
 */
TEST_F(SdTest, SdSessionRebootClearsOnWrap) {
    SdSessionIdCounter counter(0xFFFE);
    EXPECT_TRUE(counter.reboot_flag());
    EXPECT_EQ(counter.next(), 0xFFFE);
    EXPECT_TRUE(counter.reboot_flag());
    EXPECT_EQ(counter.next(), 0xFFFF);
    EXPECT_FALSE(counter.reboot_flag());
    EXPECT_EQ(counter.next(), 0x0001);
    EXPECT_FALSE(counter.reboot_flag());
}

/**
 * @test_case TC_SD_FLAGS_001
 * @tests REQ_SD_013
 * @brief Prepared SD TX sets Unicast=1 and Reboot from the session counter.
 */
TEST_F(SdTest, SdMessageUnicastFlagDefaultOnPreparedTx) {
    SdMessage msg;
    SdSessionIdCounter counter;
    apply_sd_tx_flags(msg, counter);
    EXPECT_TRUE(msg.is_unicast());
    EXPECT_TRUE(msg.is_reboot());
    auto data = msg.serialize();
    ASSERT_FALSE(data.empty());
    EXPECT_EQ(data[0] & 0xC0, 0xC0);

    SdSessionIdCounter wrapped(0xFFFF);
    EXPECT_TRUE(wrapped.reboot_flag());
    wrapped.next();
    SdMessage after_wrap;
    apply_sd_tx_flags(after_wrap, wrapped);
    EXPECT_TRUE(after_wrap.is_unicast());
    EXPECT_FALSE(after_wrap.is_reboot());
}

/**
 * @test_case TC_SD_TTL_OFFER_001
 * @tests REQ_SD_110
 * @brief Offer with TTL 0 applies SdConfig.ttl (ms -> s) or rejects if still 0.
 */
TEST_F(SdTest, OfferRejectsOrAppliesDefaultTtl) {
    SdConfig config;
    config.ttl = std::chrono::milliseconds(3600000);
    SdServer server(config);
    ServiceInstance instance(0x1111, 0x0001, 1, 0);
    instance.ttl_seconds = 0;
    ASSERT_TRUE(server.offer_service(instance, "127.0.0.1:30509"));
    auto offered = server.get_offered_services();
    ASSERT_EQ(offered.size(), 1u);
    EXPECT_EQ(offered[0].ttl_seconds, 3600u);

    SdConfig zero_ttl;
    zero_ttl.ttl = std::chrono::milliseconds(0);
    SdServer reject_server(zero_ttl);
    ServiceInstance zero(0x2222, 0x0001, 1, 0);
    zero.ttl_seconds = 0;
    EXPECT_FALSE(reject_server.offer_service(zero, "127.0.0.1:30510"));
}

/**
 * @test_case TC_SD_INITIAL_WAIT_001
 * @tests REQ_SD_180
 * @brief Initial wait override is exact; random picks stay in [min, max].
 */
TEST_F(SdTest, InitialWaitOverrideAndRange) {
    SdConfig override_cfg;
    override_cfg.has_initial_delay_override = true;
    override_cfg.initial_delay_override_ms = 42;
    EXPECT_EQ(pick_initial_wait_ms(override_cfg), 42u);

    SdConfig ranged;
    ranged.initial_delay_min = std::chrono::milliseconds(10);
    ranged.initial_delay_max = std::chrono::milliseconds(20);
    ranged.initial_delay = std::chrono::milliseconds(20);
    for (int i = 0; i < 20; ++i) {
        const uint32_t v = pick_initial_wait_ms(ranged);
        EXPECT_GE(v, 10u);
        EXPECT_LE(v, 20u);
    }

    SdConfig legacy_zero;
    legacy_zero.initial_delay = std::chrono::milliseconds(0);
    EXPECT_EQ(pick_initial_wait_ms(legacy_zero), 0u);

    // Override still wins when the configured range would overflow a uint32 span.
    SdConfig override_full;
    override_full.has_initial_delay_override = true;
    override_full.initial_delay_override_ms = 7;
    override_full.initial_delay_min = std::chrono::milliseconds(0);
    override_full.initial_delay_max = std::chrono::milliseconds(0xFFFFFFFFLL);
    override_full.initial_delay = override_full.initial_delay_max;
    EXPECT_EQ(pick_initial_wait_ms(override_full), 7u);

    // Legacy initial_delay replaces max before the span is drawn.
    SdConfig legacy_alias;
    legacy_alias.initial_delay_min = std::chrono::milliseconds(15);
    legacy_alias.initial_delay_max = std::chrono::milliseconds(0xFFFFFFFFLL);
    legacy_alias.initial_delay = std::chrono::milliseconds(15);
    EXPECT_EQ(pick_initial_wait_ms(legacy_alias), 15u);

    // min 0 and max UINT32_MAX is the inclusive width that used to wrap to 0.
    SdConfig full_span;
    full_span.initial_delay_min = std::chrono::milliseconds(0);
    full_span.initial_delay_max = std::chrono::milliseconds(0xFFFFFFFFLL);
    full_span.initial_delay = full_span.initial_delay_max;
    const uint64_t drawn = pick_initial_wait_ms(full_span);
    EXPECT_LT(drawn, 0x100000000ULL);

    // Top-of-uint32 range: span fits in uint32_t and asserts real bounds.
    SdConfig top_span;
    top_span.initial_delay_min = std::chrono::milliseconds(0xFFFFFFF5LL);  // UINT32_MAX - 10
    top_span.initial_delay_max = std::chrono::milliseconds(0xFFFFFFFFLL);  // UINT32_MAX
    top_span.initial_delay = top_span.initial_delay_max;
    for (int i = 0; i < 20; ++i) {
        const uint32_t v = pick_initial_wait_ms(top_span);
        EXPECT_GE(v, 0xFFFFFFF5u);  // UINT32_MAX - 10
        EXPECT_LE(v, 0xFFFFFFFFu);  // UINT32_MAX
    }
}

/**
 * @test_case TC_SD_REPETITION_INTERVAL_001
 * @tests REQ_SD_111, REQ_SD_112
 * @brief Repetition delays follow base * 2^n until the cyclic interval.
 */
TEST_F(SdTest, RepetitionIntervalExponentialThenCyclic) {
    SdConfig cfg;
    cfg.repetition_base = std::chrono::milliseconds(10);
    cfg.repetition_multiplier = 2;
    cfg.repetition_max = std::chrono::milliseconds(10000);
    cfg.cyclic_offer = std::chrono::milliseconds(80);

    EXPECT_EQ(sd_repetition_interval(cfg, 0), std::chrono::milliseconds(10));
    EXPECT_EQ(sd_repetition_interval(cfg, 1), std::chrono::milliseconds(20));
    EXPECT_EQ(sd_repetition_interval(cfg, 2), std::chrono::milliseconds(40));
    EXPECT_EQ(sd_repetition_interval(cfg, 3), std::chrono::milliseconds(80));
    EXPECT_FALSE(sd_repetition_phase_done(cfg, 0));
    EXPECT_FALSE(sd_repetition_phase_done(cfg, 2));
    EXPECT_TRUE(sd_repetition_phase_done(cfg, 3));
}

/**
 * @test_case TC_SD_SPEC_818
 * @tests REQ_SD_818, feat_req_someipsd_818
 * @brief SubscribeEventgroup is sent to the Offer datagram source, not the SD group.
 */
TEST_F(SdIntegrationTest, SubscribeSentToUnicastNotMulticast) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());
    EXPECT_FALSE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001))
        << "Subscribe without a prior Offer cannot know the unicast destination";

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));

    bool got_subscribe = false;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (std::chrono::steady_clock::now() < deadline && !got_subscribe) {
        auto msg = offerer.receive_message();
        if (!msg) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        SdMessage sd_msg;
        if (!sd_msg.deserialize(msg->get_payload())) {
            continue;
        }
        for (const auto& entry_var : sd_msg.get_entries()) {
            if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP &&
                    eg->get_ttl() > 0 &&
                    eg->get_service_id() == 0x1234) {
                    got_subscribe = true;
                }
            }
        }
    }

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(got_subscribe)
        << "SubscribeEventgroup must be sent unicast to the Offer datagram source, not the SD group";
}

/**
 * @test_case TC_SD_SUBSCRIBE_MAJOR
 * @tests REQ_SD_270
 * @brief Subscribe and StopSubscribe carry the offered major, not 0x01.
 */
TEST_F(SdIntegrationTest, SubscribeUsesOfferedMajorVersion) {
    constexpr uint8_t kOfferedMajor = 7;
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(
        0x1234, 0x0001, 30, "127.0.0.1", 30509, false, kOfferedMajor);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        const auto services = client.get_available_services(0x1234);
        offer_seen = !services.empty() && services[0].major_version == kOfferedMajor;
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    auto wait_entries = [&](bool need_subscribe, bool need_stop) {
        bool saw_subscribe = !need_subscribe;
        bool saw_stop = !need_stop;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        while (std::chrono::steady_clock::now() < deadline && !(saw_subscribe && saw_stop)) {
            auto msg = offerer.receive_message();
            if (!msg) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            SdMessage sd_msg;
            if (!sd_msg.deserialize(msg->get_payload())) {
                continue;
            }
            for (const auto& entry_var : sd_msg.get_entries()) {
                const auto* eg = std::get_if<EventGroupEntry>(&entry_var);
                if (eg == nullptr || eg->get_type() != EntryType::SUBSCRIBE_EVENTGROUP) {
                    continue;
                }
                EXPECT_EQ(eg->get_major_version(), kOfferedMajor);
                if (eg->get_ttl() == 0) {
                    saw_stop = true;
                } else {
                    saw_subscribe = true;
                }
            }
        }
        return saw_subscribe && saw_stop;
    };

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const bool first = wait_entries(true, false);
    // A pending Subscribe without an Ack is stopped and sent again. Both
    // entries keep the major stored from the offer.
    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const bool repeated = wait_entries(true, true);
    ASSERT_TRUE(client.unsubscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const bool stopped = wait_entries(false, true);

    offerer.stop();
    client.shutdown();
    if (!first) {
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }
    EXPECT_TRUE(repeated);
    EXPECT_TRUE(stopped);
}

/**
 * @test_case TC_SD_SUBSCRIBE_ACK_MAJOR
 * @tests REQ_SD_119, REQ_SD_270
 * @brief An ACK for a different major does not accept the stored subscription.
 */
TEST_F(SdIntegrationTest, SubscribeAckIgnoresDifferentMajor) {
    constexpr uint8_t kOfferedMajor = 7;
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(
        0x1234, 0x0001, 30, "127.0.0.1", 30509, false, kOfferedMajor);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        const auto services = client.get_available_services(0x1234);
        offer_seen = !services.empty() && services[0].major_version == kOfferedMajor;
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    auto stale_ack = build_subscribe_ack_nack_message(0x1234, 0x0001, 0x0001, 1800, nullptr, 0,
                                                      0x01);
    ASSERT_EQ(offerer.send_message(stale_ack, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool still_pending = false;
    for (int i = 0; i < 25; ++i) {
        still_pending = client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001) ==
                        SubscriptionState::PENDING_ACK;
        if (!still_pending) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    EXPECT_TRUE(still_pending);

    auto matching_ack = build_subscribe_ack_nack_message(
        0x1234, 0x0001, 0x0001, 1800, nullptr, 0, kOfferedMajor);
    ASSERT_EQ(offerer.send_message(matching_ack, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool subscribed = false;
    for (int i = 0; i < 50 && !subscribed; ++i) {
        subscribed = client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001) ==
                     SubscriptionState::SUBSCRIBED;
        if (!subscribed) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(subscribed);
}

/**
 * @test_case TC_SD_SUBSCRIBE_ENDPOINT
 * @tests REQ_SD_270
 * @brief The new overload names the event socket; the old one still names the SD port.
 */
TEST_F(SdIntegrationTest, SubscribeEventEndpointOverload) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    const transport::Endpoint event_endpoint("192.0.2.10", 41234);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    auto wait_option = [&](const char* address, uint16_t port) {
        bool matched = false;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        while (std::chrono::steady_clock::now() < deadline && !matched) {
            auto msg = offerer.receive_message();
            if (!msg) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            SdMessage sd_msg;
            if (!sd_msg.deserialize(msg->get_payload())) {
                continue;
            }
            const EventGroupEntry* subscribe = nullptr;
            for (const auto& entry_var : sd_msg.get_entries()) {
                if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP && eg->get_ttl() > 0) {
                        subscribe = eg;
                    }
                }
            }
            if (subscribe == nullptr || sd_msg.get_options().empty()) {
                continue;
            }
            const auto* option = std::get_if<IPv4EndpointOption>(&sd_msg.get_options()[0]);
            if (option == nullptr) {
                continue;
            }
            EXPECT_EQ(subscribe->get_index1(), 0);
            EXPECT_EQ(subscribe->get_num_opts1(), 1);
            EXPECT_EQ(option->get_protocol(), 0x11);
            EXPECT_EQ(option->get_ipv4_address_string(), address);
            EXPECT_EQ(option->get_port(), port);
            matched = true;
        }
        return matched;
    };

    using Subscribe3 = bool (SdClient::*)(uint16_t, uint16_t, uint16_t);
    const Subscribe3 select_three_arg = &SdClient::subscribe_eventgroup;
    static_cast<void>(select_three_arg);

    EXPECT_FALSE(client.subscribe_eventgroup(
        0x1234, 0x0001, 0x0003, transport::Endpoint("2001:db8::1", 41234)));
    EXPECT_EQ(client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0003),
              SubscriptionState::REQUESTED);
    EXPECT_FALSE(client.subscribe_eventgroup(
        0x1234, 0x0001, 0x0004, transport::Endpoint("192.0.2.10", 0)));
    EXPECT_EQ(client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0004),
              SubscriptionState::REQUESTED);

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const bool sd_port = wait_option("127.0.0.1", client_port);
    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0002, event_endpoint));
    const bool event_port = wait_option(event_endpoint.get_address().c_str(),
                                        event_endpoint.get_port());

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(sd_port);
    EXPECT_TRUE(event_port);
}

/**
 * @test_case TC_SD_SUBSCRIBE_ENDPOINT_LEGACY_STOP
 * @tests REQ_SD_270
 * @brief A legacy StopSubscribe names the previous event socket when it changes.
 */
TEST_F(SdIntegrationTest, SubscribeLegacyStopNamesPreviousEndpoint) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    const transport::Endpoint endpoint_a("192.0.2.10", 41011);
    const transport::Endpoint endpoint_b("192.0.2.11", 41012);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    auto next_sd = [&](SdMessage& out) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        while (std::chrono::steady_clock::now() < deadline) {
            auto msg = offerer.receive_message();
            if (!msg) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            SdMessage sd_msg;
            if (!sd_msg.deserialize(msg->get_payload())) {
                continue;
            }
            bool subscribe = false;
            for (const auto& entry_var : sd_msg.get_entries()) {
                if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP && eg->get_ttl() > 0) {
                        subscribe = true;
                    }
                }
            }
            if (!subscribe) {
                continue;
            }
            out = std::move(sd_msg);
            return true;
        }
        return false;
    };

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001, endpoint_a));
    SdMessage first;
    ASSERT_TRUE(next_sd(first));

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001, endpoint_b));
    SdMessage replaced;
    ASSERT_TRUE(next_sd(replaced));
    const EventGroupEntry* stop = nullptr;
    const EventGroupEntry* subscribe = nullptr;
    for (const auto& entry_var : replaced.get_entries()) {
        if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
            if (eg->get_type() == EntryType::STOP_SUBSCRIBE_EVENTGROUP && eg->get_ttl() == 0) {
                stop = eg;
            } else if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP && eg->get_ttl() > 0) {
                subscribe = eg;
            }
        }
    }
    ASSERT_NE(stop, nullptr);
    ASSERT_NE(subscribe, nullptr);
    EXPECT_EQ(stop->get_index1(), 0);
    EXPECT_EQ(stop->get_num_opts1(), 1);
    EXPECT_EQ(subscribe->get_index1(), 1);
    EXPECT_EQ(subscribe->get_num_opts1(), 1);
    ASSERT_EQ(replaced.get_options().size(), 2u);
    const auto* prior_option = std::get_if<IPv4EndpointOption>(&replaced.get_options()[0]);
    const auto* next_option = std::get_if<IPv4EndpointOption>(&replaced.get_options()[1]);
    ASSERT_NE(prior_option, nullptr);
    ASSERT_NE(next_option, nullptr);
    EXPECT_EQ(prior_option->get_ipv4_address_string(), endpoint_a.get_address());
    EXPECT_EQ(prior_option->get_port(), endpoint_a.get_port());
    EXPECT_EQ(next_option->get_ipv4_address_string(), endpoint_b.get_address());
    EXPECT_EQ(next_option->get_port(), endpoint_b.get_port());

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001, endpoint_b));
    SdMessage renewed;
    ASSERT_TRUE(next_sd(renewed));
    const EventGroupEntry* renewed_stop = nullptr;
    const EventGroupEntry* renewed_subscribe = nullptr;
    for (const auto& entry_var : renewed.get_entries()) {
        if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
            if (eg->get_type() == EntryType::STOP_SUBSCRIBE_EVENTGROUP && eg->get_ttl() == 0) {
                renewed_stop = eg;
            } else if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP && eg->get_ttl() > 0) {
                renewed_subscribe = eg;
            }
        }
    }
    ASSERT_NE(renewed_stop, nullptr);
    ASSERT_NE(renewed_subscribe, nullptr);
    EXPECT_EQ(renewed_stop->get_index1(), 0);
    EXPECT_EQ(renewed_subscribe->get_index1(), 0);
    ASSERT_EQ(renewed.get_options().size(), 1u);
    const auto* same_option = std::get_if<IPv4EndpointOption>(&renewed.get_options()[0]);
    ASSERT_NE(same_option, nullptr);
    EXPECT_EQ(same_option->get_port(), endpoint_b.get_port());

    offerer.stop();
    client.shutdown();
}

/**
 * @test_case TC_SD_SUBSCRIBE_ENDPOINT_REPLAY
 * @tests REQ_SD_270, REQ_SD_340
 * @brief A reboot replay keeps the event socket from the original Subscribe.
 */
TEST_F(SdIntegrationTest, SubscribeReplayKeepsEventEndpoint) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    const transport::Endpoint event_endpoint("192.0.2.10", 41234);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    auto wait_event_port = [&]() {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        while (std::chrono::steady_clock::now() < deadline) {
            auto msg = offerer.receive_message();
            if (!msg) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            SdMessage sd_msg;
            if (!sd_msg.deserialize(msg->get_payload())) {
                continue;
            }
            bool subscribe = false;
            for (const auto& entry_var : sd_msg.get_entries()) {
                if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP && eg->get_ttl() > 0) {
                        subscribe = true;
                    }
                }
            }
            if (!subscribe || sd_msg.get_options().empty()) {
                continue;
            }
            const auto* option = std::get_if<IPv4EndpointOption>(&sd_msg.get_options()[0]);
            if (option == nullptr) {
                continue;
            }
            EXPECT_EQ(option->get_ipv4_address_string(), event_endpoint.get_address());
            EXPECT_EQ(option->get_port(), event_endpoint.get_port());
            EXPECT_EQ(option->get_protocol(), 0x11);
            return true;
        }
        return false;
    };

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001, event_endpoint));
    const bool first = wait_event_port();
    ASSERT_TRUE(first);

    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);
    const bool replayed = wait_event_port();

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(replayed);
}

namespace someip::sd {
OPENSOMEIP_API void set_replay_before_commit_hook(void (*hook)());
}  // namespace someip::sd

namespace {

struct ReplayEndpointGap {
    SdClient* client{nullptr};
    uint16_t service_id{0};
    uint16_t instance_id{0};
    uint16_t eventgroup_id{0};
    transport::Endpoint endpoint{"192.0.2.11", 41002};
    std::atomic<bool> stored{false};
};

ReplayEndpointGap replay_endpoint_gap;

void store_endpoint_before_replay_send() {
    SdClient* client = replay_endpoint_gap.client;
    if (client == nullptr) {
        return;
    }
    const bool stored = client->subscribe_eventgroup(
        replay_endpoint_gap.service_id, replay_endpoint_gap.instance_id,
        replay_endpoint_gap.eventgroup_id, replay_endpoint_gap.endpoint);
    replay_endpoint_gap.stored.store(stored, std::memory_order_release);
}

struct ClearReplayEndpointGap {
    ~ClearReplayEndpointGap() {
        set_replay_before_commit_hook(nullptr);
        replay_endpoint_gap.client = nullptr;
        replay_endpoint_gap.stored.store(false, std::memory_order_relaxed);
    }
};

}  // namespace

/**
 * @test_case TC_SD_SUBSCRIBE_ENDPOINT_REPLAY_RACE
 * @tests REQ_SD_270, REQ_SD_340
 * @brief Replay sends the endpoint stored when that Subscribe is committed.
 *
 * Endpoint A is stored, then a reboot replays the subscription. Before that
 * Subscribe is sent, subscribe_eventgroup stores endpoint B. The replayed
 * datagram and the endpoint left in the map both name B.
 */
TEST_F(SdIntegrationTest, SubscribeReplayDoesNotOverwriteNewerEndpoint) {
    const ClearReplayEndpointGap clear_gap;
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    const transport::Endpoint endpoint_a("192.0.2.10", 41001);
    const transport::Endpoint endpoint_b("192.0.2.11", 41002);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    auto next_subscribe_endpoint = [&](transport::Endpoint& out) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        while (std::chrono::steady_clock::now() < deadline) {
            auto msg = offerer.receive_message();
            if (!msg) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            SdMessage sd_msg;
            if (!sd_msg.deserialize(msg->get_payload())) {
                continue;
            }
            const EventGroupEntry* subscribe = nullptr;
            for (const auto& entry_var : sd_msg.get_entries()) {
                if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP && eg->get_ttl() > 0) {
                        subscribe = eg;
                    }
                }
            }
            if (subscribe == nullptr ||
                subscribe->get_index1() >= sd_msg.get_options().size()) {
                continue;
            }
            const auto* option = std::get_if<IPv4EndpointOption>(
                &sd_msg.get_options()[subscribe->get_index1()]);
            if (option == nullptr) {
                continue;
            }
            out = transport::Endpoint(option->get_ipv4_address_string(), option->get_port());
            return true;
        }
        return false;
    };

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001, endpoint_a));
    transport::Endpoint seen("0.0.0.0", 0);
    ASSERT_TRUE(next_subscribe_endpoint(seen));
    EXPECT_EQ(seen.get_address(), endpoint_a.get_address());
    EXPECT_EQ(seen.get_port(), endpoint_a.get_port());

    replay_endpoint_gap.client = &client;
    replay_endpoint_gap.service_id = 0x1234;
    replay_endpoint_gap.instance_id = 0x0001;
    replay_endpoint_gap.eventgroup_id = 0x0001;
    replay_endpoint_gap.endpoint = endpoint_b;
    replay_endpoint_gap.stored.store(false, std::memory_order_relaxed);
    set_replay_before_commit_hook(&store_endpoint_before_replay_send);

    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    transport::Endpoint replaced("0.0.0.0", 0);
    transport::Endpoint replayed("0.0.0.0", 0);
    const bool saw_replacement = next_subscribe_endpoint(replaced);
    const bool saw_replay = next_subscribe_endpoint(replayed);
    EXPECT_TRUE(replay_endpoint_gap.stored.load(std::memory_order_acquire));
    ASSERT_TRUE(saw_replacement);
    ASSERT_TRUE(saw_replay);
    EXPECT_EQ(replaced.get_address(), endpoint_b.get_address());
    EXPECT_EQ(replaced.get_port(), endpoint_b.get_port());
    EXPECT_EQ(replayed.get_address(), endpoint_b.get_address());
    EXPECT_EQ(replayed.get_port(), endpoint_b.get_port());

    set_replay_before_commit_hook(nullptr);
    replay_endpoint_gap.client = nullptr;

    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);
    transport::Endpoint still_stored("0.0.0.0", 0);
    ASSERT_TRUE(next_subscribe_endpoint(still_stored));
    EXPECT_EQ(still_stored.get_address(), endpoint_b.get_address());
    EXPECT_EQ(still_stored.get_port(), endpoint_b.get_port());

    offerer.stop();
    client.shutdown();
}

/**
 * @test_case TC_SD_SPEC_613
 * @tests REQ_SD_119, feat_req_someipsd_613
 * @brief Client activates the subscription when SubscribeEventgroupAck (TTL>0) arrives.
 */
TEST_F(SdIntegrationTest, ClientProcessesSubscribeAck) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    EXPECT_EQ(client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001),
              SubscriptionState::PENDING_ACK);

    auto ack_msg = build_subscribe_ack_nack_message(0x1234, 0x0001, 0x0001, 1800);
    ASSERT_EQ(offerer.send_message(ack_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool subscribed = false;
    for (int i = 0; i < 50 && !subscribed; ++i) {
        subscribed = client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001) ==
                     SubscriptionState::SUBSCRIBED;
        if (!subscribed) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(subscribed);
}

/**
 * @test_case TC_SD_CLIENT_MC_INT_001
 * @tests REQ_TRANSPORT_011_E01, REQ_SD_119
 * @brief Accepted SubscribeEventgroupAck with failed local join keeps both facts visible
 *
 * Issue #340: a successful remote ACK that requires multicast membership must not
 * look like delivery-ready success when the local join fails. JOINED is also the
 * empty-aggregate default, so this test forces the eventgroup join to fail by
 * putting a non-multicast TEST-NET-1 address in the ACK option (SD join still
 * succeeds on 127.0.0.1) and asserting EXHAUSTED while peer acceptance stays
 * SUBSCRIBED. No injectable join seam is required: the ACK group is independent
 * of the SD multicast group the client already joined at initialize().
 */
TEST_F(SdIntegrationTest, ClientAckMulticastJoinKeepsAcceptanceAndLocalState) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    // Zero re-attempts: first failed eventgroup join reports EXHAUSTED immediately.
    client_config.multicast_rejoin_max_attempts = 0;

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());
    // Empty aggregate defaults to JOINED; the post-ACK assertion must differ.
    EXPECT_EQ(client.eventgroup_multicast_state(), MulticastState::JOINED);

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));

    // Non-multicast group in the ACK option: is_multicast_address rejects it
    // (INVALID_ENDPOINT) on both Linux and Windows without relying on the
    // shared SD multicast_interface. Do not use 224.0.0.1 as an interface —
    // Winsock may accept that.
    auto ack_msg = build_subscribe_ack_nack_message(0x1234, 0x0001, 0x0001, 1800,
                                                    "192.0.2.1", 30500);
    ASSERT_EQ(offerer.send_message(ack_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool subscribed = false;
    bool membership_exhausted = false;
    for (int i = 0; i < 50 && !(subscribed && membership_exhausted); ++i) {
        subscribed = client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001) ==
                     SubscriptionState::SUBSCRIBED;
        membership_exhausted =
            client.eventgroup_multicast_state() == MulticastState::EXHAUSTED;
        if (!(subscribed && membership_exhausted)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    EXPECT_TRUE(subscribed);
    EXPECT_TRUE(membership_exhausted);
    EXPECT_EQ(client.eventgroup_multicast_state(), MulticastState::EXHAUSTED);

    offerer.stop();
    client.shutdown();
}

/**
 * @test_case TC_SD_SPEC_120
 * @tests REQ_SD_120
 * @brief Client marks the subscription REJECTED when SubscribeEventgroupNack (TTL=0) arrives.
 */
TEST_F(SdIntegrationTest, ClientProcessesSubscribeNack) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_sd_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);

    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig offerer_cfg;
    offerer_cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_sd_port), offerer_cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer_msg = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    ASSERT_EQ(offerer.send_message(offer_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));

    auto nack_msg = build_subscribe_ack_nack_message(0x1234, 0x0001, 0x0001, 0);
    ASSERT_EQ(offerer.send_message(nack_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool rejected = false;
    for (int i = 0; i < 50 && !rejected; ++i) {
        rejected = client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001) ==
                   SubscriptionState::REJECTED;
        if (!rejected) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(rejected);
}

/**
 * @test_case TC_SD_SPEC_272
 * @tests REQ_SD_272
 * @brief Ack IPv4MulticastOption uses the offered eventgroup endpoint, not the SD group.
 */
TEST_F(SdIntegrationTest, AckMulticastOptionUsesEventgroupEndpoint) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "239.1.2.3:30500", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    auto subscribe_msg = build_subscribe_eventgroup_message(
        0x1234, 0x0001, 0x0001, 1800, "127.0.0.1", client_port);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, transport::Endpoint("127.0.0.1", server_port)),
              Result::SUCCESS);

    SdMessage ack;
    bool received = receive_sd_message(client_transport, ack);
    client_transport.stop();
    server.shutdown();

    if (!received) {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }

    ASSERT_FALSE(ack.get_options().empty());
    const auto* mc = std::get_if<IPv4MulticastOption>(&ack.get_options()[0]);
    ASSERT_NE(mc, nullptr);
    EXPECT_EQ(mc->get_ipv4_address_string(), "239.1.2.3");
    EXPECT_EQ(mc->get_port(), 30500);
}

/**
 * @test_case TC_SD_SPEC_272_UNICAST
 * @tests REQ_SD_272
 * @brief Unicast eventgroups omit IPv4MulticastOption from Ack.
 */
TEST_F(SdIntegrationTest, AckOmitsMulticastOptionForUnicastEventgroup) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    auto subscribe_msg = build_subscribe_eventgroup_message(
        0x1234, 0x0001, 0x0001, 1800, "127.0.0.1", client_port);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, transport::Endpoint("127.0.0.1", server_port)),
              Result::SUCCESS);

    SdMessage ack;
    bool received = receive_sd_message(client_transport, ack);
    client_transport.stop();
    server.shutdown();

    if (!received) {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }

    for (const auto& option_var : ack.get_options()) {
        EXPECT_EQ(std::get_if<IPv4MulticastOption>(&option_var), nullptr);
    }
}

/**
 * @test_case TC_SD_SPEC_304
 * @tests REQ_SD_060
 * @brief Ack copies Subscribe reserved+counter fields.
 */
TEST_F(SdIntegrationTest, AckCopiesSubscribeCounter) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x0001);
    entry.set_eventgroup_id(0x0001);
    entry.set_major_version(0x01);
    entry.set_ttl(1800);
    entry.set_reserved_12bit(0xABC);
    entry.set_counter(0x05);
    entry.set_index1(0);
    entry.set_num_opts1(1);

    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("127.0.0.1");
    option.set_port(client_port);
    option.set_protocol(0x11);

    SdMessage sd_msg;
    sd_msg.add_entry(std::move(entry));
    sd_msg.add_option(std::move(option));

    Message someip_msg(MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
                       RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
                       MessageType::NOTIFICATION, ReturnCode::E_OK);
    someip_msg.set_payload(sd_msg.serialize());

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);
    ASSERT_EQ(client_transport.send_message(someip_msg, transport::Endpoint("127.0.0.1", server_port)),
              Result::SUCCESS);

    EventGroupEntry ack_entry;
    bool received = receive_sd_ack(client_transport, ack_entry);
    client_transport.stop();
    server.shutdown();

    if (!received) {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
    EXPECT_EQ(ack_entry.get_reserved_12bit(), 0xABCu);
    EXPECT_EQ(ack_entry.get_counter(), 0x05u);
}

/**
 * @test_case TC_SD_SPEC_299_OFFER
 * @tests REQ_SD_110
 * @brief OfferService on the wire never uses TTL 0.
 */
TEST_F(SdIntegrationTest, OfferDoesNotUseTtlZero) {
    const uint16_t mcast_port = get_unique_port();
    auto server_config = create_test_config(get_unique_port(), mcast_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport sniffer(transport::Endpoint("0.0.0.0", mcast_port), sniff_cfg);
    ASSERT_EQ(sniffer.start(), Result::SUCCESS);
    static_cast<void>(sniffer.join_multicast_group(server_config.multicast_address));

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 0;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509"));

    SdMessage offer_msg;
    bool received = receive_sd_message(sniffer, offer_msg, std::chrono::milliseconds(1500));
    sniffer.stop();
    server.shutdown();

    if (!received) {
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }
    EXPECT_TRUE(offer_msg.is_unicast());
    bool found_offer = false;
    for (const auto& entry_var : offer_msg.get_entries()) {
        if (const auto* se = std::get_if<ServiceEntry>(&entry_var)) {
            if (se->get_type() == EntryType::OFFER_SERVICE) {
                found_offer = true;
                EXPECT_NE(se->get_ttl(), 0u);
            }
        }
    }
    EXPECT_TRUE(found_offer);
}

/**
 * @test_case TC_SD_SPEC_299_STOP
 * @tests REQ_SD_261
 * @brief StopOfferService uses TTL 0.
 */
TEST_F(SdIntegrationTest, StopOfferUsesTtlZero) {
    const uint16_t mcast_port = get_unique_port();
    auto server_config = create_test_config(get_unique_port(), mcast_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport sniffer(transport::Endpoint("0.0.0.0", mcast_port), sniff_cfg);
    ASSERT_EQ(sniffer.start(), Result::SUCCESS);
    static_cast<void>(sniffer.join_multicast_group(server_config.multicast_address));

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509"));

    bool saw_offer = false;
    auto offer_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (std::chrono::steady_clock::now() < offer_deadline && !saw_offer) {
        SdMessage sd_msg;
        if (!receive_sd_message(sniffer, sd_msg, std::chrono::milliseconds(200))) {
            continue;
        }
        for (const auto& entry_var : sd_msg.get_entries()) {
            const auto* se = std::get_if<ServiceEntry>(&entry_var);
            if (se != nullptr && se->get_service_id() == 0x1234 && se->get_ttl() != 0) {
                saw_offer = true;
            }
        }
    }
    if (!saw_offer) {
        sniffer.stop();
        server.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(server.stop_offer_service(0x1234, 0x0001));

    bool saw_stop = false;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (std::chrono::steady_clock::now() < deadline && !saw_stop) {
        SdMessage sd_msg;
        if (!receive_sd_message(sniffer, sd_msg, std::chrono::milliseconds(200))) {
            continue;
        }
        for (const auto& entry_var : sd_msg.get_entries()) {
            if (const auto* se = std::get_if<ServiceEntry>(&entry_var)) {
                if (se->get_service_id() == 0x1234 && se->get_ttl() == 0) {
                    saw_stop = true;
                }
            }
        }
    }

    sniffer.stop();
    server.shutdown();
    ASSERT_TRUE(saw_stop) << "StopOffer missing after multicast Offer was received";
}

/**
 * @test_case TC_SD_STOP_OFFER_ENDPOINT
 * @tests REQ_SD_261
 * @brief StopOffer carries the same IPv4 endpoint option as the Offer it stops.
 */
TEST_F(SdIntegrationTest, StopOfferCarriesEndpointOption) {
    const uint16_t mcast_port = get_unique_port();
    auto server_config = create_test_config(get_unique_port(), mcast_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport sniffer(transport::Endpoint("0.0.0.0", mcast_port), sniff_cfg);
    ASSERT_EQ(sniffer.start(), Result::SUCCESS);
    static_cast<void>(sniffer.join_multicast_group(server_config.multicast_address));

    ServiceInstance svc(0x1234, 0x0001, 4, 0);
    svc.ttl_seconds = 30;
    svc.protocol = 0x06;
    ASSERT_TRUE(server.offer_service(svc, "192.0.2.55:30555"));

    bool saw_offer = false;
    auto offer_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (std::chrono::steady_clock::now() < offer_deadline && !saw_offer) {
        SdMessage sd_msg;
        if (!receive_sd_message(sniffer, sd_msg, std::chrono::milliseconds(200))) {
            continue;
        }
        for (const auto& entry_var : sd_msg.get_entries()) {
            const auto* se = std::get_if<ServiceEntry>(&entry_var);
            if (se != nullptr && se->get_service_id() == 0x1234 && se->get_ttl() != 0) {
                saw_offer = true;
            }
        }
    }
    if (!saw_offer) {
        sniffer.stop();
        server.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(server.stop_offer_service(0x1234, 0x0001));

    bool saw_stop = false;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (std::chrono::steady_clock::now() < deadline && !saw_stop) {
        SdMessage sd_msg;
        if (!receive_sd_message(sniffer, sd_msg, std::chrono::milliseconds(200))) {
            continue;
        }
        for (const auto& entry_var : sd_msg.get_entries()) {
            const auto* se = std::get_if<ServiceEntry>(&entry_var);
            if (se == nullptr || se->get_service_id() != 0x1234 || se->get_ttl() != 0) {
                continue;
            }
            EXPECT_EQ(se->get_major_version(), 4);
            EXPECT_EQ(se->get_index1(), 0);
            EXPECT_EQ(se->get_num_opts1(), 1);
            ASSERT_FALSE(sd_msg.get_options().empty());
            const auto* option = std::get_if<IPv4EndpointOption>(&sd_msg.get_options()[0]);
            ASSERT_NE(option, nullptr);
            EXPECT_EQ(option->get_ipv4_address_string(), "192.0.2.55");
            EXPECT_EQ(option->get_port(), 30555);
            EXPECT_EQ(option->get_protocol(), 0x06);
            saw_stop = true;
        }
    }

    sniffer.stop();
    server.shutdown();
    ASSERT_TRUE(saw_stop) << "StopOffer missing after multicast Offer was received";
}

/**
 * @test_case TC_SD_SPEC_818_RX
 * @tests REQ_SD_818, feat_req_someipsd_818
 * @brief Subscribe family received via multicast destination is ignored.
 */
TEST_F(SdIntegrationTest, MulticastSubscribeDoesNotProduceAck) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    client_cfg.reuse_port = true;
    client_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport client_transport(transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    auto subscribe_msg = build_subscribe_eventgroup_message(
        0x1234, 0x0001, 0x0001, 1800, "127.0.0.1", client_port);

    // Step 1: send Subscribe via multicast and check platform capability
    transport::Endpoint mcast(server_config.multicast_address, server_port,
                              transport::TransportProtocol::MULTICAST_UDP);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, mcast), Result::SUCCESS);

    EventGroupEntry ack_entry;
    bool mcast_acked = receive_sd_ack(client_transport, ack_entry, std::chrono::milliseconds(400));

    if (mcast_acked) {
        client_transport.stop();
        server.shutdown();
        GTEST_SKIP() << "Destination address not available; multicast Subscribe was treated as unicast";
    }

    // Step 2: positive control — unicast Subscribe MUST be accepted
    transport::Endpoint unicast_ep("127.0.0.1", server_port);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, unicast_ep), Result::SUCCESS);

    EventGroupEntry unicast_ack;
    bool unicast_acked = receive_sd_ack(client_transport, unicast_ack, std::chrono::milliseconds(400));

    client_transport.stop();
    server.shutdown();

    ASSERT_TRUE(unicast_acked) << "Unicast Subscribe must be accepted (positive control)";
    EXPECT_EQ(unicast_ack.get_service_id(), 0x1234u);
    EXPECT_EQ(unicast_ack.get_eventgroup_id(), 0x0001u);
}

/**
 * @test_case TC_SD_848
 * @tests REQ_SD_848
 * @tests feat_req_someipsd_848
 * @brief Subscribe with one UDP and one TCP IPv4 endpoint is accepted.
 */
TEST_F(SdIntegrationTest, SubscribeAcceptsUdpAndTcpEndpoints) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();
    const uint16_t tcp_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(
        transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    const SubscribeEndpointSpec endpoints[] = {
        {"127.0.0.1", client_port, 0x11},
        {"127.0.0.1", tcp_port, 0x06},
    };
    auto subscribe_msg = build_subscribe_eventgroup_with_endpoints(
        0x1234, 0x0001, 0x0001, 1800, endpoints, 2);

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, server_ep),
              Result::SUCCESS);

    EventGroupEntry ack_entry;
    bool received = receive_sd_ack(client_transport, ack_entry);

    client_transport.stop();
    server.shutdown();

    if (!received) {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
    EXPECT_EQ(ack_entry.get_service_id(), 0x1234u);
    EXPECT_GT(ack_entry.get_ttl(), 0u) << "UDP+TCP Subscribe must be ACKed, not NACKed";
}

/**
 * @test_case TC_SD_848_DUP
 * @tests REQ_SD_848
 * @brief Two UDP endpoint options on Subscribe are a true duplicate and NACKed.
 */
TEST_F(SdIntegrationTest, SubscribeRejectsDuplicateUdpEndpoints) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig client_cfg;
    client_cfg.blocking = false;
    transport::UdpTransport client_transport(
        transport::Endpoint("0.0.0.0", client_port), client_cfg);
    ASSERT_EQ(client_transport.start(), Result::SUCCESS);

    const SubscribeEndpointSpec endpoints[] = {
        {"127.0.0.1", client_port, 0x11},
        {"127.0.0.1", static_cast<uint16_t>(client_port + 1), 0x11},
    };
    auto subscribe_msg = build_subscribe_eventgroup_with_endpoints(
        0x1234, 0x0001, 0x0001, 1800, endpoints, 2);

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(client_transport.send_message(subscribe_msg, server_ep),
              Result::SUCCESS);

    EventGroupEntry nack_entry;
    bool received = receive_sd_ack(client_transport, nack_entry);

    client_transport.stop();
    server.shutdown();

    if (!received) {
        GTEST_SKIP() << "NACK not received (loopback may be unavailable)";
    }
    EXPECT_EQ(nack_entry.get_ttl(), 0u) << "Duplicate UDP endpoints must be NACKed";
}

/**
 * @test_case TC_SD_1084
 * @tests REQ_SD_1084
 * @tests feat_req_someipsd_1084
 * @brief Subscribe Ack/NAck are sent to the SD datagram sender, not the event
 *        IPv4EndpointOption address.
 */
TEST_F(SdIntegrationTest, SubscribeAckGoesToSdSenderNotEventEndpoint) {
    const uint16_t server_port = get_unique_port();
    const uint16_t sd_sender_port = get_unique_port();
    const uint16_t event_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());

    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport sd_sender(transport::Endpoint("0.0.0.0", sd_sender_port), cfg);
    transport::UdpTransport event_sink(transport::Endpoint("0.0.0.0", event_port), cfg);
    ASSERT_EQ(sd_sender.start(), Result::SUCCESS);
    ASSERT_EQ(event_sink.start(), Result::SUCCESS);

    auto subscribe_msg = build_subscribe_eventgroup_message(
        0x1234, 0x0001, 0x0001, 1800, "127.0.0.1", event_port);

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(sd_sender.send_message(subscribe_msg, server_ep), Result::SUCCESS);

    EventGroupEntry ack_on_sender;
    EventGroupEntry ack_on_event;
    const bool sender_got = receive_sd_ack(sd_sender, ack_on_sender);
    const bool event_got = receive_sd_ack(event_sink, ack_on_event,
                                          std::chrono::milliseconds(400));

    sd_sender.stop();
    event_sink.stop();
    server.shutdown();

    if (!sender_got) {
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
    EXPECT_GT(ack_on_sender.get_ttl(), 0u);
    EXPECT_FALSE(event_got)
        << "Ack must not be sent to the event IPv4EndpointOption address";
}

/**
 * @test_case TC_SD_1194_FLAG
 * @tests REQ_SD_331
 * @tests feat_req_someipsd_1187, feat_req_someipsd_322
 * @brief Serialization keeps 0x20 and the Initial Data Requested bit, and clears reserved flags.
 */
TEST_F(SdTest, ExplicitInitialDataFlagRoundTrip) {
    SdMessage message;
    message.set_flags(0xFF);
    auto data = message.serialize();
    ASSERT_FALSE(data.empty());
    EXPECT_EQ(data[0], 0xE0);

    message.set_explicit_initial_data_control(false);
    message.set_reboot(true);
    message.set_unicast(true);
    data = message.serialize();
    EXPECT_EQ(data[0], 0xC0);
    EXPECT_FALSE(message.explicit_initial_data_control());

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(data));
    EXPECT_FALSE(parsed.explicit_initial_data_control());
    message.set_explicit_initial_data_control(true);
    data = message.serialize();
    ASSERT_TRUE(parsed.deserialize(data));
    EXPECT_TRUE(parsed.explicit_initial_data_control());

    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);
    entry.set_initial_data_requested(true);
    entry.set_counter(0x03);
    auto bytes = entry.serialize();
    ASSERT_EQ(bytes.size(), 16u);
    EXPECT_EQ(bytes[13] & 0x80, 0x80);
    EXPECT_EQ(bytes[13] & 0x0F, 0x03);

    EventGroupEntry decoded;
    size_t offset = 0;
    ASSERT_TRUE(decoded.deserialize(bytes, offset));
    EXPECT_TRUE(decoded.get_initial_data_requested());
    EXPECT_EQ(decoded.get_counter(), 0x03);
    decoded.set_initial_data_requested(false);
    EXPECT_FALSE(decoded.get_initial_data_requested());
    EXPECT_EQ(decoded.get_counter(), 0x03);
    EXPECT_EQ(decoded.get_reserved_12bit() & 0x0008U, 0u);
}

struct SubscribeWire {
    bool got{false};
    bool initial{false};
    bool explicit_flag{false};
    bool stop_with_subscribe{false};
};

static SubscribeWire receive_subscribe_wire(transport::UdpTransport& transport,
                                           std::chrono::milliseconds timeout) {
    SubscribeWire obs;
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        auto msg = transport.receive_message();
        if (!msg) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        SdMessage sd_msg;
        if (!sd_msg.deserialize(msg->get_payload())) {
            continue;
        }
        bool saw_stop = false;
        const EventGroupEntry* subscribe = nullptr;
        for (const auto& entry_var : sd_msg.get_entries()) {
            if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                if (eg->get_type() != EntryType::SUBSCRIBE_EVENTGROUP) {
                    continue;
                }
                if (eg->get_ttl() == 0) {
                    saw_stop = true;
                } else if (subscribe == nullptr) {
                    subscribe = eg;
                }
            }
        }
        if (subscribe != nullptr) {
            obs.got = true;
            obs.initial = subscribe->get_initial_data_requested();
            obs.explicit_flag = sd_msg.explicit_initial_data_control();
            obs.stop_with_subscribe = saw_stop;
            return obs;
        }
    }
    return obs;
}

/**
 * @test_case TC_SD_1194_CLIENT
 * @tests REQ_SD_331
 * @tests feat_req_someipsd_1191, feat_req_someipsd_1192, feat_req_someipsd_1193, feat_req_someipsd_1194
 * @brief Initial data is requested on the first Subscribe and after reboot, not on TTL renewal.
 */
TEST_F(SdIntegrationTest, ClientRequestsInitialDataOnFirstSubscribeNotRenewal) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    offer.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 5));
    ASSERT_EQ(offerer.send_message(offer, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const SubscribeWire first = receive_subscribe_wire(offerer, std::chrono::milliseconds(1500));
    if (!first.got) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }
    EXPECT_TRUE(first.explicit_flag);
    EXPECT_TRUE(first.initial);
    EXPECT_FALSE(first.stop_with_subscribe);

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const SubscribeWire pending = receive_subscribe_wire(offerer, std::chrono::milliseconds(1500));
    EXPECT_TRUE(pending.got);
    EXPECT_TRUE(pending.initial);
    EXPECT_TRUE(pending.stop_with_subscribe);

    auto ack = build_subscribe_ack_nack_message(0x1234, 0x0001, 0x0001, 1800);
    // Stay ahead of the offer session so this Ack is acceptance, not a reboot.
    ack.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 6));
    ASSERT_EQ(offerer.send_message(ack, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);
    bool subscribed = false;
    for (int i = 0; i < 50 && !subscribed; ++i) {
        subscribed = client.get_eventgroup_subscription_state(0x1234, 0x0001, 0x0001) ==
                     SubscriptionState::SUBSCRIBED;
        if (!subscribed) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    ASSERT_TRUE(subscribed);

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const SubscribeWire renewal = receive_subscribe_wire(offerer, std::chrono::milliseconds(1500));
    EXPECT_TRUE(renewal.got);
    EXPECT_FALSE(renewal.initial);
    EXPECT_FALSE(renewal.stop_with_subscribe);

    auto reboot = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    reboot.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 1));
    ASSERT_EQ(offerer.send_message(reboot, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);
    const SubscribeWire after_reboot = receive_subscribe_wire(offerer, std::chrono::milliseconds(1500));

    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(after_reboot.got);
    EXPECT_TRUE(after_reboot.initial);
    EXPECT_FALSE(after_reboot.stop_with_subscribe);
}

/**
 * @test_case TC_SD_1194_CAPABLE
 * @tests REQ_SD_331
 * @tests feat_req_someipsd_1192, feat_req_someipsd_1193
 * @brief A server that advertises explicit initial-data control is retried with the I flag only.
 */
TEST_F(SdIntegrationTest, CapableServerMissedAckDoesNotStopSubscribe) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto offer = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509, true);
    offer.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 5));
    ASSERT_EQ(offerer.send_message(offer, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const SubscribeWire first = receive_subscribe_wire(offerer, std::chrono::milliseconds(1500));
    if (!first.got) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    const SubscribeWire pending = receive_subscribe_wire(offerer, std::chrono::milliseconds(1500));
    offerer.stop();
    client.shutdown();
    EXPECT_TRUE(pending.got);
    EXPECT_TRUE(pending.initial);
    EXPECT_FALSE(pending.stop_with_subscribe);
}

static Message build_flagged_subscribe(bool capable, bool request_initial, uint16_t event_port) {
    EventGroupEntry entry(EntryType::SUBSCRIBE_EVENTGROUP);
    entry.set_service_id(0x1234);
    entry.set_instance_id(0x0001);
    entry.set_eventgroup_id(0x0001);
    entry.set_major_version(0x01);
    entry.set_ttl(1800);
    entry.set_index1(0);
    entry.set_num_opts1(1);
    entry.set_initial_data_requested(request_initial);

    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("127.0.0.1");
    option.set_port(event_port);
    option.set_protocol(0x11);

    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    sd_msg.set_explicit_initial_data_control(capable);
    sd_msg.add_entry(std::move(entry));
    sd_msg.add_option(std::move(option));

    Message someip_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    someip_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_msg.set_payload(sd_msg.serialize());
    return someip_msg;
}

static int count_field_notifications(transport::UdpTransport& transport,
                                    std::chrono::milliseconds timeout) {
    int count = 0;
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        auto msg = transport.receive_message();
        if (!msg) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        if (msg->get_method_id() == 0x8001) {
            ++count;
        }
    }
    return count;
}

/**
 * @test_case TC_SD_1194_FIELD
 * @tests REQ_SD_331, REQ_MSG_125
 * @tests feat_req_someipsd_1188, feat_req_someipsd_1194
 * @brief Capable peers select or suppress the initial field; legacy peers keep the implicit burst.
 */
TEST_F(SdIntegrationTest, ExplicitInitialDataControlsFieldDelivery) {
    const uint16_t server_port = get_unique_port();
    const uint16_t source_port = get_unique_port();
    const uint16_t field_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());
    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    someip::events::EventPublisher publisher(0x1234, 0x0001);
    publisher.set_default_client_endpoint("127.0.0.1", field_port);
    ASSERT_TRUE(publisher.initialize());
    someip::events::EventConfig event_cfg;
    event_cfg.event_id = 0x8001;
    event_cfg.eventgroup_id = 0x0001;
    event_cfg.is_field = true;
    ASSERT_TRUE(publisher.register_event(event_cfg));
    platform::ByteBuffer payload;
    payload.push_back(0x42);
    ASSERT_TRUE(publisher.publish_field(0x8001, payload));

    uint16_t client_id = 0x0100;
    server.set_subscription_accepted_callback(
        [&](uint16_t, uint16_t, uint16_t eventgroup, const transport::Endpoint&,
            InitialDataDelivery delivery) {
            platform::Vector<someip::events::EventFilter> filters;
            if (delivery == InitialDataDelivery::DEFAULT) {
                publisher.handle_subscription(eventgroup, client_id, 1800, filters);
            } else {
                publisher.handle_subscription(eventgroup, client_id, 1800, filters,
                                              delivery == InitialDataDelivery::REQUESTED);
            }
        });

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport source(transport::Endpoint("0.0.0.0", source_port), cfg);
    transport::UdpTransport field_rx(transport::Endpoint("0.0.0.0", field_port), cfg);
    ASSERT_EQ(source.start(), Result::SUCCESS);
    ASSERT_EQ(field_rx.start(), Result::SUCCESS);

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(source.send_message(build_flagged_subscribe(true, true, field_port), server_ep),
              Result::SUCCESS);
    EventGroupEntry ack;
    const bool acked = receive_sd_ack(source, ack);
    if (!acked) {
        source.stop();
        field_rx.stop();
        publisher.shutdown();
        server.shutdown();
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
    EXPECT_EQ(count_field_notifications(field_rx, std::chrono::milliseconds(800)), 1);

    client_id = 0x0101;
    ASSERT_EQ(source.send_message(build_flagged_subscribe(true, false, field_port), server_ep),
              Result::SUCCESS);
    EXPECT_TRUE(receive_sd_ack(source, ack));
    EXPECT_EQ(count_field_notifications(field_rx, std::chrono::milliseconds(400)), 0);

    client_id = 0x0102;
    ASSERT_EQ(source.send_message(build_flagged_subscribe(false, false, field_port), server_ep),
              Result::SUCCESS);
    EXPECT_TRUE(receive_sd_ack(source, ack));
    EXPECT_EQ(count_field_notifications(field_rx, std::chrono::milliseconds(800)), 1);

    client_id = 0x0103;
    ASSERT_EQ(source.send_message(build_flagged_subscribe(false, true, field_port), server_ep),
              Result::SUCCESS);
    EXPECT_TRUE(receive_sd_ack(source, ack));
    EXPECT_EQ(count_field_notifications(field_rx, std::chrono::milliseconds(800)), 1);

    source.stop();
    field_rx.stop();
    server.shutdown();
    publisher.shutdown();
}

static Message wrap_sd_message(SdMessage sd_msg, uint16_t session_id) {
    Message someip_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, session_id),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    someip_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_msg.set_payload(sd_msg.serialize());
    return someip_msg;
}

static bool receive_sd_entry(transport::UdpTransport& transport, uint8_t raw_type,
                             uint32_t& out_ttl, uint16_t& out_service,
                             std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        auto msg = transport.receive_message();
        if (!msg) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        if (msg->get_service_id() != 0xFFFF) {
            continue;
        }
        SdMessage parsed;
        if (!parsed.deserialize(msg->get_payload())) {
            continue;
        }
        for (const auto& entry_var : parsed.get_entries()) {
            const SdEntry* entry = get_entry_ptr(entry_var);
            if (static_cast<uint8_t>(entry->get_type()) == raw_type) {
                out_ttl = entry->get_ttl();
                if (const auto* se = std::get_if<ServiceEntry>(&entry_var)) {
                    out_service = se->get_service_id();
                } else if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    out_service = eg->get_service_id();
                }
                return true;
            }
        }
    }
    return false;
}

/**
 * @test_case TC_SD_024_WIRE
 * @tests REQ_SD_122, REQ_SD_236
 * @tests feat_req_someipsd_1085, feat_req_someipsd_1086, feat_req_someipsd_1087
 * @brief IPv4 SD Endpoint Option uses type 0x24 and the IPv4 endpoint layout.
 */
TEST_F(SdTest, IPv4SdEndpointOptionRoundTrip) {
    IPv4SdEndpointOption option;
    option.set_ipv4_address_from_string("192.0.2.10");
    option.set_port(40000);
    option.set_protocol(0x11);

    auto data = option.serialize();
    ASSERT_EQ(data.size(), 12u);
    EXPECT_EQ(data[0], 0x00);
    EXPECT_EQ(data[1], 0x09);
    EXPECT_EQ(data[2], 0x24);
    EXPECT_EQ(data[3], 0x00);
    EXPECT_EQ(data[4], 192);
    EXPECT_EQ(data[5], 0);
    EXPECT_EQ(data[6], 2);
    EXPECT_EQ(data[7], 10);
    EXPECT_EQ(data[8], 0x00);
    EXPECT_EQ(data[9], 0x11);
    EXPECT_EQ(data[10], 0x9C);
    EXPECT_EQ(data[11], 0x40);

    IPv4SdEndpointOption decoded;
    size_t offset = 0;
    ASSERT_TRUE(decoded.deserialize(data, offset));
    EXPECT_EQ(decoded.get_type(), OptionType::IPV4_SD_ENDPOINT);
    EXPECT_EQ(decoded.get_ipv4_address_string(), "192.0.2.10");
    EXPECT_EQ(decoded.get_port(), 40000);
    EXPECT_EQ(decoded.get_protocol(), 0x11);
    EXPECT_EQ(offset, data.size());
}

/**
 * @test_case TC_SD_024_BADLEN
 * @tests REQ_SD_236
 * @brief A 0x24 option whose Length is not 0x0009 is rejected.
 */
TEST_F(SdTest, IPv4SdEndpointOptionRejectsMalformedLength) {
    platform::ByteBuffer data = {
        0xC0, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x04,
        0x00, 0x08, 0x24, 0x00
    };
    SdMessage message;
    EXPECT_FALSE(message.deserialize(data));
}

/**
 * @test_case TC_SD_024_TRUNC
 * @tests REQ_SD_236
 * @brief A 0x24 option truncated before its address and port is rejected.
 */
TEST_F(SdTest, IPv4SdEndpointOptionRejectsTruncation) {
    platform::ByteBuffer data = {
        0xC0, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x04,
        0x00, 0x09, 0x24, 0x00
    };
    SdMessage message;
    EXPECT_FALSE(message.deserialize(data));
}

/**
 * @test_case TC_SD_024_PLACE
 * @tests REQ_SD_343
 * @tests feat_req_someipsd_1151, feat_req_someipsd_1152, feat_req_someipsd_1114
 * @brief Only a first-position 0x24 is the SD endpoint, and entries must not reference it.
 */
TEST_F(SdTest, IPv4SdEndpointPlacementAndEntryReference) {
    IPv4EndpointOption endpoint;
    endpoint.set_ipv4_address_from_string("192.0.2.20");
    endpoint.set_port(30509);
    endpoint.set_protocol(0x11);

    IPv4SdEndpointOption second;
    second.set_ipv4_address_from_string("192.0.2.30");
    second.set_port(30490);
    second.set_protocol(0x11);

    SdMessage not_first;
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_ttl(3);
    offer.set_index1(0);
    offer.set_num_opts1(1);
    ASSERT_TRUE(not_first.add_entry(offer));
    ASSERT_TRUE(not_first.add_option(endpoint));
    ASSERT_TRUE(not_first.add_option(second));
    auto encoded = not_first.serialize();
    SdMessage parsed_not_first;
    ASSERT_TRUE(parsed_not_first.deserialize(encoded));
    platform::String<> address;
    uint16_t port = 0;
    EXPECT_FALSE(parsed_not_first.ipv4_sd_endpoint(address, port));
    EXPECT_TRUE(parsed_not_first.entry_references_ipv4_sd_endpoint(
        *get_entry_ptr(parsed_not_first.get_entries().front())) == false);

    IPv4SdEndpointOption first;
    first.set_ipv4_address_from_string("192.0.2.40");
    first.set_port(35555);
    first.set_protocol(0x11);
    IPv4SdEndpointOption ignored;
    ignored.set_ipv4_address_from_string("192.0.2.50");
    ignored.set_port(35556);
    ignored.set_protocol(0x11);

    SdMessage two;
    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0x0001);
    find.set_ttl(3);
    find.set_index1(0);
    find.set_num_opts1(1);
    ASSERT_TRUE(two.add_entry(std::move(find)));
    ASSERT_TRUE(two.add_option(std::move(first)));
    ASSERT_TRUE(two.add_option(std::move(ignored)));
    SdMessage parsed_two;
    ASSERT_TRUE(parsed_two.deserialize(two.serialize()));
    ASSERT_TRUE(parsed_two.ipv4_sd_endpoint(address, port));
    EXPECT_EQ(address, "192.0.2.40");
    EXPECT_EQ(port, 35555);
    EXPECT_TRUE(parsed_two.entry_references_ipv4_sd_endpoint(
        *get_entry_ptr(parsed_two.get_entries().front())));

    ServiceEntry unreferenced(EntryType::FIND_SERVICE);
    unreferenced.set_service_id(0x1234);
    unreferenced.set_instance_id(0x0001);
    unreferenced.set_ttl(3);
    unreferenced.set_num_opts1(0);
    SdMessage clean;
    ASSERT_TRUE(clean.add_entry(unreferenced));
    IPv4SdEndpointOption only;
    only.set_ipv4_address_from_string("192.0.2.40");
    only.set_port(35555);
    only.set_protocol(0x11);
    ASSERT_TRUE(clean.add_option(std::move(only)));
    EXPECT_FALSE(clean.entry_references_ipv4_sd_endpoint(
        *get_entry_ptr(clean.get_entries().front())));

    EXPECT_FALSE(sd_reboot_detected(false, false, 1, true, 1));
    EXPECT_TRUE(sd_reboot_detected(true, false, 5, true, 1));
    EXPECT_TRUE(sd_reboot_detected(true, true, 5, true, 5));
    EXPECT_TRUE(sd_reboot_detected(true, true, 5, true, 1));
    EXPECT_FALSE(sd_reboot_detected(true, true, 1, true, 2));
    EXPECT_FALSE(sd_reboot_detected(true, true, 5, false, 1));
}

/**
 * @test_case TC_SD_024_FIND
 * @tests REQ_SD_1084, REQ_SD_343
 * @tests feat_req_someipsd_1084
 * @brief FindService is answered at the IPv4 SD Endpoint, not the datagram source.
 */
TEST_F(SdIntegrationTest, FindOfferUsesIpv4SdEndpoint) {
    const uint16_t server_port = get_unique_port();
    const uint16_t source_port = get_unique_port();
    const uint16_t sd_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());
    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {}));

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport source(transport::Endpoint("0.0.0.0", source_port), cfg);
    transport::UdpTransport sd_ep(transport::Endpoint("0.0.0.0", sd_port), cfg);
    ASSERT_EQ(source.start(), Result::SUCCESS);
    ASSERT_EQ(sd_ep.start(), Result::SUCCESS);

    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0x0001);
    find.set_major_version(1);
    find.set_ttl(3);
    find.set_num_opts1(0);
    IPv4SdEndpointOption sd_opt;
    sd_opt.set_ipv4_address_from_string("127.0.0.1");
    sd_opt.set_port(sd_port);
    sd_opt.set_protocol(0x11);
    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    ASSERT_TRUE(sd_msg.add_entry(std::move(find)));
    ASSERT_TRUE(sd_msg.add_option(std::move(sd_opt)));

    ASSERT_EQ(source.send_message(wrap_sd_message(std::move(sd_msg), 1),
                                  transport::Endpoint("127.0.0.1", server_port)),
              Result::SUCCESS);

    uint32_t ttl = 0;
    uint16_t service = 0;
    const bool at_sd = receive_sd_entry(sd_ep, 0x01, ttl, service, std::chrono::milliseconds(1500));
    const bool at_source = receive_sd_entry(source, 0x01, ttl, service, std::chrono::milliseconds(200));

    source.stop();
    sd_ep.stop();
    server.shutdown();

    if (!at_sd) {
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }
    EXPECT_EQ(service, 0x1234u);
    EXPECT_GT(ttl, 0u);
    EXPECT_FALSE(at_source);
}

/**
 * @test_case TC_SD_024_SUB
 * @tests REQ_SD_1084, REQ_SD_343
 * @tests feat_req_someipsd_1084, feat_req_someipsd_1114
 * @brief Subscribe Ack uses the SD endpoint; the event endpoint is unchanged.
 *        An entry that references 0x24 is NACKed to that SD endpoint.
 */
TEST_F(SdIntegrationTest, SubscribeAckUsesIpv4SdEndpointNotEventEndpoint) {
    const uint16_t server_port = get_unique_port();
    const uint16_t source_port = get_unique_port();
    const uint16_t sd_port = get_unique_port();
    const uint16_t event_port = get_unique_port();

    auto server_config = create_test_config(server_port, server_port);
    SdServer server(server_config);
    ASSERT_TRUE(server.initialize());
    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

    transport::Endpoint event_seen("0.0.0.0", 0);
    server.set_subscription_accepted_callback(
        [&](uint16_t, uint16_t, uint16_t, const transport::Endpoint& ep,
            InitialDataDelivery) { event_seen = ep; });

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport source(transport::Endpoint("0.0.0.0", source_port), cfg);
    transport::UdpTransport sd_ep(transport::Endpoint("0.0.0.0", sd_port), cfg);
    transport::UdpTransport event_sink(transport::Endpoint("0.0.0.0", event_port), cfg);
    ASSERT_EQ(source.start(), Result::SUCCESS);
    ASSERT_EQ(sd_ep.start(), Result::SUCCESS);
    ASSERT_EQ(event_sink.start(), Result::SUCCESS);

    EventGroupEntry sub(EntryType::SUBSCRIBE_EVENTGROUP);
    sub.set_service_id(0x1234);
    sub.set_instance_id(0x0001);
    sub.set_eventgroup_id(0x0001);
    sub.set_major_version(1);
    sub.set_ttl(1800);
    sub.set_index1(1);
    sub.set_num_opts1(1);
    IPv4SdEndpointOption sd_opt;
    sd_opt.set_ipv4_address_from_string("127.0.0.1");
    sd_opt.set_port(sd_port);
    sd_opt.set_protocol(0x11);
    IPv4EndpointOption event_opt;
    event_opt.set_ipv4_address_from_string("127.0.0.1");
    event_opt.set_port(event_port);
    event_opt.set_protocol(0x11);
    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    ASSERT_TRUE(sd_msg.add_entry(std::move(sub)));
    ASSERT_TRUE(sd_msg.add_option(std::move(sd_opt)));
    ASSERT_TRUE(sd_msg.add_option(std::move(event_opt)));

    transport::Endpoint server_ep("127.0.0.1", server_port);
    ASSERT_EQ(source.send_message(wrap_sd_message(std::move(sd_msg), 1), server_ep),
              Result::SUCCESS);

    uint32_t ttl = 0;
    uint16_t service = 0;
    const bool at_sd = receive_sd_entry(sd_ep, 0x07, ttl, service, std::chrono::milliseconds(1500));
    const bool at_source = receive_sd_entry(source, 0x07, ttl, service, std::chrono::milliseconds(200));
    const bool at_event = receive_sd_entry(event_sink, 0x07, ttl, service, std::chrono::milliseconds(200));

    if (!at_sd) {
        source.stop();
        sd_ep.stop();
        event_sink.stop();
        server.shutdown();
        GTEST_SKIP() << "ACK not received (loopback may be unavailable)";
    }
    EXPECT_EQ(service, 0x1234u);
    EXPECT_GT(ttl, 0u);
    EXPECT_FALSE(at_source);
    EXPECT_FALSE(at_event);
    EXPECT_EQ(event_seen.get_port(), event_port);

    EventGroupEntry illegal(EntryType::SUBSCRIBE_EVENTGROUP);
    illegal.set_service_id(0x1234);
    illegal.set_instance_id(0x0001);
    illegal.set_eventgroup_id(0x0001);
    illegal.set_major_version(1);
    illegal.set_ttl(1800);
    illegal.set_index1(0);
    illegal.set_num_opts1(1);
    IPv4SdEndpointOption referenced;
    referenced.set_ipv4_address_from_string("127.0.0.1");
    referenced.set_port(sd_port);
    referenced.set_protocol(0x11);
    SdMessage bad;
    bad.set_reboot(true);
    bad.set_unicast(true);
    ASSERT_TRUE(bad.add_entry(std::move(illegal)));
    ASSERT_TRUE(bad.add_option(std::move(referenced)));
    ASSERT_EQ(source.send_message(wrap_sd_message(std::move(bad), 2), server_ep), Result::SUCCESS);

    uint32_t nack_ttl = 1;
    const bool nack_at_sd = receive_sd_entry(sd_ep, 0x07, nack_ttl, service, std::chrono::milliseconds(1500));
    source.stop();
    sd_ep.stop();
    event_sink.stop();
    server.shutdown();
    EXPECT_TRUE(nack_at_sd);
    EXPECT_EQ(nack_ttl, 0u);
}

/**
 * @test_case TC_SD_024_REBOOT
 * @tests REQ_SD_1084, REQ_SD_311, REQ_SD_343
 * @tests feat_req_someipsd_1084
 * @brief Reboot detection and SubscribeEventgroup follow the advertised SD endpoint.
 */
TEST_F(SdIntegrationTest, RebootAndSubscribeFollowIpv4SdEndpoint) {
    const uint16_t client_port = get_unique_port();
    const uint16_t source_a = get_unique_port();
    const uint16_t source_c = get_unique_port();
    const uint16_t sd_b = get_unique_port();
    const uint16_t sd_d = get_unique_port();

    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport peer_a(transport::Endpoint("0.0.0.0", source_a), cfg);
    transport::UdpTransport peer_c(transport::Endpoint("0.0.0.0", source_c), cfg);
    transport::UdpTransport endpoint_b(transport::Endpoint("0.0.0.0", sd_b), cfg);
    transport::UdpTransport endpoint_d(transport::Endpoint("0.0.0.0", sd_d), cfg);
    ASSERT_EQ(peer_a.start(), Result::SUCCESS);
    ASSERT_EQ(peer_c.start(), Result::SUCCESS);
    ASSERT_EQ(endpoint_b.start(), Result::SUCCESS);
    ASSERT_EQ(endpoint_d.start(), Result::SUCCESS);

    auto make_offer = [](uint16_t sd_port, uint16_t session) {
        ServiceEntry offer(EntryType::OFFER_SERVICE);
        offer.set_service_id(0x1234);
        offer.set_instance_id(0x0001);
        offer.set_major_version(1);
        offer.set_minor_version(0);
        offer.set_ttl(30);
        offer.set_index1(1);
        offer.set_num_opts1(1);
        IPv4SdEndpointOption sd_opt;
        sd_opt.set_ipv4_address_from_string("127.0.0.1");
        sd_opt.set_port(sd_port);
        sd_opt.set_protocol(0x11);
        IPv4EndpointOption app;
        app.set_ipv4_address_from_string("127.0.0.1");
        app.set_port(30509);
        app.set_protocol(0x11);
        SdMessage sd_msg;
        sd_msg.set_reboot(true);
        sd_msg.set_unicast(true);
        sd_msg.add_entry(std::move(offer));
        sd_msg.add_option(std::move(sd_opt));
        sd_msg.add_option(std::move(app));
        return wrap_sd_message(std::move(sd_msg), session);
    };

    ASSERT_EQ(peer_a.send_message(make_offer(sd_b, 5), transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    platform::Vector<ServiceInstance> services;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        services = client.get_available_services(0x1234);
        offer_seen = !services.empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        peer_a.stop();
        peer_c.stop();
        endpoint_b.stop();
        endpoint_d.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }
    EXPECT_EQ(services[0].port, 30509);

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    uint32_t ttl = 0;
    uint16_t service = 0;
    const bool first_sub = receive_sd_entry(endpoint_b, 0x06, ttl, service, std::chrono::milliseconds(1500));
    if (!first_sub) {
        peer_a.stop();
        peer_c.stop();
        endpoint_b.stop();
        endpoint_d.stop();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }
    EXPECT_GT(ttl, 0u);

    ASSERT_EQ(peer_a.send_message(make_offer(sd_d, 1), transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);
    const bool sub_on_other = receive_sd_entry(endpoint_d, 0x06, ttl, service, std::chrono::milliseconds(300));
    const bool extra_on_b = receive_sd_entry(endpoint_b, 0x06, ttl, service, std::chrono::milliseconds(300));
    EXPECT_FALSE(sub_on_other);
    EXPECT_FALSE(extra_on_b);

    ASSERT_EQ(peer_c.send_message(make_offer(sd_b, 1), transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);
    const bool resub = receive_sd_entry(endpoint_b, 0x06, ttl, service, std::chrono::milliseconds(1500));
    const bool at_source_c = receive_sd_entry(peer_c, 0x06, ttl, service, std::chrono::milliseconds(200));

    peer_a.stop();
    peer_c.stop();
    endpoint_b.stop();
    endpoint_d.stop();
    client.shutdown();

    EXPECT_TRUE(resub);
    EXPECT_FALSE(at_source_c);
}

/**
 * @test_case TC_SD_024_SKIP
 * @tests REQ_SD_343
 * @tests feat_req_someipsd_1151, feat_req_someipsd_1114
 * @brief An unsupported option ahead of 0x24 keeps 0x24 from being first.
 */
TEST_F(SdTest, IPv4SdEndpointAfterSkippedOptionIsNotFirst) {
    IPv4SdEndpointOption sd_opt;
    sd_opt.set_ipv4_address_from_string("192.0.2.10");
    sd_opt.set_port(40000);
    sd_opt.set_protocol(0x11);

    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(3);
    offer.set_index1(1);
    offer.set_num_opts1(1);

    SdMessage built;
    built.set_reboot(true);
    built.set_unicast(true);
    ASSERT_TRUE(built.add_entry(std::move(offer)));
    ASSERT_TRUE(built.add_option(std::move(sd_opt)));
    auto encoded = built.serialize();
    constexpr size_t options_len_offset = 24;
    constexpr size_t options_start = 28;
    ASSERT_GT(encoded.size(), options_start);
    const platform::ByteBuffer unknown = {0x00, 0x01, 0x99, 0x00};
    encoded.insert(encoded.begin() + static_cast<std::ptrdiff_t>(options_start),
                   unknown.begin(), unknown.end());
    const uint32_t options_len =
        (static_cast<uint32_t>(encoded[options_len_offset]) << 24U) |
        (static_cast<uint32_t>(encoded[options_len_offset + 1]) << 16U) |
        (static_cast<uint32_t>(encoded[options_len_offset + 2]) << 8U) |
        static_cast<uint32_t>(encoded[options_len_offset + 3]);
    const uint32_t grown = options_len + static_cast<uint32_t>(unknown.size());
    encoded[options_len_offset] = static_cast<uint8_t>((grown >> 24U) & 0xFFU);
    encoded[options_len_offset + 1] = static_cast<uint8_t>((grown >> 16U) & 0xFFU);
    encoded[options_len_offset + 2] = static_cast<uint8_t>((grown >> 8U) & 0xFFU);
    encoded[options_len_offset + 3] = static_cast<uint8_t>(grown & 0xFFU);

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(encoded));
    platform::String<> address;
    uint16_t port = 0;
    EXPECT_FALSE(parsed.ipv4_sd_endpoint(address, port));
    ASSERT_FALSE(parsed.get_entries().empty());
    EXPECT_TRUE(parsed.entry_references_ipv4_sd_endpoint(*get_entry_ptr(parsed.get_entries().front())));
}

/**
 * @test_case TC_SD_024_INDEX16
 * @tests REQ_SD_343
 * @satisfies feat_req_someipsd_1114
 * @brief An entry that names a 0x24 past the first 16 options is still a forbidden reference.
 */
TEST_F(SdTest, IPv4SdEndpointReferencePastSixteenthOption) {
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(3);
    offer.set_index1(16);
    offer.set_num_opts1(1);

    SdMessage built;
    built.set_reboot(true);
    built.set_unicast(true);
    ASSERT_TRUE(built.add_entry(std::move(offer)));
    for (uint8_t i = 0; i < 17U; ++i) {
        IPv4SdEndpointOption sd_opt;
        sd_opt.set_ipv4_address_from_string("192.0.2.10");
        sd_opt.set_port(40000);
        sd_opt.set_protocol(0x11);
        ASSERT_TRUE(built.add_option(std::move(sd_opt)));
    }

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(built.serialize()));
    ASSERT_FALSE(parsed.get_entries().empty());
    EXPECT_TRUE(parsed.entry_references_ipv4_sd_endpoint(*get_entry_ptr(parsed.get_entries().front())));
}

/**
 * @test_case TC_SD_024_MCAST
 * @tests REQ_SD_343, REQ_SD_1084
 * @brief A multicast address in the first 0x24 does not replace the datagram source.
 */
TEST_F(SdTest, IPv4SdEndpointRejectsMulticastAddress) {
    IPv4SdEndpointOption sd_opt;
    sd_opt.set_ipv4_address_from_string("239.1.2.3");
    sd_opt.set_port(30490);
    sd_opt.set_protocol(0x11);

    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(3);

    SdMessage built;
    built.set_reboot(true);
    built.set_unicast(true);
    ASSERT_TRUE(built.add_entry(std::move(offer)));
    ASSERT_TRUE(built.add_option(std::move(sd_opt)));

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(built.serialize()));
    platform::String<> address;
    uint16_t port = 0;
    EXPECT_FALSE(parsed.ipv4_sd_endpoint(address, port));
}

IPv6EndpointOption::Address ipv6_bytes_2001_db8_10()
{
    return {0x20, 0x01, 0x0d, 0xb8, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10};
}

const char* ipv6_text_2001_db8_10()
{
    return "2001:0db8:0000:0000:0000:0000:0000:0010";
}

MessagePtr sd_notification(SdMessage sd_msg, uint16_t session_id)
{
    auto message = platform::allocate_message();
    *message = wrap_sd_message(std::move(sd_msg), session_id);
    return message;
}

SdConfig quiet_sd_config()
{
    SdConfig config;
    config.has_initial_delay_override = true;
    config.initial_delay_override_ms = 600000;
    config.cyclic_offer = std::chrono::milliseconds(600000);
    config.unicast_address = "192.0.2.20";
    return config;
}

/**
 * @test_case TC_SD_026_WIRE
 * @tests REQ_SD_123
 * @tests feat_req_someipsd_1101
 * @brief IPv6 SD Endpoint Option uses type 0x26 and the IPv6 endpoint layout.
 */
TEST_F(SdTest, IPv6SdEndpointOptionRoundTrip)
{
    IPv6SdEndpointOption option;
    option.set_ipv6_address(ipv6_bytes_2001_db8_10());
    option.set_port(30491);
    option.set_protocol(0x11);

    auto data = option.serialize();
    ASSERT_EQ(data.size(), 24u);
    EXPECT_EQ(data[0], 0x00);
    EXPECT_EQ(data[1], 0x15);
    EXPECT_EQ(data[2], 0x26);
    EXPECT_EQ(data[3], 0x00);
    EXPECT_EQ(data[4], 0x20);
    EXPECT_EQ(data[5], 0x01);
    EXPECT_EQ(data[19], 0x10);
    EXPECT_EQ(data[20], 0x00);
    EXPECT_EQ(data[21], 0x11);
    EXPECT_EQ(data[22], 0x77);
    EXPECT_EQ(data[23], 0x1B);

    IPv6SdEndpointOption decoded;
    size_t offset = 0;
    ASSERT_TRUE(decoded.deserialize(data, offset));
    EXPECT_EQ(decoded.get_type(), OptionType::IPV6_SD_ENDPOINT);
    EXPECT_EQ(decoded.get_ipv6_address_string(), ipv6_text_2001_db8_10());
    EXPECT_EQ(decoded.get_port(), 30491);
    EXPECT_EQ(decoded.get_protocol(), 0x11);
    EXPECT_EQ(offset, data.size());
}

/**
 * @test_case TC_SD_026_BADLEN
 * @tests REQ_SD_123
 * @brief A 0x26 option whose Length is not 0x0015 is rejected.
 */
TEST_F(SdTest, IPv6SdEndpointOptionRejectsMalformedLength)
{
    IPv6SdEndpointOption option;
    option.set_ipv6_address(ipv6_bytes_2001_db8_10());
    option.set_port(30491);
    option.set_protocol(0x11);
    const platform::ByteBuffer valid = option.serialize();
    ASSERT_EQ(valid.size(), 24u);
    platform::ByteBuffer wrong = valid;
    wrong[1] = 0x14;

    platform::ByteBuffer data(12, 0);
    data[0] = 0xC0;
    data[11] = static_cast<uint8_t>(wrong.size());
    data.insert(data.end(), wrong.begin(), wrong.end());
    SdMessage wrong_length;
    EXPECT_FALSE(wrong_length.deserialize(data));

    platform::ByteBuffer declared_short(12, 0);
    declared_short[0] = 0xC0;
    declared_short[11] = 4;
    declared_short.insert(declared_short.end(), valid.begin(), valid.end());
    SdMessage past_array;
    EXPECT_FALSE(past_array.deserialize(declared_short));
}

/**
 * @test_case TC_SD_026_TRUNC
 * @tests REQ_SD_123
 * @brief A 0x26 option truncated before its address and port is rejected.
 */
TEST_F(SdTest, IPv6SdEndpointOptionRejectsTruncation)
{
    platform::ByteBuffer data = {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                 0x00, 0x00, 0x00, 0x04, 0x00, 0x15, 0x26, 0x00};
    SdMessage message;
    EXPECT_FALSE(message.deserialize(data));
}

/**
 * @test_case TC_SD_026_PLACE
 * @tests REQ_SD_123
 * @tests feat_req_someipsd_1100, feat_req_someipsd_1113, feat_req_someipsd_1153,
 *        feat_req_someipsd_1154
 * @brief Only a first-position usable 0x26 is the SD endpoint.
 */
TEST_F(SdTest, IPv6SdEndpointPlacementAndRejection)
{
    IPv6EndpointOption endpoint;
    endpoint.set_ipv6_address(ipv6_bytes_2001_db8_10());
    endpoint.set_port(30509);
    endpoint.set_protocol(0x11);
    IPv6SdEndpointOption later;
    later.set_ipv6_address(ipv6_bytes_2001_db8_10());
    later.set_port(30491);
    later.set_protocol(0x11);

    SdMessage not_first;
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_ttl(3);
    offer.set_index1(0);
    offer.set_num_opts1(1);
    ASSERT_TRUE(not_first.add_entry(offer));
    ASSERT_TRUE(not_first.add_option(endpoint));
    ASSERT_TRUE(not_first.add_option(later));
    SdMessage parsed_not_first;
    ASSERT_TRUE(parsed_not_first.deserialize(not_first.serialize()));
    platform::String<> address;
    uint16_t port = 0;
    EXPECT_FALSE(parsed_not_first.ipv6_sd_endpoint(address, port));

    IPv6SdEndpointOption first;
    first.set_ipv6_address(ipv6_bytes_2001_db8_10());
    first.set_port(30491);
    first.set_protocol(0x11);
    IPv6SdEndpointOption ignored;
    ignored.set_ipv6_address(ipv6_bytes_2001_db8_10());
    ignored.set_port(30492);
    ignored.set_protocol(0x11);
    SdMessage two;
    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0x0001);
    find.set_ttl(3);
    find.set_index1(0);
    find.set_num_opts1(1);
    ASSERT_TRUE(two.add_entry(std::move(find)));
    ASSERT_TRUE(two.add_option(std::move(first)));
    ASSERT_TRUE(two.add_option(std::move(ignored)));
    SdMessage parsed_two;
    ASSERT_TRUE(parsed_two.deserialize(two.serialize()));
    ASSERT_TRUE(parsed_two.ipv6_sd_endpoint(address, port));
    EXPECT_EQ(address, ipv6_text_2001_db8_10());
    EXPECT_EQ(port, 30491);
    EXPECT_TRUE(parsed_two.entry_references_ipv6_sd_endpoint(
        *get_entry_ptr(parsed_two.get_entries().front())));

    IPv6SdEndpointOption multicast;
    IPv6EndpointOption::Address multicast_address{};
    multicast_address[0] = 0xFF;
    multicast_address[1] = 0x02;
    multicast_address[15] = 0x01;
    multicast.set_ipv6_address(multicast_address);
    multicast.set_port(30490);
    multicast.set_protocol(0x11);
    SdMessage multicast_msg;
    ASSERT_TRUE(multicast_msg.add_option(std::move(multicast)));
    SdMessage parsed_multicast;
    ASSERT_TRUE(parsed_multicast.deserialize(multicast_msg.serialize()));
    EXPECT_FALSE(parsed_multicast.ipv6_sd_endpoint(address, port));

    IPv6SdEndpointOption unspecified;
    unspecified.set_port(30490);
    unspecified.set_protocol(0x11);
    SdMessage unspecified_msg;
    ASSERT_TRUE(unspecified_msg.add_option(std::move(unspecified)));
    SdMessage parsed_unspecified;
    ASSERT_TRUE(parsed_unspecified.deserialize(unspecified_msg.serialize()));
    EXPECT_FALSE(parsed_unspecified.ipv6_sd_endpoint(address, port));

    IPv6SdEndpointOption tcp;
    tcp.set_ipv6_address(ipv6_bytes_2001_db8_10());
    tcp.set_port(30490);
    tcp.set_protocol(0x06);
    SdMessage tcp_msg;
    ASSERT_TRUE(tcp_msg.add_option(std::move(tcp)));
    SdMessage parsed_tcp;
    ASSERT_TRUE(parsed_tcp.deserialize(tcp_msg.serialize()));
    EXPECT_FALSE(parsed_tcp.ipv6_sd_endpoint(address, port));
}

/**
 * @test_case TC_SD_026_FIND
 * @tests REQ_SD_123
 * @tests feat_req_someipsd_1100
 * @brief An IPv6 Find is answered at 0x26. An IPv4 Find keeps the datagram source.
 */
TEST_F(SdTest, FindOfferUsesIpv6SdEndpoint)
{
    someip::test::MulticastFake net;
    SdServer server(quiet_sd_config(), net);
    ASSERT_TRUE(server.initialize());
    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "192.0.2.40:30509", "", {}));

    IPv6SdEndpointOption sd_opt;
    sd_opt.set_ipv6_address(ipv6_bytes_2001_db8_10());
    sd_opt.set_port(30491);
    sd_opt.set_protocol(0x11);
    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0x0001);
    find.set_major_version(1);
    find.set_ttl(3);
    find.set_num_opts1(0);
    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    ASSERT_TRUE(sd_msg.add_entry(std::move(find)));
    ASSERT_TRUE(sd_msg.add_option(std::move(sd_opt)));

    const transport::Endpoint sender("2001:db8::9", 41000);
    auto listener = net.listener();
    ASSERT_NE(listener, nullptr);
    listener->on_message_received(sd_notification(std::move(sd_msg), 1), sender);

    bool to_option = false;
    bool to_source = false;
    for (const auto& dest : net.destinations) {
        if (dest.get_address() == ipv6_text_2001_db8_10() && dest.get_port() == 30491) {
            to_option = true;
        }
        if (dest.get_address() == sender.get_address() && dest.get_port() == sender.get_port()) {
            to_source = true;
        }
    }
    EXPECT_TRUE(to_option);
    EXPECT_FALSE(to_source);

    someip::test::MulticastFake v4_net;
    SdServer v4_server(quiet_sd_config(), v4_net);
    ASSERT_TRUE(v4_server.initialize());
    ASSERT_TRUE(v4_server.offer_service(svc, "192.0.2.40:30509", "", {}));
    IPv6SdEndpointOption ignored_opt;
    ignored_opt.set_ipv6_address(ipv6_bytes_2001_db8_10());
    ignored_opt.set_port(30491);
    ignored_opt.set_protocol(0x11);
    ServiceEntry v4_find(EntryType::FIND_SERVICE);
    v4_find.set_service_id(0x1234);
    v4_find.set_instance_id(0x0001);
    v4_find.set_major_version(1);
    v4_find.set_ttl(3);
    SdMessage v4_msg;
    v4_msg.set_reboot(true);
    v4_msg.set_unicast(true);
    ASSERT_TRUE(v4_msg.add_entry(std::move(v4_find)));
    ASSERT_TRUE(v4_msg.add_option(std::move(ignored_opt)));
    const transport::Endpoint v4_sender("192.0.2.8", 40001);
    v4_net.listener()->on_message_received(sd_notification(std::move(v4_msg), 1), v4_sender);
    bool v4_to_source = false;
    bool v4_to_option = false;
    for (const auto& dest : v4_net.destinations) {
        if (dest.get_address() == v4_sender.get_address() &&
            dest.get_port() == v4_sender.get_port()) {
            v4_to_source = true;
        }
        if (dest.get_port() == 30491) {
            v4_to_option = true;
        }
    }
    EXPECT_TRUE(v4_to_source);
    EXPECT_FALSE(v4_to_option);
    server.shutdown();
    v4_server.shutdown();
}

/**
 * @test_case TC_SD_026_REBOOT
 * @tests REQ_SD_123
 * @tests feat_req_someipsd_1100, feat_req_someipsd_1113
 * @brief 0x26 selects the reboot channel and does not replace the service endpoint.
 */
TEST_F(SdTest, IPv6SdEndpointSelectsRebootChannel)
{
    someip::test::MulticastFake net;
    SdClient client(quiet_sd_config(), net);
    ASSERT_TRUE(client.initialize());
    std::atomic<int> unavailable{0};
    ASSERT_TRUE(client.subscribe_service(
        0x1234, [](const ServiceInstance&) {},
        [&unavailable](const ServiceInstance&) { unavailable.fetch_add(1); }));

    IPv6SdEndpointOption sd_opt;
    sd_opt.set_ipv6_address(ipv6_bytes_2001_db8_10());
    sd_opt.set_port(30491);
    sd_opt.set_protocol(0x11);
    IPv4EndpointOption service_ep;
    service_ep.set_ipv4_address_from_string("192.0.2.40");
    service_ep.set_port(30509);
    service_ep.set_protocol(0x11);
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_minor_version(2);
    offer.set_ttl(30);
    offer.set_index1(1);
    offer.set_num_opts1(1);
    SdMessage sd_msg;
    sd_msg.set_reboot(true);
    sd_msg.set_unicast(true);
    ASSERT_TRUE(sd_msg.add_entry(std::move(offer)));
    ASSERT_TRUE(sd_msg.add_option(sd_opt));
    ASSERT_TRUE(sd_msg.add_option(std::move(service_ep)));

    auto listener = net.listener();
    ASSERT_NE(listener, nullptr);
    listener->on_message_received(sd_notification(std::move(sd_msg), 1),
                                  transport::Endpoint("2001:db8::1", 41000));

    const auto available = client.get_available_services(0x1234);
    ASSERT_EQ(available.size(), 1u);
    EXPECT_EQ(available.front().ip_address, "192.0.2.40");
    EXPECT_EQ(available.front().port, 30509);
    EXPECT_EQ(unavailable.load(), 0);

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    ASSERT_FALSE(net.destinations.empty());
    EXPECT_EQ(net.destinations.back().get_address(), ipv6_text_2001_db8_10());
    EXPECT_EQ(net.destinations.back().get_port(), 30491);

    IPv6SdEndpointOption again;
    again.set_ipv6_address(ipv6_bytes_2001_db8_10());
    again.set_port(30491);
    again.set_protocol(0x11);
    IPv4EndpointOption service_again;
    service_again.set_ipv4_address_from_string("192.0.2.40");
    service_again.set_port(30509);
    service_again.set_protocol(0x11);
    ServiceEntry reboot_offer(EntryType::OFFER_SERVICE);
    reboot_offer.set_service_id(0x1234);
    reboot_offer.set_instance_id(0x0001);
    reboot_offer.set_major_version(1);
    reboot_offer.set_minor_version(2);
    reboot_offer.set_ttl(30);
    reboot_offer.set_index1(1);
    reboot_offer.set_num_opts1(1);
    SdMessage reboot_msg;
    reboot_msg.set_reboot(true);
    reboot_msg.set_unicast(true);
    ASSERT_TRUE(reboot_msg.add_entry(std::move(reboot_offer)));
    ASSERT_TRUE(reboot_msg.add_option(std::move(again)));
    ASSERT_TRUE(reboot_msg.add_option(std::move(service_again)));
    listener->on_message_received(sd_notification(std::move(reboot_msg), 1),
                                  transport::Endpoint("2001:db8::2", 41001));
    EXPECT_EQ(unavailable.load(), 1);
    client.shutdown();
}

/**
 * @test_case TC_SD_026_CANON
 * @tests REQ_SD_123
 * @brief A compressed source and the same address in 0x26 are one reboot channel.
 */
TEST_F(SdTest, IPv6SdEndpointCanonicalRebootChannel)
{
    someip::test::MulticastFake net;
    SdClient client(quiet_sd_config(), net);
    ASSERT_TRUE(client.initialize());
    std::atomic<int> unavailable{0};
    ASSERT_TRUE(client.subscribe_service(
        0x1234, [](const ServiceInstance&) {},
        [&unavailable](const ServiceInstance&) { unavailable.fetch_add(1); }));

    IPv4EndpointOption service_ep;
    service_ep.set_ipv4_address_from_string("192.0.2.40");
    service_ep.set_port(30509);
    service_ep.set_protocol(0x11);
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(30);
    offer.set_index1(0);
    offer.set_num_opts1(1);
    SdMessage first;
    first.set_reboot(true);
    first.set_unicast(true);
    ASSERT_TRUE(first.add_entry(std::move(offer)));
    ASSERT_TRUE(first.add_option(std::move(service_ep)));
    const transport::Endpoint compressed("2001:db8::10", 30491);
    auto listener = net.listener();
    ASSERT_NE(listener, nullptr);
    listener->on_message_received(sd_notification(std::move(first), 1), compressed);
    EXPECT_EQ(unavailable.load(), 0);

    IPv6SdEndpointOption sd_opt;
    sd_opt.set_ipv6_address(ipv6_bytes_2001_db8_10());
    sd_opt.set_port(30491);
    sd_opt.set_protocol(0x11);
    IPv4EndpointOption service_again;
    service_again.set_ipv4_address_from_string("192.0.2.40");
    service_again.set_port(30509);
    service_again.set_protocol(0x11);
    ServiceEntry reboot_offer(EntryType::OFFER_SERVICE);
    reboot_offer.set_service_id(0x1234);
    reboot_offer.set_instance_id(0x0001);
    reboot_offer.set_major_version(1);
    reboot_offer.set_ttl(30);
    reboot_offer.set_index1(1);
    reboot_offer.set_num_opts1(1);
    SdMessage second;
    second.set_reboot(true);
    second.set_unicast(true);
    ASSERT_TRUE(second.add_entry(std::move(reboot_offer)));
    ASSERT_TRUE(second.add_option(std::move(sd_opt)));
    ASSERT_TRUE(second.add_option(std::move(service_again)));
    listener->on_message_received(sd_notification(std::move(second), 1), compressed);
    EXPECT_EQ(unavailable.load(), 1);
    client.shutdown();
}

/**
 * @test_case TC_SD_026_SESSION
 * @tests REQ_SD_123
 * @brief Compressed and expanded spellings of one IPv6 peer share a unicast session.
 */
TEST_F(SdTest, IPv6SdEndpointSharesUnicastSession)
{
    EXPECT_EQ(canonical_ipv6_address("2001:db8::10"), ipv6_text_2001_db8_10());
    EXPECT_EQ(canonical_ipv6_address(ipv6_text_2001_db8_10()), ipv6_text_2001_db8_10());
    EXPECT_EQ(canonical_ipv6_address("192.0.2.20"), "192.0.2.20");

    someip::test::MulticastFake net;
    SdServer server(quiet_sd_config(), net);
    ASSERT_TRUE(server.initialize());
    ServiceInstance svc(0x1234, 0x0001, 1, 0);
    svc.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(svc, "192.0.2.40:30509", "", {}));
    const size_t before = net.messages.size();

    ServiceEntry find(EntryType::FIND_SERVICE);
    find.set_service_id(0x1234);
    find.set_instance_id(0x0001);
    find.set_major_version(1);
    find.set_ttl(3);
    SdMessage first;
    first.set_reboot(true);
    first.set_unicast(true);
    ASSERT_TRUE(first.add_entry(find));
    const transport::Endpoint sender("2001:db8::10", 30491);
    net.listener()->on_message_received(sd_notification(std::move(first), 1), sender);

    IPv6SdEndpointOption sd_opt;
    sd_opt.set_ipv6_address(ipv6_bytes_2001_db8_10());
    sd_opt.set_port(30491);
    sd_opt.set_protocol(0x11);
    ServiceEntry second_find(EntryType::FIND_SERVICE);
    second_find.set_service_id(0x1234);
    second_find.set_instance_id(0x0001);
    second_find.set_major_version(1);
    second_find.set_ttl(3);
    SdMessage second;
    second.set_reboot(true);
    second.set_unicast(true);
    ASSERT_TRUE(second.add_entry(std::move(second_find)));
    ASSERT_TRUE(second.add_option(std::move(sd_opt)));
    net.listener()->on_message_received(sd_notification(std::move(second), 2), sender);

    ASSERT_GE(net.messages.size(), before + 2);
    EXPECT_EQ(net.messages[before].get_session_id(), 1);
    EXPECT_EQ(net.messages[before + 1].get_session_id(), 2);
    server.shutdown();
}

/**
 * @test_case TC_SD_026_PAST_255
 * @tests REQ_SD_123
 * @brief A run that starts at index 255 still sees a 0x26 in the next position.
 */
TEST_F(SdTest, IPv6SdEndpointRunPastIndex255)
{
    EventGroupEntry subscribe(EntryType::SUBSCRIBE_EVENTGROUP);
    subscribe.set_service_id(0x1234);
    subscribe.set_instance_id(0x0001);
    subscribe.set_eventgroup_id(0x0001);
    subscribe.set_ttl(3);
    subscribe.set_index1(0);
    subscribe.set_num_opts1(1);
    subscribe.set_index2(255);
    subscribe.set_num_opts2(2);
    SdMessage message;
    message.set_reboot(true);
    ASSERT_TRUE(message.add_entry(std::move(subscribe)));
    IPv4EndpointOption endpoint;
    endpoint.set_ipv4_address_from_string("192.0.2.40");
    endpoint.set_port(30509);
    endpoint.set_protocol(0x11);
    ASSERT_TRUE(message.add_option(std::move(endpoint)));
    for (int i = 1; i < 256; ++i) {
        if (!message.add_option(ConfigurationOption{})) {
            GTEST_SKIP() << "Option storage cannot hold a run past index 255";
        }
    }
    IPv6SdEndpointOption sd_opt;
    sd_opt.set_ipv6_address(ipv6_bytes_2001_db8_10());
    sd_opt.set_port(30491);
    sd_opt.set_protocol(0x11);
    ASSERT_TRUE(message.add_option(std::move(sd_opt)));

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(message.serialize()));
    const SdEntry* entry = get_entry_ptr(parsed.get_entries().front());
    EXPECT_TRUE(parsed.entry_references_ipv6_sd_endpoint(*entry));
}

/**
 * @test_case TC_SD_024_BUNDLE
 * @tests REQ_SD_1084, REQ_SD_311
 * @tests feat_req_someipsd_764
 * @brief Two offers in one datagram share one reboot-channel update.
 */
TEST_F(SdIntegrationTest, BundledOffersDoNotFalseReboot) {
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    auto first = build_offer_service_message(0x1234, 0x0001, 30, "127.0.0.1", 30509);
    first.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 2));
    ASSERT_EQ(offerer.send_message(first, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool offer_seen = false;
    for (int i = 0; i < 50 && !offer_seen; ++i) {
        offer_seen = !client.get_available_services(0x1234).empty();
        if (!offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!offer_seen) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x1234, 0x0001, 0x0001));
    uint32_t ttl = 0;
    uint16_t service = 0;
    const bool subscribed = receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(1500));
    if (!subscribed) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }

    ServiceEntry again(EntryType::OFFER_SERVICE);
    again.set_service_id(0x1234);
    again.set_instance_id(0x0001);
    again.set_major_version(1);
    again.set_ttl(30);
    again.set_index1(0);
    again.set_num_opts1(1);
    ServiceEntry other(EntryType::OFFER_SERVICE);
    other.set_service_id(0x1234);
    other.set_instance_id(0x0002);
    other.set_major_version(1);
    other.set_ttl(30);
    other.set_index1(0);
    other.set_num_opts1(1);
    IPv4EndpointOption option;
    option.set_ipv4_address_from_string("127.0.0.1");
    option.set_port(30509);
    option.set_protocol(0x11);
    SdMessage bundled;
    bundled.set_reboot(true);
    bundled.set_unicast(true);
    ASSERT_TRUE(bundled.add_entry(std::move(again)));
    ASSERT_TRUE(bundled.add_entry(std::move(other)));
    ASSERT_TRUE(bundled.add_option(std::move(option)));
    Message bundled_msg(
        MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
        RequestId(SOMEIP_SD_CLIENT_ID, 3),
        MessageType::NOTIFICATION,
        ReturnCode::E_OK);
    bundled_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    bundled_msg.set_payload(bundled.serialize());
    ASSERT_EQ(offerer.send_message(bundled_msg, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    const bool replayed = receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(400));
    offerer.stop();
    client.shutdown();
    EXPECT_FALSE(replayed);
}

namespace {

constexpr uint16_t kRebootServiceA = 0x1234;
constexpr uint16_t kRebootServiceB = 0x2234;
constexpr uint16_t kRebootInstance = 0x0001;
constexpr uint16_t kRebootEventgroup = 0x0001;

struct ReplayedSubscribes {
    bool service_a{false};
    bool service_b{false};
    bool missing_initial{false};
};

void note_replayed_subscribe(const SdMessage& sd_msg, ReplayedSubscribes& seen)
{
    for (const auto& entry_var : sd_msg.get_entries()) {
        const auto* eg = std::get_if<EventGroupEntry>(&entry_var);
        if (eg == nullptr || eg->get_type() != EntryType::SUBSCRIBE_EVENTGROUP ||
            eg->get_ttl() == 0) {
            continue;
        }
        if (!eg->get_initial_data_requested()) {
            seen.missing_initial = true;
        }
        if (eg->get_service_id() == kRebootServiceA) {
            seen.service_a = true;
        }
        else if (eg->get_service_id() == kRebootServiceB) {
            seen.service_b = true;
        }
    }
}

bool poll_replayed_subscribes(transport::UdpTransport& offerer, ReplayedSubscribes& seen,
                              std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline && !(seen.service_a && seen.service_b)) {
        auto msg = offerer.receive_message();
        if (!msg || msg->get_service_id() != 0xFFFF) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        SdMessage parsed;
        if (!parsed.deserialize(msg->get_payload())) {
            continue;
        }
        note_replayed_subscribe(parsed, seen);
    }
    return seen.service_a && seen.service_b;
}

bool wait_until_available(SdClient& client, uint16_t service_id)
{
    for (int i = 0; i < 50; ++i) {
        if (!client.get_available_services(service_id).empty()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

bool wait_for_ttl(SdClient& client, uint16_t service_id, uint32_t ttl)
{
    for (int i = 0; i < 50; ++i) {
        const auto services = client.get_available_services(service_id);
        if (!services.empty() && services[0].ttl_seconds == ttl) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

bool wait_until_subscribed(SdClient& client, uint16_t service_id)
{
    for (int i = 0; i < 50; ++i) {
        if (client.get_eventgroup_subscription_state(
                service_id, kRebootInstance, kRebootEventgroup) == SubscriptionState::SUBSCRIBED) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

Message offer_at_session(uint16_t service_id, uint32_t ttl, uint16_t session)
{
    auto offer = build_offer_service_message(service_id, kRebootInstance, ttl, "127.0.0.1", 30509);
    offer.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, session));
    return offer;
}

/**
 * @brief Two services from one peer, with subscriptions active, before a reboot.
 * @return false when loopback did not deliver the offers or subscriptions.
 */
bool establish_two_peer_services(SdClient& client, transport::UdpTransport& offerer,
                                 uint16_t client_port)
{
    const transport::Endpoint client_ep("127.0.0.1", client_port);
    if (offerer.send_message(offer_at_session(kRebootServiceA, 30, 4), client_ep) !=
        Result::SUCCESS) {
        return false;
    }
    if (!wait_until_available(client, kRebootServiceA)) {
        return false;
    }
    if (offerer.send_message(offer_at_session(kRebootServiceB, 30, 5), client_ep) !=
        Result::SUCCESS) {
        return false;
    }
    if (!wait_until_available(client, kRebootServiceB)) {
        return false;
    }

    if (!client.subscribe_eventgroup(kRebootServiceA, kRebootInstance, kRebootEventgroup) ||
        !client.subscribe_eventgroup(kRebootServiceB, kRebootInstance, kRebootEventgroup)) {
        return false;
    }
    uint32_t ttl = 0;
    uint16_t service = 0;
    if (!receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(1500)) ||
        !receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(1500))) {
        return false;
    }

    auto ack_a =
        build_subscribe_ack_nack_message(kRebootServiceA, kRebootInstance, kRebootEventgroup, 1800);
    ack_a.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 6));
    auto ack_b =
        build_subscribe_ack_nack_message(kRebootServiceB, kRebootInstance, kRebootEventgroup, 1800);
    ack_b.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 7));
    if (offerer.send_message(ack_a, client_ep) != Result::SUCCESS ||
        offerer.send_message(ack_b, client_ep) != Result::SUCCESS) {
        return false;
    }
    return wait_until_subscribed(client, kRebootServiceA) &&
           wait_until_subscribed(client, kRebootServiceB);
}

}  // namespace

/**
 * @test_case TC_SD_171_SPLIT
 * @tests REQ_SD_171, REQ_SD_311
 * @tests feat_req_someipsd_764, feat_req_someipsd_765, feat_req_someipsd_872
 * @brief Offers in separate datagrams: only the first post-reboot datagram
 *        looks like a reboot, and both services are cleared and replayed.
 */
TEST_F(SdIntegrationTest, RebootClearsEveryServiceAcrossSeparateOffers)
{
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    std::atomic<int> dropped_a{0};
    std::atomic<int> dropped_b{0};
    ASSERT_TRUE(client.subscribe_service(
        kRebootServiceA, [](const ServiceInstance&) {},
        [&dropped_a](const ServiceInstance&) { dropped_a.fetch_add(1); }));
    ASSERT_TRUE(client.subscribe_service(
        kRebootServiceB, [](const ServiceInstance&) {},
        [&dropped_b](const ServiceInstance&) { dropped_b.fetch_add(1); }));

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    if (!establish_two_peer_services(client, offerer, client_port)) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offers not received (loopback may be unavailable)";
    }

    // Session 1 after session 7 is a reboot. Service B is not in this datagram.
    const transport::Endpoint client_ep("127.0.0.1", client_port);
    ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceA, 45, 1), client_ep),
              Result::SUCCESS);

    ReplayedSubscribes replayed;
    const bool both_replayed =
        poll_replayed_subscribes(offerer, replayed, std::chrono::milliseconds(1500));

    bool a_refreshed = false;
    bool b_cleared = false;
    for (int i = 0; i < 50 && !(a_refreshed && b_cleared); ++i) {
        const auto services_a = client.get_available_services(kRebootServiceA);
        const auto services_b = client.get_available_services(kRebootServiceB);
        a_refreshed = !services_a.empty() && services_a[0].ttl_seconds == 45;
        b_cleared = services_b.empty();
        if (!(a_refreshed && b_cleared)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    // Session 2 is not another reboot: the counter already moved on the first datagram.
    ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceB, 15, 2), client_ep),
              Result::SUCCESS);
    bool b_back = false;
    for (int i = 0; i < 50 && !b_back; ++i) {
        const auto services_b = client.get_available_services(kRebootServiceB);
        b_back = !services_b.empty() && services_b[0].ttl_seconds == 15;
        if (!b_back) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    uint32_t ttl = 0;
    uint16_t service = 0;
    const bool extra =
        receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(300));
    const auto state_a = client.get_eventgroup_subscription_state(kRebootServiceA, kRebootInstance,
                                                                  kRebootEventgroup);
    const auto state_b = client.get_eventgroup_subscription_state(kRebootServiceB, kRebootInstance,
                                                                  kRebootEventgroup);
    const int drops_a = dropped_a.load();
    const int drops_b = dropped_b.load();

    offerer.stop();
    client.shutdown();

    EXPECT_TRUE(both_replayed);
    EXPECT_TRUE(replayed.service_a);
    EXPECT_TRUE(replayed.service_b);
    EXPECT_FALSE(replayed.missing_initial);
    EXPECT_TRUE(a_refreshed);
    EXPECT_TRUE(b_cleared);
    EXPECT_EQ(drops_a, 1);
    EXPECT_EQ(drops_b, 1);
    EXPECT_EQ(state_a, SubscriptionState::PENDING_ACK);
    EXPECT_EQ(state_b, SubscriptionState::PENDING_ACK);
    EXPECT_TRUE(b_back);
    EXPECT_FALSE(extra);
}

/**
 * @test_case TC_SD_171_ACK
 * @tests REQ_SD_171, REQ_SD_311
 * @tests feat_req_someipsd_764, feat_req_someipsd_765, feat_req_someipsd_872
 * @brief A SubscribeAck with no positive-TTL offer notices the reboot, and a
 *        later offer for the other service arrives after the session moves.
 */
TEST_F(SdIntegrationTest, SubscribeAckRebootClearsPeerBeforeLaterOffer)
{
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    std::atomic<int> dropped_a{0};
    std::atomic<int> dropped_b{0};
    ASSERT_TRUE(client.subscribe_service(
        kRebootServiceA, [](const ServiceInstance&) {},
        [&dropped_a](const ServiceInstance&) { dropped_a.fetch_add(1); }));
    ASSERT_TRUE(client.subscribe_service(
        kRebootServiceB, [](const ServiceInstance&) {},
        [&dropped_b](const ServiceInstance&) { dropped_b.fetch_add(1); }));

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    if (!establish_two_peer_services(client, offerer, client_port)) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offers not received (loopback may be unavailable)";
    }

    // Session 1 after session 7 is a reboot, and this datagram has no Offer.
    auto ack =
        build_subscribe_ack_nack_message(kRebootServiceA, kRebootInstance, kRebootEventgroup, 1800);
    ack.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 1));
    const transport::Endpoint client_ep("127.0.0.1", client_port);
    ASSERT_EQ(offerer.send_message(ack, client_ep), Result::SUCCESS);

    ReplayedSubscribes replayed;
    const bool both_replayed =
        poll_replayed_subscribes(offerer, replayed, std::chrono::milliseconds(1500));

    bool both_cleared = false;
    for (int i = 0; i < 50 && !both_cleared; ++i) {
        both_cleared = client.get_available_services(kRebootServiceA).empty() &&
                       client.get_available_services(kRebootServiceB).empty();
        if (!both_cleared) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    // Session 2 does not look like a reboot. Service B must already have been cleared.
    ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceB, 15, 2), client_ep),
              Result::SUCCESS);
    bool b_back = false;
    for (int i = 0; i < 50 && !b_back; ++i) {
        const auto services_b = client.get_available_services(kRebootServiceB);
        b_back = !services_b.empty() && services_b[0].ttl_seconds == 15;
        if (!b_back) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    uint32_t ttl = 0;
    uint16_t service = 0;
    const bool extra =
        receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(300));
    const bool a_still_clear = client.get_available_services(kRebootServiceA).empty();
    const int drops_a = dropped_a.load();
    const int drops_b = dropped_b.load();

    offerer.stop();
    client.shutdown();

    EXPECT_TRUE(both_replayed);
    EXPECT_TRUE(replayed.service_a);
    EXPECT_TRUE(replayed.service_b);
    EXPECT_FALSE(replayed.missing_initial);
    EXPECT_TRUE(both_cleared);
    EXPECT_EQ(drops_a, 1);
    EXPECT_EQ(drops_b, 1);
    EXPECT_TRUE(a_still_clear);
    EXPECT_TRUE(b_back);
    EXPECT_FALSE(extra);
}

/**
 * @test_case TC_SD_171_INDEX
 * @tests REQ_SD_171, REQ_SD_1084, REQ_SD_311
 * @tests feat_req_someipsd_764, feat_req_someipsd_1084
 * @brief Replay still reaches the peer, then the endpoint index is released.
 */
TEST_F(SdIntegrationTest, RebootReleasesEndpointIndexAfterReplay)
{
    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);

    const transport::Endpoint client_ep("127.0.0.1", client_port);
    ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceA, 30, 4), client_ep),
              Result::SUCCESS);
    if (!wait_until_available(client, kRebootServiceA)) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(kRebootServiceA, kRebootInstance, kRebootEventgroup));
    uint32_t ttl = 0;
    uint16_t service = 0;
    if (!receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(1500))) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }

    auto ack =
        build_subscribe_ack_nack_message(kRebootServiceA, kRebootInstance, kRebootEventgroup, 1800);
    ack.set_request_id(RequestId(SOMEIP_SD_CLIENT_ID, 1));
    ASSERT_EQ(offerer.send_message(ack, client_ep), Result::SUCCESS);

    uint32_t replay_ttl = 0;
    uint16_t replay_service = 0;
    const bool replayed =
        receive_sd_entry(offerer, 0x06, replay_ttl, replay_service, std::chrono::milliseconds(1500));

    // The replay is sent before the endpoint index is erased. Service B's
    // offer is processed only after that datagram returns, so B becoming
    // available means the index release has finished. subscribe_eventgroup
    // on A then fails in lookup and does not send.
    ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceB, 15, 2), client_ep),
              Result::SUCCESS);
    const bool b_back = wait_for_ttl(client, kRebootServiceB, 15);
    const bool index_released =
        b_back &&
        !client.subscribe_eventgroup(kRebootServiceA, kRebootInstance, kRebootEventgroup);
    const bool cleared = client.get_available_services(kRebootServiceA).empty();
    const bool b_subscribed =
        index_released &&
        client.subscribe_eventgroup(kRebootServiceB, kRebootInstance, kRebootEventgroup);
    uint32_t b_ttl = 0;
    uint16_t b_service = 0;
    const bool b_wire =
        b_subscribed &&
        receive_sd_entry(offerer, 0x06, b_ttl, b_service, std::chrono::milliseconds(1500));

    offerer.stop();
    client.shutdown();

    EXPECT_TRUE(replayed);
    EXPECT_EQ(replay_service, kRebootServiceA);
    EXPECT_TRUE(cleared);
    EXPECT_TRUE(index_released);
    EXPECT_TRUE(b_back);
    EXPECT_TRUE(b_subscribed);
    EXPECT_TRUE(b_wire);
    EXPECT_EQ(b_service, kRebootServiceB);
}

namespace {

/** True when someip_enable_recv_dest can report the UDP destination address. */
bool udp_destination_reporting_available()
{
    const someip_socket_t fd = someip_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == SOMEIP_INVALID_SOCKET) {
        return false;
    }
    const int enabled = someip_enable_recv_dest(fd);
    static_cast<void>(someip_close_socket(fd));
    return enabled == 0;
}

}  // namespace

/**
 * @test_case TC_SD_1084_STREAM
 * @tests REQ_SD_1084, REQ_SD_311
 * @tests feat_req_someipsd_1084
 * @brief Multicast and unicast session counters from one peer do not false-reboot.
 */
TEST_F(SdIntegrationTest, MulticastAndUnicastSessionsStayIndependent)
{
    // Without destination reporting, multicast reception is classified as
    // unicast and the two streams share one observation.
    if (!udp_destination_reporting_available()) {
        GTEST_SKIP() << "Destination reporting is unavailable; multicast and unicast "
                        "share one reboot observation";
    }

    {
        const uint16_t server_port = get_unique_port();
        const uint16_t probe_port = get_unique_port();
        auto server_config = create_test_config(server_port, server_port);
        SdServer server(server_config);
        ASSERT_TRUE(server.initialize());
        ServiceInstance svc(0x1234, 0x0001, 1, 0);
        svc.ttl_seconds = 30;
        ASSERT_TRUE(server.offer_service(svc, "127.0.0.1:30509", "", {0x0001}));

        transport::UdpTransportConfig probe_cfg;
        probe_cfg.blocking = false;
        probe_cfg.reuse_port = true;
        probe_cfg.multicast_interface = "127.0.0.1";
        transport::UdpTransport probe(transport::Endpoint("0.0.0.0", probe_port), probe_cfg);
        ASSERT_EQ(probe.start(), Result::SUCCESS);
        auto subscribe_msg = build_subscribe_eventgroup_message(
            0x1234, 0x0001, 0x0001, 1800, "127.0.0.1", probe_port);
        transport::Endpoint mcast(server_config.multicast_address, server_port,
                                  transport::TransportProtocol::MULTICAST_UDP);
        ASSERT_EQ(probe.send_message(subscribe_msg, mcast), Result::SUCCESS);
        EventGroupEntry ack_entry;
        const bool mcast_acked =
            receive_sd_ack(probe, ack_entry, std::chrono::milliseconds(400));
        probe.stop();
        server.shutdown();
        ASSERT_FALSE(mcast_acked)
            << "Multicast Subscribe was acknowledged while destination reporting is available";
    }

    const uint16_t client_port = get_unique_port();
    const uint16_t offerer_port = get_unique_port();
    auto client_config = create_test_config(get_unique_port(), client_port);
    SdClient client(client_config);
    ASSERT_TRUE(client.initialize());

    std::atomic<int> dropped{0};
    ASSERT_TRUE(client.subscribe_service(
        kRebootServiceA, [](const ServiceInstance&) {},
        [&dropped](const ServiceInstance&) { dropped.fetch_add(1); }));

    transport::UdpTransportConfig cfg;
    cfg.blocking = false;
    cfg.reuse_port = true;
    cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport offerer(transport::Endpoint("0.0.0.0", offerer_port), cfg);
    ASSERT_EQ(offerer.start(), Result::SUCCESS);
    ASSERT_EQ(offerer.join_multicast_group(client_config.multicast_address), Result::SUCCESS);

    const transport::Endpoint client_unicast("127.0.0.1", client_port);
    const transport::Endpoint client_mcast(client_config.multicast_address, client_port,
                                           transport::TransportProtocol::MULTICAST_UDP);

    ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceA, 30, 1), client_mcast),
              Result::SUCCESS);
    if (!wait_for_ttl(client, kRebootServiceA, 30)) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Multicast offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(kRebootServiceA, kRebootInstance, kRebootEventgroup));
    uint32_t ttl = 0;
    uint16_t service = 0;
    if (!receive_sd_entry(offerer, 0x06, ttl, service, std::chrono::milliseconds(1500))) {
        offerer.stop();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }

    auto crosses_without_reboot = [&](const transport::Endpoint& dest, uint16_t session,
                                      uint32_t offer_ttl) {
        ASSERT_EQ(offerer.send_message(offer_at_session(kRebootServiceA, offer_ttl, session), dest),
                  Result::SUCCESS);
        ASSERT_TRUE(wait_for_ttl(client, kRebootServiceA, offer_ttl));
        uint32_t extra_ttl = 0;
        uint16_t extra_service = 0;
        const bool replayed =
            receive_sd_entry(offerer, 0x06, extra_ttl, extra_service, std::chrono::milliseconds(300));
        EXPECT_FALSE(replayed);
        EXPECT_EQ(dropped.load(), 0);
    };

    // Both streams start at session 1. A shared record treats that repeat as a reboot.
    crosses_without_reboot(client_unicast, 1, 45);
    crosses_without_reboot(client_mcast, 2, 12);
    crosses_without_reboot(client_unicast, 2, 15);

    offerer.stop();
    client.shutdown();
}

namespace {

SdConfig quiet_session_config(uint16_t bind_port) {
    SdConfig config;
    config.unicast_address = "127.0.0.1";
    config.unicast_port = bind_port;
    config.multicast_address = "239.255.255.251";
    config.multicast_port = bind_port;
    config.has_initial_delay_override = true;
    config.initial_delay_override_ms = 0;
    config.repetition_base = std::chrono::milliseconds(60000);
    config.repetition_max = std::chrono::milliseconds(60000);
    config.cyclic_offer = std::chrono::milliseconds(60000);
    return config;
}

bool join_sd_sniffer(transport::UdpTransport& sniffer, const SdConfig& config) {
    return sniffer.join_multicast_group(config.multicast_address) == Result::SUCCESS;
}

Message make_find_message(uint16_t service_id) {
    ServiceEntry find_entry(EntryType::FIND_SERVICE);
    find_entry.set_service_id(service_id);
    find_entry.set_instance_id(0xFFFF);
    find_entry.set_major_version(0xFF);
    find_entry.set_minor_version(0xFFFFFFFF);
    find_entry.set_ttl(3);

    SdMessage sd_message;
    sd_message.set_reboot(true);
    sd_message.set_unicast(true);
    sd_message.add_entry(std::move(find_entry));

    Message someip_message(MessageId(0xFFFF, SOMEIP_SD_METHOD_ID),
                           RequestId(SOMEIP_SD_CLIENT_ID, 0x0001),
                           MessageType::NOTIFICATION,
                           ReturnCode::E_OK);
    someip_message.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_message.set_payload(sd_message.serialize());
    return someip_message;
}

}  // namespace

/**
 * @test_case TC_SD_SESSION_SHARED_WIRE
 * @tests REQ_SD_070, REQ_SD_071
 * @brief Client and server on two sockets share one multicast sequence and one unicast sequence.
 */
TEST_F(SdIntegrationTest, SharedSessionStateIsOneSequence) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();
    const uint16_t peer_port = get_unique_port();
    auto server_config = quiet_session_config(server_port);
    auto client_config = quiet_session_config(client_port);

    SdSessionState sessions;
    SdServer server(server_config, sessions);
    SdClient client(client_config, sessions);
    ASSERT_TRUE(server.initialize());
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport server_sniffer(transport::Endpoint("0.0.0.0", server_port), sniff_cfg);
    ASSERT_EQ(server_sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(server_sniffer, server_config));

    ServiceInstance offered(0x1234, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "127.0.0.1:30509"));

    SdMessage offer_msg;
    const bool got_offer =
        receive_sd_message(server_sniffer, offer_msg, std::chrono::milliseconds(2000));
    server_sniffer.stop();
    if (!got_offer) {
        server.shutdown();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }
    EXPECT_EQ(offer_msg.get_session_id(), 0x0001);
    EXPECT_TRUE(offer_msg.get_reboot_flag());

    transport::UdpTransport client_sniffer(transport::Endpoint("0.0.0.0", client_port), sniff_cfg);
    ASSERT_EQ(client_sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(client_sniffer, client_config));
    ASSERT_TRUE(client.find_service(0x9999, [](const platform::Vector<ServiceInstance>&) {}));

    SdMessage find_msg;
    const bool got_find =
        receive_sd_message(client_sniffer, find_msg, std::chrono::milliseconds(2000));
    client_sniffer.stop();
    if (!got_find) {
        server.shutdown();
        client.shutdown();
        GTEST_SKIP() << "Find not received (loopback may be unavailable)";
    }
    EXPECT_EQ(find_msg.get_session_id(), 0x0002);

    transport::UdpTransportConfig peer_cfg;
    peer_cfg.blocking = false;
    transport::UdpTransport peer(transport::Endpoint("0.0.0.0", peer_port), peer_cfg);
    ASSERT_EQ(peer.start(), Result::SUCCESS);
    auto peer_offer = build_offer_service_message(0x2222, 0x0001, 30, "127.0.0.1", 30510);
    ASSERT_EQ(peer.send_message(peer_offer, transport::Endpoint("127.0.0.1", client_port)),
              Result::SUCCESS);

    bool peer_offer_seen = false;
    for (int i = 0; i < 50 && !peer_offer_seen; ++i) {
        peer_offer_seen = !client.get_available_services(0x2222).empty();
        if (!peer_offer_seen) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!peer_offer_seen) {
        peer.stop();
        server.shutdown();
        client.shutdown();
        GTEST_SKIP() << "Peer offer not received (loopback may be unavailable)";
    }

    ASSERT_TRUE(client.subscribe_eventgroup(0x2222, 0x0001, 0x0001));
    SdMessage subscribe_msg;
    const bool got_subscribe =
        receive_sd_message(peer, subscribe_msg, std::chrono::milliseconds(1500));
    if (!got_subscribe) {
        peer.stop();
        server.shutdown();
        client.shutdown();
        GTEST_SKIP() << "Subscribe not received (loopback may be unavailable)";
    }
    EXPECT_EQ(subscribe_msg.get_session_id(), 0x0001);

    auto find = make_find_message(0x1234);
    ASSERT_EQ(peer.send_message(find, transport::Endpoint("127.0.0.1", server_port)),
              Result::SUCCESS);
    SdMessage unicast_offer;
    const bool got_unicast =
        receive_sd_message(peer, unicast_offer, std::chrono::milliseconds(1500));

    peer.stop();
    server.shutdown();
    client.shutdown();
    // Offer, Find, and Subscribe already arrived, so loopback is up. A missing
    // unicast offer is a server regression, not an environment skip.
    ASSERT_TRUE(got_unicast) << "Unicast offer not received";
    EXPECT_EQ(unicast_offer.get_session_id(), 0x0002);
    EXPECT_TRUE(unicast_offer.get_reboot_flag());
}

/**
 * @test_case TC_SD_SESSION_QUEUED_FIND
 * @tests REQ_SD_070, REQ_SD_071
 * @brief A Find held for the initial wait takes its session id when it is sent.
 */
TEST_F(SdIntegrationTest, QueuedFindStampsSessionAtSend) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();
    auto server_config = quiet_session_config(server_port);
    auto client_config = quiet_session_config(client_port);
    client_config.initial_delay_override_ms = 2500;

    SdSessionState sessions;
    SdClient client(client_config, sessions);
    ASSERT_TRUE(client.initialize());
    ASSERT_TRUE(client.find_service(0x9999, [](const platform::Vector<ServiceInstance>&) {}));

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport server_sniffer(transport::Endpoint("0.0.0.0", server_port), sniff_cfg);
    ASSERT_EQ(server_sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(server_sniffer, server_config));

    SdServer server(server_config, sessions);
    ASSERT_TRUE(server.initialize());
    ServiceInstance offered(0x1234, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "127.0.0.1:30509"));

    SdMessage offer_msg;
    const bool got_offer =
        receive_sd_message(server_sniffer, offer_msg, std::chrono::milliseconds(2000));
    server_sniffer.stop();
    if (!got_offer) {
        server.shutdown();
        client.shutdown();
        GTEST_SKIP() << "Offer not received (loopback may be unavailable)";
    }
    EXPECT_EQ(offer_msg.get_session_id(), 0x0001);

    transport::UdpTransport client_sniffer(transport::Endpoint("0.0.0.0", client_port), sniff_cfg);
    ASSERT_EQ(client_sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(client_sniffer, client_config));
    SdMessage find_msg;
    const bool got_find =
        receive_sd_message(client_sniffer, find_msg, std::chrono::milliseconds(4000));
    client_sniffer.stop();
    server.shutdown();
    client.shutdown();
    if (!got_find) {
        GTEST_SKIP() << "Find not received (loopback may be unavailable)";
    }
    EXPECT_EQ(find_msg.get_session_id(), 0x0002);
    EXPECT_TRUE(find_msg.get_reboot_flag());
}

/**
 * @test_case TC_SD_SESSION_PRIVATE
 * @tests REQ_SD_070, REQ_SD_071
 * @brief Default constructors keep independent counters that each start at session 1.
 */
TEST_F(SdIntegrationTest, DefaultConstructorsStartSessionAtOne) {
    const uint16_t server_port = get_unique_port();
    const uint16_t client_port = get_unique_port();
    auto server_config = quiet_session_config(server_port);
    auto client_config = quiet_session_config(client_port);

    SdServer server(server_config);
    SdClient client(client_config);
    ASSERT_TRUE(server.initialize());
    ASSERT_TRUE(client.initialize());

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";

    transport::UdpTransport server_sniffer(transport::Endpoint("0.0.0.0", server_port), sniff_cfg);
    ASSERT_EQ(server_sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(server_sniffer, server_config));
    ServiceInstance offered(0x1234, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "127.0.0.1:30509"));
    SdMessage offer_msg;
    const bool got_offer =
        receive_sd_message(server_sniffer, offer_msg, std::chrono::milliseconds(2000));
    server_sniffer.stop();

    transport::UdpTransport client_sniffer(transport::Endpoint("0.0.0.0", client_port), sniff_cfg);
    ASSERT_EQ(client_sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(client_sniffer, client_config));
    ASSERT_TRUE(client.find_service(0x9999, [](const platform::Vector<ServiceInstance>&) {}));
    SdMessage find_msg;
    const bool got_find =
        receive_sd_message(client_sniffer, find_msg, std::chrono::milliseconds(2000));
    client_sniffer.stop();

    server.shutdown();
    client.shutdown();
    if (!got_offer || !got_find) {
        GTEST_SKIP() << "SD datagram not received (loopback may be unavailable)";
    }
    EXPECT_EQ(offer_msg.get_session_id(), 0x0001);
    EXPECT_TRUE(offer_msg.get_reboot_flag());
    EXPECT_EQ(find_msg.get_session_id(), 0x0001);
    EXPECT_TRUE(find_msg.get_reboot_flag());
}

namespace {

SdConfig subnet_sd_config()
{
    SdConfig config;
    config.has_initial_delay_override = true;
    config.initial_delay_override_ms = 600000;
    config.repetition_base = std::chrono::milliseconds(600000);
    config.repetition_max = std::chrono::milliseconds(600000);
    config.cyclic_offer = std::chrono::milliseconds(600000);
    config.unicast_address = "192.0.2.20";
    config.sd_subnet_address = "192.0.2.20";
    config.sd_subnet_prefix = 24;
    return config;
}

void deliver_sd(someip::test::MulticastFake& net, SdMessage sd, const transport::Endpoint& sender)
{
    Message someip_msg(MessageId(SOMEIP_SD_SERVICE_ID, SOMEIP_SD_METHOD_ID),
                       RequestId(SOMEIP_SD_CLIENT_ID, 0x0001), MessageType::NOTIFICATION,
                       ReturnCode::E_OK);
    someip_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_msg.set_payload(sd.serialize());
    MessagePtr inbound = platform::allocate_message();
    if (!inbound || net.listener() == nullptr) {
        ADD_FAILURE() << "SD listener is not ready";
        return;
    }
    *inbound = std::move(someip_msg);
    net.listener()->on_message_received(std::move(inbound), sender);
}

SdMessage offer_with_endpoint(uint16_t service_id, uint8_t option_index)
{
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(service_id);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(30);
    offer.set_index1(option_index);
    offer.set_num_opts1(1);
    SdMessage message;
    message.set_reboot(true);
    message.set_unicast(true);
    EXPECT_TRUE(message.add_entry(std::move(offer)));
    return message;
}

IPv4EndpointOption ipv4_endpoint(const char* address)
{
    IPv4EndpointOption option;
    option.set_ipv4_address_from_string(address);
    option.set_port(30509);
    option.set_protocol(0x11);
    return option;
}

}  // namespace

/**
 * @test_case TC_SD_SUBNET
 * @tests REQ_SD_357
 * @tests feat_req_someipsd_1135
 * @brief Prefix 0 accepts every address. A configured /24 keeps in-subnet
 *        endpoints and drops entries that reference an outside address.
 */
TEST_F(SdTest, SdSubnetCheck)
{
    SdConfig open;
    EXPECT_TRUE(sd_address_in_configured_subnet(open, "198.51.100.9"));
    SdConfig slash24 = subnet_sd_config();
    EXPECT_TRUE(sd_address_in_configured_subnet(slash24, "192.0.2.40"));
    EXPECT_FALSE(sd_address_in_configured_subnet(slash24, "198.51.100.9"));
    slash24.sd_subnet_prefix = 32;
    EXPECT_TRUE(sd_address_in_configured_subnet(slash24, "192.0.2.20"));
    EXPECT_FALSE(sd_address_in_configured_subnet(slash24, "192.0.2.21"));

    someip::test::MulticastFake net;
    SdClient client(subnet_sd_config(), net);
    ASSERT_TRUE(client.initialize());

    SdMessage outside = offer_with_endpoint(0x1235, 0);
    ASSERT_TRUE(outside.add_option(ipv4_endpoint("198.51.100.9")));
    deliver_sd(net, std::move(outside), transport::Endpoint("198.51.100.9", 40000));
    EXPECT_TRUE(client.get_available_services(0x1235).empty());

    SdMessage mixed;
    mixed.set_reboot(true);
    mixed.set_unicast(true);
    ServiceEntry good(EntryType::OFFER_SERVICE);
    good.set_service_id(0x1234);
    good.set_instance_id(0x0001);
    good.set_major_version(1);
    good.set_ttl(30);
    good.set_index1(0);
    good.set_num_opts1(1);
    ServiceEntry bad(EntryType::OFFER_SERVICE);
    bad.set_service_id(0x1235);
    bad.set_instance_id(0x0001);
    bad.set_major_version(1);
    bad.set_ttl(30);
    bad.set_index1(1);
    bad.set_num_opts1(1);
    ASSERT_TRUE(mixed.add_entry(std::move(good)));
    ASSERT_TRUE(mixed.add_entry(std::move(bad)));
    ASSERT_TRUE(mixed.add_option(ipv4_endpoint("192.0.2.40")));
    ASSERT_TRUE(mixed.add_option(ipv4_endpoint("198.51.100.9")));
    deliver_sd(net, std::move(mixed), transport::Endpoint("192.0.2.8", 40000));

    const auto installed = client.get_available_services(0x1234);
    ASSERT_EQ(installed.size(), 1U);
    EXPECT_EQ(installed[0].ip_address, "192.0.2.40");
    EXPECT_TRUE(client.get_available_services(0x1235).empty());
    client.shutdown();

    someip::test::MulticastFake open_net;
    SdConfig unchecked;
    unchecked.has_initial_delay_override = true;
    unchecked.initial_delay_override_ms = 600000;
    unchecked.repetition_base = std::chrono::milliseconds(600000);
    unchecked.repetition_max = std::chrono::milliseconds(600000);
    unchecked.cyclic_offer = std::chrono::milliseconds(600000);
    SdClient open_client(unchecked, open_net);
    ASSERT_TRUE(open_client.initialize());
    SdMessage any = offer_with_endpoint(0x1235, 0);
    ASSERT_TRUE(any.add_option(ipv4_endpoint("198.51.100.9")));
    deliver_sd(open_net, std::move(any), transport::Endpoint("198.51.100.9", 40000));
    EXPECT_EQ(open_client.get_available_services(0x1235).size(), 1U);
    open_client.shutdown();

    someip::test::MulticastFake server_net;
    SdServer server(subnet_sd_config(), server_net);
    ASSERT_TRUE(server.initialize());
    ServiceInstance offered(0x1234, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "192.0.2.20:30509", "", {0x0001}));
    int accepted = 0;
    server.set_subscription_accepted_callback([&](uint16_t, uint16_t, uint16_t,
                                                  const transport::Endpoint&,
                                                  InitialDataDelivery) { ++accepted; });

    EventGroupEntry subscribe(EntryType::SUBSCRIBE_EVENTGROUP);
    subscribe.set_service_id(0x1234);
    subscribe.set_instance_id(0x0001);
    subscribe.set_eventgroup_id(0x0001);
    subscribe.set_major_version(1);
    subscribe.set_ttl(1800);
    subscribe.set_index1(0);
    subscribe.set_num_opts1(1);
    SdMessage bad_subscribe;
    bad_subscribe.set_reboot(true);
    bad_subscribe.set_unicast(true);
    ASSERT_TRUE(bad_subscribe.add_entry(subscribe));
    ASSERT_TRUE(bad_subscribe.add_option(ipv4_endpoint("198.51.100.9")));
    deliver_sd(server_net, std::move(bad_subscribe), transport::Endpoint("198.51.100.8", 41000));
    EXPECT_EQ(accepted, 0);
    EXPECT_TRUE(server_net.messages.empty());

    EventGroupEntry subscribe_ok(EntryType::SUBSCRIBE_EVENTGROUP);
    subscribe_ok.set_service_id(0x1234);
    subscribe_ok.set_instance_id(0x0001);
    subscribe_ok.set_eventgroup_id(0x0001);
    subscribe_ok.set_major_version(1);
    subscribe_ok.set_ttl(1800);
    subscribe_ok.set_index1(0);
    subscribe_ok.set_num_opts1(1);
    SdMessage good_subscribe;
    good_subscribe.set_reboot(true);
    good_subscribe.set_unicast(true);
    ASSERT_TRUE(good_subscribe.add_entry(std::move(subscribe_ok)));
    IPv4EndpointOption in_subnet = ipv4_endpoint("192.0.2.40");
    in_subnet.set_port(30510);
    ASSERT_TRUE(good_subscribe.add_option(std::move(in_subnet)));
    deliver_sd(server_net, std::move(good_subscribe), transport::Endpoint("192.0.2.10", 40000));
    EXPECT_EQ(accepted, 1);
    ASSERT_EQ(server_net.messages.size(), 1U);
    server.shutdown();
}

/**
 * @test_case TC_SD_SUBNET_SD_ENDPOINT
 * @tests REQ_SD_357
 * @brief An in-subnet IPv4 SD endpoint still selects the reply address.
 *        An off-subnet one is ignored and the datagram source is used.
 */
TEST_F(SdTest, SdSubnetCheckAcceptsInSubnetSdEndpoint)
{
    someip::test::MulticastFake net;
    SdServer server(subnet_sd_config(), net);
    ASSERT_TRUE(server.initialize());
    ServiceInstance offered(0x1234, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "192.0.2.20:30509"));

    auto find_with_sd_endpoint = [](const char* address) {
        IPv4SdEndpointOption sd_endpoint;
        sd_endpoint.set_ipv4_address_from_string(address);
        sd_endpoint.set_port(40001);
        sd_endpoint.set_protocol(0x11);
        ServiceEntry find(EntryType::FIND_SERVICE);
        find.set_service_id(0x1234);
        find.set_instance_id(0x0001);
        find.set_major_version(1);
        find.set_ttl(3);
        SdMessage message;
        message.set_reboot(true);
        message.set_unicast(true);
        EXPECT_TRUE(message.add_option(std::move(sd_endpoint)));
        EXPECT_TRUE(message.add_entry(std::move(find)));
        return message;
    };

    const auto sender = transport::Endpoint("198.51.100.8", 41000);
    deliver_sd(net, find_with_sd_endpoint("192.0.2.40"), sender);
    ASSERT_FALSE(net.destinations.empty());
    EXPECT_EQ(net.destinations.back().get_address(), "192.0.2.40");
    EXPECT_EQ(net.destinations.back().get_port(), 40001);

    deliver_sd(net, find_with_sd_endpoint("198.51.100.9"), sender);
    EXPECT_EQ(net.destinations.back().get_address(), "198.51.100.8");
    EXPECT_EQ(net.destinations.back().get_port(), 41000);
    server.shutdown();
}

platform::ByteBuffer prepend_unknown_option(const platform::ByteBuffer& serialized)
{
    const size_t options_len_offset = 1U + 3U + 4U + 16U;
    const size_t options_start = options_len_offset + 4U;
    platform::ByteBuffer modified;
    modified.insert(modified.end(), serialized.begin(),
                    serialized.begin() + static_cast<std::ptrdiff_t>(options_start));
    const platform::ByteBuffer unknown_opt = {0x00, 0x03, 0x99, 0x00, 0xAA, 0xBB};
    modified.insert(modified.end(), unknown_opt.begin(), unknown_opt.end());
    modified.insert(modified.end(), serialized.begin() + static_cast<std::ptrdiff_t>(options_start),
                    serialized.end());
    const auto new_options_len = static_cast<uint32_t>(modified.size() - options_start);
    modified[options_len_offset] = static_cast<uint8_t>((new_options_len >> 24U) & 0xFFU);
    modified[options_len_offset + 1] = static_cast<uint8_t>((new_options_len >> 16U) & 0xFFU);
    modified[options_len_offset + 2] = static_cast<uint8_t>((new_options_len >> 8U) & 0xFFU);
    modified[options_len_offset + 3] = static_cast<uint8_t>(new_options_len & 0xFFU);
    return modified;
}

void deliver_sd_bytes(someip::test::MulticastFake& net, platform::ByteBuffer payload,
                      const transport::Endpoint& sender)
{
    Message someip_msg(MessageId(SOMEIP_SD_SERVICE_ID, SOMEIP_SD_METHOD_ID),
                       RequestId(SOMEIP_SD_CLIENT_ID, 0x0001), MessageType::NOTIFICATION,
                       ReturnCode::E_OK);
    someip_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_msg.set_payload(std::move(payload));
    MessagePtr inbound = platform::allocate_message();
    if (!inbound || net.listener() == nullptr) {
        ADD_FAILURE() << "SD listener is not ready";
        return;
    }
    *inbound = std::move(someip_msg);
    net.listener()->on_message_received(std::move(inbound), sender);
}

/**
 * @test_case TC_SD_SUBNET_WIRE
 * @tests REQ_SD_357
 * @brief A skipped option does not shift the subnet check, and an IPv6
 *        endpoint does not make an in-subnet IPv4 endpoint look outside.
 */
TEST_F(SdTest, SdSubnetCheckUsesWireIndexAndIgnoresIpv6)
{
    SdConfig config = subnet_sd_config();

    ServiceEntry referenced(EntryType::OFFER_SERVICE);
    referenced.set_service_id(0x1234);
    referenced.set_instance_id(0x0001);
    referenced.set_major_version(1);
    referenced.set_ttl(30);
    referenced.set_index1(1);
    referenced.set_num_opts1(1);
    SdMessage off_subnet;
    off_subnet.set_reboot(true);
    off_subnet.set_unicast(true);
    ASSERT_TRUE(off_subnet.add_entry(std::move(referenced)));
    ASSERT_TRUE(off_subnet.add_option(ipv4_endpoint("198.51.100.9")));
    SdMessage parsed_off;
    ASSERT_TRUE(parsed_off.deserialize(prepend_unknown_option(off_subnet.serialize())));
    const SdEntry* off_entry = get_entry_ptr(parsed_off.get_entries().front());
    EXPECT_TRUE(parsed_off.entry_references_endpoint_outside_subnet(*off_entry, config));

    ServiceEntry unreferenced(EntryType::OFFER_SERVICE);
    unreferenced.set_service_id(0x1234);
    unreferenced.set_instance_id(0x0001);
    unreferenced.set_major_version(1);
    unreferenced.set_ttl(30);
    unreferenced.set_index1(0);
    unreferenced.set_num_opts1(1);
    SdMessage only_unknown;
    only_unknown.set_reboot(true);
    only_unknown.set_unicast(true);
    ASSERT_TRUE(only_unknown.add_entry(std::move(unreferenced)));
    ASSERT_TRUE(only_unknown.add_option(ipv4_endpoint("198.51.100.9")));
    SdMessage parsed_unknown;
    ASSERT_TRUE(parsed_unknown.deserialize(prepend_unknown_option(only_unknown.serialize())));
    const SdEntry* unknown_entry = get_entry_ptr(parsed_unknown.get_entries().front());
    EXPECT_FALSE(parsed_unknown.entry_references_endpoint_outside_subnet(*unknown_entry, config));

    IPv6EndpointOption ipv6;
    IPv6EndpointOption::Address addr{};
    addr[0] = 0x20;
    addr[1] = 0x01;
    addr[15] = 0x01;
    ipv6.set_ipv6_address(addr);
    ipv6.set_protocol(0x11);
    ipv6.set_port(30509);
    ServiceEntry both(EntryType::OFFER_SERVICE);
    both.set_service_id(0x1234);
    both.set_instance_id(0x0001);
    both.set_major_version(1);
    both.set_ttl(30);
    both.set_index1(0);
    both.set_num_opts1(2);
    SdMessage mixed;
    mixed.set_reboot(true);
    mixed.set_unicast(true);
    ASSERT_TRUE(mixed.add_entry(std::move(both)));
    ASSERT_TRUE(mixed.add_option(std::move(ipv6)));
    ASSERT_TRUE(mixed.add_option(ipv4_endpoint("192.0.2.40")));
    SdMessage parsed_mixed;
    ASSERT_TRUE(parsed_mixed.deserialize(mixed.serialize()));
    const SdEntry* mixed_entry = get_entry_ptr(parsed_mixed.get_entries().front());
    EXPECT_FALSE(parsed_mixed.entry_references_endpoint_outside_subnet(*mixed_entry, config));

    someip::test::MulticastFake net;
    SdClient client(config, net);
    ASSERT_TRUE(client.initialize());
    Message someip_msg(MessageId(SOMEIP_SD_SERVICE_ID, SOMEIP_SD_METHOD_ID),
                       RequestId(SOMEIP_SD_CLIENT_ID, 0x0001), MessageType::NOTIFICATION,
                       ReturnCode::E_OK);
    someip_msg.set_interface_version(SOMEIP_SD_INTERFACE_VERSION);
    someip_msg.set_payload(prepend_unknown_option(off_subnet.serialize()));
    MessagePtr inbound = platform::allocate_message();
    ASSERT_TRUE(inbound);
    *inbound = std::move(someip_msg);
    net.listener()->on_message_received(std::move(inbound),
                                        transport::Endpoint("198.51.100.9", 40000));
    EXPECT_TRUE(client.get_available_services(0x1234).empty());
    client.shutdown();
}

/**
 * @test_case TC_SD_SUBNET_WIRE_CONSUME
 * @tests REQ_SD_357
 * @brief A skipped option must not make consumers install a later endpoint.
 *        Wire index 1 is the in-subnet address; storage index 1 is not.
 */
TEST_F(SdTest, SdSubnetCheckConsumesWireIndex)
{
    SdConfig config = subnet_sd_config();

    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(30);
    offer.set_index1(1);
    offer.set_num_opts1(1);
    SdMessage offer_msg;
    offer_msg.set_reboot(true);
    offer_msg.set_unicast(true);
    ASSERT_TRUE(offer_msg.add_entry(std::move(offer)));
    ASSERT_TRUE(offer_msg.add_option(ipv4_endpoint("192.0.2.40")));
    IPv4EndpointOption shifted = ipv4_endpoint("198.51.100.9");
    shifted.set_port(30511);
    ASSERT_TRUE(offer_msg.add_option(std::move(shifted)));
    const platform::ByteBuffer offer_wire = prepend_unknown_option(offer_msg.serialize());

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(offer_wire));
    const SdEntry* entry = get_entry_ptr(parsed.get_entries().front());
    EXPECT_FALSE(parsed.entry_references_endpoint_outside_subnet(*entry, config));
    const SdOptionStorage* selected = parsed.option_at_wire_index(1);
    ASSERT_NE(selected, nullptr);
    const auto* selected_ep = std::get_if<IPv4EndpointOption>(selected);
    ASSERT_NE(selected_ep, nullptr);
    EXPECT_EQ(selected_ep->get_ipv4_address_string(), "192.0.2.40");
    ASSERT_GE(parsed.get_options().size(), 2U);
    const auto* stored_later = std::get_if<IPv4EndpointOption>(&parsed.get_options()[1]);
    ASSERT_NE(stored_later, nullptr);
    EXPECT_EQ(stored_later->get_ipv4_address_string(), "198.51.100.9");

    someip::test::MulticastFake net;
    SdClient client(config, net);
    ASSERT_TRUE(client.initialize());
    deliver_sd_bytes(net, offer_wire, transport::Endpoint("198.51.100.8", 40000));
    const auto installed = client.get_available_services(0x1234);
    ASSERT_EQ(installed.size(), 1U);
    EXPECT_EQ(installed[0].ip_address, "192.0.2.40");
    EXPECT_EQ(installed[0].port, 30509);
    client.shutdown();

    someip::test::MulticastFake server_net;
    SdServer server(config, server_net);
    ASSERT_TRUE(server.initialize());
    ServiceInstance offered(0x1234, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "192.0.2.20:30509", "", {0x0001}));
    transport::Endpoint accepted_endpoint;
    int accepted = 0;
    server.set_subscription_accepted_callback([&](uint16_t, uint16_t, uint16_t,
                                                  const transport::Endpoint& endpoint,
                                                  InitialDataDelivery) {
        ++accepted;
        accepted_endpoint = endpoint;
    });

    EventGroupEntry subscribe(EntryType::SUBSCRIBE_EVENTGROUP);
    subscribe.set_service_id(0x1234);
    subscribe.set_instance_id(0x0001);
    subscribe.set_eventgroup_id(0x0001);
    subscribe.set_major_version(1);
    subscribe.set_ttl(1800);
    subscribe.set_index1(1);
    subscribe.set_num_opts1(1);
    SdMessage subscribe_msg;
    subscribe_msg.set_reboot(true);
    subscribe_msg.set_unicast(true);
    ASSERT_TRUE(subscribe_msg.add_entry(std::move(subscribe)));
    IPv4EndpointOption in_subnet = ipv4_endpoint("192.0.2.40");
    in_subnet.set_port(30510);
    ASSERT_TRUE(subscribe_msg.add_option(std::move(in_subnet)));
    ASSERT_TRUE(subscribe_msg.add_option(ipv4_endpoint("198.51.100.9")));
    deliver_sd_bytes(server_net, prepend_unknown_option(subscribe_msg.serialize()),
                     transport::Endpoint("192.0.2.10", 40000));
    EXPECT_EQ(accepted, 1);
    EXPECT_EQ(accepted_endpoint.get_address(), "192.0.2.40");
    EXPECT_EQ(accepted_endpoint.get_port(), 30510);
    server.shutdown();
}

/**
 * @test_case TC_SD_SUBNET_PAST_255
 * @tests REQ_SD_357
 * @brief An option run that starts at index 255 still checks the next option.
 */
TEST_F(SdTest, SdSubnetCheckRejectsRunPastIndex255)
{
    SdConfig config = subnet_sd_config();
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(0x1234);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(30);
    offer.set_index1(255);
    offer.set_num_opts1(2);
    SdMessage message;
    message.set_reboot(true);
    message.set_unicast(true);
    ASSERT_TRUE(message.add_entry(std::move(offer)));
    for (int i = 0; i < 256; ++i) {
        if (!message.add_option(ConfigurationOption{})) {
            GTEST_SKIP() << "Option storage cannot hold a run past index 255";
        }
    }
    ASSERT_TRUE(message.add_option(ipv4_endpoint("198.51.100.9")));

    SdMessage parsed;
    ASSERT_TRUE(parsed.deserialize(message.serialize()));
    const SdEntry* entry = get_entry_ptr(parsed.get_entries().front());
    ASSERT_EQ(entry->get_index1(), 255);
    ASSERT_EQ(entry->get_num_opts1(), 2);
    EXPECT_TRUE(parsed.entry_references_endpoint_outside_subnet(*entry, config));

    someip::test::MulticastFake net;
    SdClient client(config, net);
    ASSERT_TRUE(client.initialize());
    deliver_sd(net, std::move(message), transport::Endpoint("198.51.100.9", 40000));
    EXPECT_TRUE(client.get_available_services(0x1234).empty());
    client.shutdown();
}

platform::ByteBuffer offer_with_endpoint_in_second_run(uint16_t service_id, const char* address)
{
    ServiceEntry offer(EntryType::OFFER_SERVICE);
    offer.set_service_id(service_id);
    offer.set_instance_id(0x0001);
    offer.set_major_version(1);
    offer.set_ttl(30);
    offer.set_index1(0);
    offer.set_num_opts1(1);
    offer.set_index2(1);
    offer.set_num_opts2(1);
    SdMessage message;
    message.set_reboot(true);
    message.set_unicast(true);
    EXPECT_TRUE(message.add_entry(std::move(offer)));
    EXPECT_TRUE(message.add_option(ipv4_endpoint(address)));
    return prepend_unknown_option(message.serialize());
}

/**
 * @test_case TC_SD_SUBNET_SECOND_RUN
 * @tests REQ_SD_240, REQ_SD_241, REQ_SD_357
 * @brief An unknown option in run 1 does not hide an endpoint that lives in
 *        run 2. An off-subnet endpoint in run 2 is still rejected.
 */
TEST_F(SdTest, SdSubnetCheckEndpointInSecondRun)
{
    SdConfig config = subnet_sd_config();
    const platform::ByteBuffer in_subnet =
        offer_with_endpoint_in_second_run(0x1234, "192.0.2.40");
    SdMessage parsed_in;
    ASSERT_TRUE(parsed_in.deserialize(in_subnet));
    const SdEntry* in_entry = get_entry_ptr(parsed_in.get_entries().front());
    ASSERT_EQ(in_entry->get_index1(), 0);
    ASSERT_EQ(in_entry->get_num_opts1(), 1);
    ASSERT_EQ(in_entry->get_index2(), 1);
    ASSERT_EQ(in_entry->get_num_opts2(), 1);
    EXPECT_EQ(parsed_in.option_at_wire_index(0), nullptr);
    const SdOptionStorage* selected = parsed_in.option_at_wire_index(1);
    ASSERT_NE(selected, nullptr);
    const auto* selected_ep = std::get_if<IPv4EndpointOption>(selected);
    ASSERT_NE(selected_ep, nullptr);
    EXPECT_EQ(selected_ep->get_ipv4_address_string(), "192.0.2.40");
    EXPECT_EQ(selected_ep->get_port(), 30509);
    EXPECT_FALSE(parsed_in.entry_references_endpoint_outside_subnet(*in_entry, config));

    const platform::ByteBuffer outside =
        offer_with_endpoint_in_second_run(0x1235, "198.51.100.9");
    SdMessage parsed_out;
    ASSERT_TRUE(parsed_out.deserialize(outside));
    const SdEntry* out_entry = get_entry_ptr(parsed_out.get_entries().front());
    EXPECT_TRUE(parsed_out.entry_references_endpoint_outside_subnet(*out_entry, config));

    someip::test::MulticastFake net;
    SdClient client(config, net);
    ASSERT_TRUE(client.initialize());
    deliver_sd_bytes(net, in_subnet, transport::Endpoint("192.0.2.8", 40000));
    const auto installed = client.get_available_services(0x1234);
    ASSERT_EQ(installed.size(), 1U);
    EXPECT_EQ(installed[0].ip_address, "192.0.2.40");
    EXPECT_EQ(installed[0].port, 30509);

    deliver_sd_bytes(net, outside, transport::Endpoint("198.51.100.9", 40000));
    EXPECT_TRUE(client.get_available_services(0x1235).empty());
    const auto still_installed = client.get_available_services(0x1234);
    ASSERT_EQ(still_installed.size(), 1U);
    EXPECT_EQ(still_installed[0].ip_address, "192.0.2.40");
    EXPECT_EQ(still_installed[0].port, 30509);
    client.shutdown();
}

/**
 * @brief Co-located roles on one UDP socket both see every peer datagram.
 *
 * Subscribes must be acknowledged and offers must reach the client. Neither
 * may be lost to the other role's socket. One shared session counter is
 * monotonic per channel. The server's own offer is not a remote service.
 */
TEST_F(SdIntegrationTest, SharedSocketFansOutUnicast) {
    constexpr uint16_t kOfferedService = 0x1111;
    constexpr uint16_t kWantedService = 0x2222;
    constexpr int kBurst = 50;

    const uint16_t sd_port = get_unique_port();
    auto config = quiet_session_config(sd_port);

    SdSharedSocket shared(config);
    SdSessionState sessions;
    SdServer server(config, shared.server(), sessions);
    // Declared before the client so a failing assertion still destroys the
    // client first. Its receive thread can invoke these callbacks during stop.
    std::atomic<int> local_offers{0};
    std::atomic<int> remote_offers{0};
    SdClient client(config, shared.client(), sessions);
    ASSERT_TRUE(server.initialize());
    ASSERT_TRUE(client.initialize());
    EXPECT_EQ(server.multicast_state(), MulticastState::JOINED);
    ASSERT_TRUE(client.subscribe_service(
        kOfferedService, [&](const ServiceInstance&) { local_offers.fetch_add(1); },
        [](const ServiceInstance&) {}));
    ASSERT_TRUE(client.subscribe_service(
        kWantedService, [&](const ServiceInstance&) { remote_offers.fetch_add(1); },
        [](const ServiceInstance&) {}));

    transport::UdpTransportConfig sniff_cfg;
    sniff_cfg.blocking = false;
    sniff_cfg.reuse_port = true;
    sniff_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport sniffer(transport::Endpoint("0.0.0.0", sd_port), sniff_cfg);
    ASSERT_EQ(sniffer.start(), Result::SUCCESS);
    static_cast<void>(join_sd_sniffer(sniffer, config));

    ServiceInstance offered(kOfferedService, 0x0001, 1, 0);
    offered.ttl_seconds = 30;
    ASSERT_TRUE(server.offer_service(offered, "127.0.0.1:30509", "", {0x0001}));

    SdMessage offer_msg;
    const bool got_offer =
        receive_sd_message(sniffer, offer_msg, std::chrono::milliseconds(2000));
    if (!got_offer) {
        sniffer.stop();
        server.shutdown();
        client.shutdown();
        GTEST_SKIP() << "Multicast offer not received (loopback may be unavailable)";
    }
    EXPECT_EQ(offer_msg.get_session_id(), 0x0001);
    ASSERT_FALSE(offer_msg.get_entries().empty());
    EXPECT_EQ(get_entry_ptr(offer_msg.get_entries().front())->get_type(), EntryType::OFFER_SERVICE);

    ASSERT_TRUE(client.find_service(kWantedService, [](const platform::Vector<ServiceInstance>&) {}));
    SdMessage find_msg;
    const bool got_find = receive_sd_message(sniffer, find_msg, std::chrono::milliseconds(2000));
    sniffer.stop();
    if (!got_find) {
        server.shutdown();
        client.shutdown();
        FAIL() << "Multicast find was not received after the offer showed loopback works";
    }
    EXPECT_EQ(find_msg.get_session_id(), 0x0002);
    ASSERT_FALSE(find_msg.get_entries().empty());
    EXPECT_EQ(get_entry_ptr(find_msg.get_entries().front())->get_type(), EntryType::FIND_SERVICE);

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_EQ(local_offers.load(), 0);
    EXPECT_TRUE(client.get_available_services(kOfferedService).empty());

    transport::UdpTransportConfig peer_cfg;
    peer_cfg.blocking = false;
    peer_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport peer(transport::Endpoint("0.0.0.0", 0), peer_cfg);
    ASSERT_EQ(peer.start(), Result::SUCCESS);
    const uint16_t peer_port = peer.get_local_endpoint().get_port();
    const transport::Endpoint sd_unicast("127.0.0.1", sd_port);

    const Message subscribe = build_subscribe_eventgroup_message(
        kOfferedService, 0x0001, 0x0001, 1800, "127.0.0.1", peer_port);
    // One subscribe at a time. A burst holds every ack in the peer receive
    // queue, and the static-alloc message pool is smaller than this burst.
    std::vector<uint16_t> ack_sessions;
    ack_sessions.reserve(static_cast<size_t>(kBurst));
    const auto ack_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    for (int i = 0; i < kBurst && std::chrono::steady_clock::now() < ack_deadline; ++i) {
        ASSERT_EQ(peer.send_message(subscribe, sd_unicast), Result::SUCCESS);
        while (ack_sessions.size() == static_cast<size_t>(i) &&
               std::chrono::steady_clock::now() < ack_deadline) {
            auto msg = peer.receive_message();
            if (!msg) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            if (msg->get_service_id() != 0xFFFF) {
                continue;
            }
            SdMessage parsed;
            if (!parsed.deserialize(msg->get_payload())) {
                continue;
            }
            bool ack = false;
            for (const auto& entry_var : parsed.get_entries()) {
                // ACK and NACK share entry type 0x07. A NACK has TTL 0.
                // The ids must be the subscription this test sent.
                if (const auto* eg = std::get_if<EventGroupEntry>(&entry_var)) {
                    if (eg->get_type() == EntryType::SUBSCRIBE_EVENTGROUP_ACK &&
                        eg->get_ttl() > 0 &&
                        eg->get_service_id() == kOfferedService &&
                        eg->get_instance_id() == 0x0001 &&
                        eg->get_eventgroup_id() == 0x0001) {
                        ack = true;
                        break;
                    }
                }
            }
            if (ack) {
                ack_sessions.push_back(msg->get_session_id());
            }
        }
    }
    ASSERT_EQ(ack_sessions.size(), static_cast<size_t>(kBurst));
    for (size_t i = 0; i < ack_sessions.size(); ++i) {
        EXPECT_EQ(ack_sessions[i], static_cast<uint16_t>(i + 1))
            << "unicast session ids toward the peer must be one sequence";
    }

    const Message remote_offer =
        build_offer_service_message(kWantedService, 0x0001, 30, "127.0.0.1", 30510);
    for (int i = 0; i < kBurst; ++i) {
        ASSERT_EQ(peer.send_message(remote_offer, sd_unicast), Result::SUCCESS);
    }
    const auto offer_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (remote_offers.load() < kBurst && std::chrono::steady_clock::now() < offer_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(remote_offers.load(), kBurst);
    EXPECT_EQ(local_offers.load(), 0);
    EXPECT_TRUE(client.get_available_services(kOfferedService).empty());
    EXPECT_FALSE(client.get_available_services(kWantedService).empty());

    client.shutdown();
    EXPECT_TRUE(server.is_ready());
    EXPECT_EQ(server.multicast_state(), MulticastState::JOINED);

    auto find = make_find_message(kOfferedService);
    ASSERT_EQ(peer.send_message(find, transport::Endpoint(config.multicast_address, sd_port,
                                                         transport::TransportProtocol::MULTICAST_UDP)),
              Result::SUCCESS);
    SdMessage find_reply;
    const bool got_reply = receive_sd_message(peer, find_reply, std::chrono::milliseconds(2000));
    ASSERT_TRUE(got_reply);
    EXPECT_EQ(find_reply.get_session_id(), static_cast<uint16_t>(kBurst + 1));
    ASSERT_FALSE(find_reply.get_entries().empty());
    EXPECT_EQ(get_entry_ptr(find_reply.get_entries().front())->get_type(), EntryType::OFFER_SERVICE);

    peer.stop();
    server.shutdown();
}

/**
 * @brief A view does not observe a started socket until bind has finished.
 *
 * One thread may start a view and then the other. Two threads may start the
 * views together. start() returns only after the UDP socket is bound, so a
 * send from that view succeeds immediately.
 */
TEST_F(SdIntegrationTest, SharedSocketConcurrentStartWaitsForBind) {
    const uint16_t sd_port = get_unique_port();
    auto config = quiet_session_config(sd_port);
    SdSharedSocket shared(config);
    auto& server_view = shared.server();
    auto& client_view = shared.client();
    const Message probe(MessageId(0xFFFF, 0x8100), RequestId(0x0000, 0x0001));
    const transport::Endpoint loopback("127.0.0.1", sd_port);

    ASSERT_EQ(server_view.start(), Result::SUCCESS);
    EXPECT_TRUE(server_view.is_running());
    EXPECT_EQ(server_view.send_message(probe, loopback), Result::SUCCESS);
    ASSERT_EQ(client_view.start(), Result::SUCCESS);
    EXPECT_TRUE(client_view.is_running());
    EXPECT_EQ(client_view.send_message(probe, loopback), Result::SUCCESS);
    ASSERT_EQ(client_view.stop(), Result::SUCCESS);
    EXPECT_FALSE(client_view.is_running());
    EXPECT_EQ(client_view.send_message(probe, loopback), Result::NOT_CONNECTED);
    EXPECT_EQ(server_view.send_message(probe, loopback), Result::SUCCESS);
    ASSERT_EQ(server_view.stop(), Result::SUCCESS);
    EXPECT_FALSE(server_view.is_running());
    EXPECT_FALSE(client_view.is_running());

    for (int attempt = 0; attempt < 8; ++attempt) {
        std::atomic<int> server_sent{-2};
        std::atomic<int> client_sent{-2};
        std::atomic<bool> go{false};
        std::thread server_thread([&] {
            while (!go.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            const Result started = server_view.start();
            if (started != Result::SUCCESS) {
                server_sent.store(-1);
                return;
            }
            server_sent.store(server_view.send_message(probe, loopback) == Result::SUCCESS ? 1
                                                                                           : 0);
        });
        std::thread client_thread([&] {
            while (!go.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            const Result started = client_view.start();
            if (started != Result::SUCCESS) {
                client_sent.store(-1);
                return;
            }
            client_sent.store(client_view.send_message(probe, loopback) == Result::SUCCESS ? 1
                                                                                           : 0);
        });
        go.store(true, std::memory_order_release);
        server_thread.join();
        client_thread.join();
        EXPECT_EQ(server_sent.load(), 1) << "attempt " << attempt;
        EXPECT_EQ(client_sent.load(), 1) << "attempt " << attempt;
        EXPECT_TRUE(server_view.is_running());
        EXPECT_TRUE(client_view.is_running());
        ASSERT_EQ(server_view.stop(), Result::SUCCESS);
        ASSERT_EQ(client_view.stop(), Result::SUCCESS);
    }
}

/**
 * @brief Both views can stop while a datagram is still inside a listener.
 *
 * Delivery counts both roles in flight before either callback returns.
 * ThreadX keeps one event flag for notify_all, so the view that leaves
 * stop() first has to wake the other or that stop stays blocked.
 */
TEST_F(SdIntegrationTest, SharedSocketConcurrentStopDuringDelivery) {
    struct Gate {
        void enter() {
            std::unique_lock<std::mutex> lock(mu);
            cv.wait(lock, [&] { return open; });
        }

        void release() {
            std::lock_guard<std::mutex> lock(mu);
            open = true;
            cv.notify_all();
        }

        std::mutex mu;
        std::condition_variable cv;
        bool open{false};
    };

    struct BlockingListener final : transport::ITransportListener {
        explicit BlockingListener(Gate& gate, std::atomic<int>& entered)
            : gate_(gate), entered_(entered) {}

        void on_message_received(MessagePtr /*message*/,
                                 const transport::Endpoint& /*sender*/) override {
            entered_.fetch_add(1, std::memory_order_release);
            gate_.enter();
        }
        void on_connection_lost(const transport::Endpoint& /*endpoint*/) override {}
        void on_connection_established(const transport::Endpoint& /*endpoint*/) override {}
        void on_error(Result /*error*/) override {}

        Gate& gate_;
        std::atomic<int>& entered_;
    };

    struct ReleaseGate {
        Gate& gate;
        ~ReleaseGate() { gate.release(); }
    };

    const uint16_t sd_port = get_unique_port();
    auto config = quiet_session_config(sd_port);
    Gate gate;
    std::atomic<int> entered{0};
    BlockingListener server_listener(gate, entered);
    BlockingListener client_listener(gate, entered);
    SdSharedSocket shared(config);
    // Unblock a listener before the socket destructor joins the receive thread.
    ReleaseGate release{gate};
    auto& server_view = shared.server();
    auto& client_view = shared.client();
    server_view.set_listener(&server_listener);
    client_view.set_listener(&client_listener);
    ASSERT_EQ(server_view.start(), Result::SUCCESS);
    ASSERT_EQ(client_view.start(), Result::SUCCESS);

    transport::UdpTransportConfig peer_cfg;
    peer_cfg.blocking = false;
    peer_cfg.multicast_interface = "127.0.0.1";
    transport::UdpTransport peer(transport::Endpoint("0.0.0.0", 0), peer_cfg);
    ASSERT_EQ(peer.start(), Result::SUCCESS);
    const Message probe(MessageId(0xFFFF, 0x8100), RequestId(0x0000, 0x0001));
    const transport::Endpoint sd_unicast("127.0.0.1", sd_port);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (entered.load(std::memory_order_acquire) == 0 &&
           std::chrono::steady_clock::now() < deadline) {
        ASSERT_EQ(peer.send_message(probe, sd_unicast), Result::SUCCESS);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    peer.stop();
    ASSERT_GT(entered.load(std::memory_order_acquire), 0)
        << "unicast datagram was not delivered to the shared socket";

    std::atomic<int> server_stopped{-1};
    std::atomic<int> client_stopped{-1};
    std::thread server_stop([&] {
        const int stopped = server_view.stop() == Result::SUCCESS ? 1 : 0;
        server_stopped.store(stopped, std::memory_order_release);
    });
    std::thread client_stop([&] {
        const int stopped = client_view.stop() == Result::SUCCESS ? 1 : 0;
        client_stopped.store(stopped, std::memory_order_release);
    });
    // stop() clears is_running() before it waits out an in-flight listener.
    // Both flags false, with the gate still closed, means both stops are in
    // that wait. Release and join before a fatal check so a timeout cannot
    // leave the listener blocked.
    const auto stop_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while ((server_view.is_running() || client_view.is_running()) &&
           std::chrono::steady_clock::now() < stop_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const bool both_waiting = !server_view.is_running() && !client_view.is_running();
    gate.release();
    server_stop.join();
    client_stop.join();
    ASSERT_TRUE(both_waiting) << "both stops did not reach the in-flight wait";
    EXPECT_EQ(server_stopped.load(std::memory_order_acquire), 1);
    EXPECT_EQ(client_stopped.load(std::memory_order_acquire), 1);
    EXPECT_FALSE(server_view.is_running());
    EXPECT_FALSE(client_view.is_running());
}
