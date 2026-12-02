# Test executables (GTest is fetched in main CMakeLists.txt)
if(BUILD_TESTS)
    add_executable(test_serialization test_serialization.cpp)
    target_link_libraries(test_serialization someip-serialization gtest_main)

    add_executable(test_message test_message.cpp)
    target_link_libraries(test_message someip-serialization gtest_main)

    # Session manager tests (core functionality is implemented)
    add_executable(test_session_manager test_session_manager.cpp)
    target_link_libraries(test_session_manager someip-core gtest_main)

    # Endpoint tests
    add_executable(test_endpoint test_endpoint.cpp)
    target_link_libraries(test_endpoint someip-transport gtest_main)

    # RPC tests
    add_executable(test_rpc test_rpc.cpp)
    target_link_libraries(test_rpc someip-rpc gtest_main)

    add_executable(test_transport_injection test_transport_injection.cpp)
    target_link_libraries(test_transport_injection opensomeip gtest_main)
    add_test(NAME TransportInjectionTest COMMAND test_transport_injection)

    add_executable(test_sd_injection test_sd_injection.cpp)
    target_link_libraries(test_sd_injection opensomeip gtest_main)
    add_test(NAME SdInjectionTest COMMAND test_sd_injection)
    set_tests_properties(TransportInjectionTest PROPERTIES TIMEOUT 30)

    add_executable(test_subscriber_dispatch test_subscriber_dispatch.cpp)
    target_link_libraries(test_subscriber_dispatch opensomeip gtest_main)
    add_test(NAME SubscriberDispatchTest COMMAND test_subscriber_dispatch)
    set_tests_properties(SubscriberDispatchTest PROPERTIES TIMEOUT 60)

    add_executable(test_rpc_sync_lifetime test_rpc_sync_lifetime.cpp)
    target_link_libraries(test_rpc_sync_lifetime opensomeip gtest_main)
    add_test(NAME RpcSyncLifetimeTest COMMAND test_rpc_sync_lifetime)
    set_tests_properties(RpcSyncLifetimeTest PROPERTIES TIMEOUT 60)

    add_executable(test_facade_teardown test_facade_teardown.cpp)
    target_link_libraries(test_facade_teardown opensomeip gtest_main)
    add_test(NAME FacadeTeardownTest COMMAND test_facade_teardown)
    set_tests_properties(FacadeTeardownTest PROPERTIES TIMEOUT 60)

# SD tests
add_executable(test_sd test_sd.cpp)
target_link_libraries(test_sd someip-sd gtest_main)

add_executable(test_sd_offer_find_session test_sd_offer_find_session.cpp)
target_link_libraries(test_sd_offer_find_session someip-sd gtest_main)

# Events tests
add_executable(test_events test_events.cpp)
target_link_libraries(test_events someip-events gtest_main)

# Eventgroup multicast threshold: raw sockets count datagrams.
add_executable(test_eventgroup_multicast test_eventgroup_multicast.cpp)
target_link_libraries(test_eventgroup_multicast someip-events gtest_main)

# TCP Transport tests
add_executable(test_tcp_transport test_tcp_transport.cpp)
target_link_libraries(test_tcp_transport someip-transport gtest_main)

# UDP Transport tests
add_executable(test_udp_transport test_udp_transport.cpp)
target_link_libraries(test_udp_transport someip-transport gtest_main)

add_executable(test_service_demux test_service_demux.cpp)
target_link_libraries(test_service_demux opensomeip gtest_main)
add_test(NAME ServiceDemuxTest COMMAND test_service_demux)

# Multicast membership retry state machine (header-only helper)
add_executable(test_multicast_membership test_multicast_membership.cpp)
target_link_libraries(test_multicast_membership someip-sd gtest_main)

# Event-driven UDP transport tests (mock adapter, no real sockets)
add_executable(test_event_driven_udp_transport test_event_driven_udp_transport.cpp)
target_link_libraries(test_event_driven_udp_transport someip-transport gtest_main)

# Event-driven TCP transport tests (mock adapter, no real sockets)
add_executable(test_event_driven_tcp_transport test_event_driven_tcp_transport.cpp)
target_link_libraries(test_event_driven_tcp_transport someip-transport gtest_main)

# TP tests
add_executable(test_tp test_tp.cpp)
target_link_libraries(test_tp someip-tp gtest_main)

# E2E tests
add_executable(test_e2e test_e2e.cpp)
target_link_libraries(test_e2e someip-core gtest_main)

    add_executable(test_platform_threading test_platform_threading.cpp)
    target_link_libraries(test_platform_threading someip-core gtest_main)

    # Winsock init for tests that use sockets (WSAStartup before main)
    if(WIN32)
        set(_SOCKET_TESTS
            test_platform_threading test_udp_transport test_tcp_transport
            test_rpc test_sd test_sd_offer_find_session test_events test_eventgroup_multicast
            test_transport_injection test_sd_injection test_subscriber_dispatch
            test_facade_teardown test_rpc_sync_lifetime test_service_demux)
        foreach(_t ${_SOCKET_TESTS})
            target_sources(${_t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/winsock_init.cpp)
        endforeach()
    endif()

    # ---- PAL Conformance Tests (mock RTOS backends) ----
    #
    # Each test compiles the PAL backend (thread_impl.h, memory_impl.h) against
    # mock RTOS headers instead of the real RTOS SDK.  Core sources (message.cpp
    # etc.) are compiled directly so the mock include paths take full precedence.
    # Skipped on Windows: mock headers rely on POSIX arpa/inet.h.

    if(NOT WIN32)
        set(PAL_MOCK_CORE_SOURCES
            ${CMAKE_SOURCE_DIR}/src/someip/message.cpp
            ${CMAKE_SOURCE_DIR}/src/someip/types.cpp
            ${CMAKE_SOURCE_DIR}/src/common/result.cpp
            ${CMAKE_SOURCE_DIR}/src/e2e/e2e_header.cpp
            ${CMAKE_SOURCE_DIR}/src/e2e/e2e_crc.cpp
        )

        find_package(Threads REQUIRED)

        function(add_pal_mock_test TEST_NAME SOURCE_FILE MOCK_DIR BACKEND_DIR)
            add_executable(${TEST_NAME} ${SOURCE_FILE} ${PAL_MOCK_CORE_SOURCES})
            target_include_directories(${TEST_NAME} BEFORE PRIVATE
                ${MOCK_DIR}
                ${CMAKE_SOURCE_DIR}/include
                ${CMAKE_SOURCE_DIR}/include/platform/dynamic
                ${BACKEND_DIR}
            )
            target_link_libraries(${TEST_NAME} PRIVATE gtest_main Threads::Threads)
            target_compile_features(${TEST_NAME} PRIVATE cxx_std_17)
            add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
        endfunction()

        # FreeRTOS PAL via mock (byteorder_impl.h/net_impl.h in mock dir)
        add_pal_mock_test(test_pal_freertos_mock
            test_pal_freertos_mock.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/mocks/freertos
            ${CMAKE_SOURCE_DIR}/include/platform/freertos
        )

        add_executable(test_freertos_sleep test_freertos_sleep.cpp)
        target_include_directories(test_freertos_sleep BEFORE PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/mocks/freertos
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/include/platform/dynamic
            ${CMAKE_SOURCE_DIR}/include/platform/freertos)
        target_compile_definitions(test_freertos_sleep PRIVATE configTICK_RATE_HZ=100)
        target_link_libraries(test_freertos_sleep PRIVATE gtest_main Threads::Threads)
        add_test(NAME FreeRtosSleepTest COMMAND test_freertos_sleep)

        foreach(tick_bits 16 32)
            foreach(tick_rate 100 128)
                set(sleep_target test_freertos_sleep_${tick_bits}_${tick_rate})
                add_executable(${sleep_target} test_freertos_sleep_chunks.cpp)
                target_include_directories(${sleep_target} BEFORE PRIVATE
                    ${CMAKE_CURRENT_SOURCE_DIR}/mocks/freertos
                    ${CMAKE_SOURCE_DIR}/include
                    ${CMAKE_SOURCE_DIR}/include/platform/dynamic
                    ${CMAKE_SOURCE_DIR}/include/platform/freertos)
                target_compile_definitions(${sleep_target} PRIVATE
                    configTICK_RATE_HZ=${tick_rate}
                    configUSE_16_BIT_TICKS=$<STREQUAL:${tick_bits},16>
                    SOMEIP_FREERTOS_CAPTURE_DELAYS)
                target_link_libraries(${sleep_target} PRIVATE gtest_main Threads::Threads)
                add_test(NAME FreeRtosSleepChunks${tick_bits}_${tick_rate} COMMAND ${sleep_target})
                set_tests_properties(FreeRtosSleepChunks${tick_bits}_${tick_rate} PROPERTIES TIMEOUT 10)
            endforeach()
        endforeach()

        # ThreadX PAL via mock
        add_pal_mock_test(test_pal_threadx_mock
            test_pal_threadx_mock.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/mocks/threadx
            ${CMAKE_SOURCE_DIR}/include/platform/threadx
        )

        # Zephyr PAL via mock (mock dir shadows byteorder_impl.h/net_impl.h)
        add_pal_mock_test(test_pal_zephyr_mock
            test_pal_zephyr_mock.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/mocks/zephyr
            ${CMAKE_SOURCE_DIR}/include/platform/zephyr
        )

        # S-CORE PAL via fake baselibs headers. The mock dir is first and does
        # not replace include/platform/score/net_impl.h.
        add_pal_mock_test(test_pal_score_mock
            test_pal_score_mock.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/mocks/score
            ${CMAKE_SOURCE_DIR}/include/platform/score
        )
    endif()

    # ---- Static Allocation Tests ----
    if(SOMEIP_USE_STATIC_ALLOC)
        add_executable(test_buffer_pool test_buffer_pool.cpp)
        target_link_libraries(test_buffer_pool opensomeip gtest_main)
        add_test(NAME BufferPoolTest COMMAND test_buffer_pool)

        add_executable(test_static_message_pool test_static_message_pool.cpp)
        target_link_libraries(test_static_message_pool opensomeip gtest_main)
        add_test(NAME StaticMessagePoolTest COMMAND test_static_message_pool)

        add_executable(test_platform_containers test_platform_containers.cpp)
        target_link_libraries(test_platform_containers opensomeip gtest_main)
        add_test(NAME PlatformContainersTest COMMAND test_platform_containers)

        add_executable(test_etl_error_handler test_etl_error_handler.cpp)
        target_link_libraries(test_etl_error_handler opensomeip gtest_main)
        add_test(NAME EtlErrorHandlerTest COMMAND test_etl_error_handler)

        set_tests_properties(
            BufferPoolTest StaticMessagePoolTest
            PlatformContainersTest EtlErrorHandlerTest
            PROPERTIES TIMEOUT 30)

        # Malloc trap integration tests — host-only (requires dlsym/dlfcn.h)
        if(TARGET someip_malloc_trap)
            add_executable(test_static_alloc_integration test_static_alloc_integration.cpp
                $<TARGET_OBJECTS:someip_malloc_trap>)
            target_link_libraries(test_static_alloc_integration opensomeip gtest_main)
            add_test(NAME StaticAllocIntegrationTest COMMAND test_static_alloc_integration)
            set_tests_properties(StaticAllocIntegrationTest PROPERTIES TIMEOUT 30)
        endif()

        # PAL conformance for the static-alloc backend.
        # Uses real static pools (memory.cpp, buffer_pool.cpp) + POSIX threading.
        if(NOT WIN32)
            add_executable(test_pal_static_alloc_mock
                test_pal_static_alloc_mock.cpp
                ${PAL_MOCK_CORE_SOURCES}
                ${CMAKE_SOURCE_DIR}/src/platform/static/memory.cpp
                ${CMAKE_SOURCE_DIR}/src/platform/static/buffer_pool.cpp
                ${CMAKE_SOURCE_DIR}/src/platform/static/etl_error_handler.cpp
            )
            target_include_directories(test_pal_static_alloc_mock BEFORE PRIVATE
                ${CMAKE_SOURCE_DIR}/include
                ${CMAKE_SOURCE_DIR}/include/platform/static
                ${CMAKE_SOURCE_DIR}/include/platform/posix
            )
            target_link_libraries(test_pal_static_alloc_mock PRIVATE
                gtest_main Threads::Threads etl::etl)
            target_compile_features(test_pal_static_alloc_mock PRIVATE cxx_std_17)
            # DestructorWithoutJoinSafe expects non-terminating destruction,
            # but the POSIX Thread correctly calls std::terminate per
            # REQ_PAL_THREAD_DTOR_E01. Exclude it from this target.
            add_test(NAME test_pal_static_alloc_mock COMMAND test_pal_static_alloc_mock
                --gtest_filter=-ThreadConformance.DestructorWithoutJoinSafe)
            set_tests_properties(test_pal_static_alloc_mock PROPERTIES TIMEOUT 30)
        endif()
    endif()

    # ---- C API Tests ----
    if(BUILD_CAPI)
        add_executable(test_capi_message capi/unit/test_capi_message.cpp)
        target_link_libraries(test_capi_message opensomeip_capi gtest_main)
        add_test(NAME CapiMessageTest COMMAND test_capi_message)

        add_executable(test_capi_serializer capi/unit/test_capi_serializer.cpp)
        target_link_libraries(test_capi_serializer opensomeip_capi gtest_main)
        add_test(NAME CapiSerializerTest COMMAND test_capi_serializer)

        add_executable(test_capi_transport capi/unit/test_capi_transport.cpp)
        target_link_libraries(test_capi_transport opensomeip_capi gtest_main)
        add_test(NAME CapiTransportTest COMMAND test_capi_transport)

        add_executable(test_capi_rpc capi/unit/test_capi_rpc.cpp)
        target_link_libraries(test_capi_rpc opensomeip_capi gtest_main)
        add_test(NAME CapiRpcTest COMMAND test_capi_rpc)

        add_executable(test_capi_sd capi/unit/test_capi_sd.cpp)
        target_link_libraries(test_capi_sd opensomeip_capi gtest_main)
        add_test(NAME CapiSdTest COMMAND test_capi_sd)

        add_executable(test_capi_events capi/unit/test_capi_events.cpp)
        target_link_libraries(test_capi_events opensomeip_capi gtest_main)
        add_test(NAME CapiEventsTest COMMAND test_capi_events)

        add_executable(test_capi_tp capi/unit/test_capi_tp.cpp)
        target_link_libraries(test_capi_tp opensomeip_capi gtest_main)
        add_test(NAME CapiTpTest COMMAND test_capi_tp)

        add_executable(test_capi_e2e capi/unit/test_capi_e2e.cpp)
        target_link_libraries(test_capi_e2e opensomeip_capi gtest_main)
        add_test(NAME CapiE2ETest COMMAND test_capi_e2e)

        add_executable(test_capi_udp_hello capi/integration/test_capi_udp_hello.cpp)
        target_link_libraries(test_capi_udp_hello opensomeip_capi gtest_main)
        add_test(NAME CapiUdpHelloTest COMMAND test_capi_udp_hello)
        set_tests_properties(CapiUdpHelloTest PROPERTIES TIMEOUT 30 LABELS "capi;integration")

        add_executable(test_capi_rpc_roundtrip capi/integration/test_capi_rpc_roundtrip.cpp)
        target_link_libraries(test_capi_rpc_roundtrip opensomeip_capi gtest_main)
        add_test(NAME CapiRpcRoundtripTest COMMAND test_capi_rpc_roundtrip)
        set_tests_properties(CapiRpcRoundtripTest PROPERTIES TIMEOUT 30 LABELS "capi;integration")

        # Compiled as C. The library is C++, so the link step uses the C++ driver.
        add_executable(test_capi_pure_c capi/unit/test_capi_pure_c.c)
        target_link_libraries(test_capi_pure_c PRIVATE opensomeip_capi)
        set_target_properties(test_capi_pure_c PROPERTIES
            C_STANDARD 11
            C_STANDARD_REQUIRED ON
            LINKER_LANGUAGE CXX)
        add_test(NAME CapiPureCConsumer COMMAND test_capi_pure_c)
        set_tests_properties(CapiPureCConsumer PROPERTIES TIMEOUT 30 LABELS "capi;unit")

        set(_CAPI_TESTS
            CapiMessageTest CapiSerializerTest CapiTransportTest
            CapiRpcTest CapiSdTest CapiEventsTest CapiTpTest CapiE2ETest)
        set_tests_properties(${_CAPI_TESTS} PROPERTIES TIMEOUT 30 LABELS "capi;unit")

        # Static-alloc pool init and Winsock init for CAPI tests
        set(_CAPI_TEST_TARGETS
            test_capi_message test_capi_serializer test_capi_transport
            test_capi_rpc test_capi_sd test_capi_events test_capi_tp
            test_capi_e2e test_capi_udp_hello test_capi_rpc_roundtrip)
        foreach(_t ${_CAPI_TEST_TARGETS})
            target_include_directories(${_t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        endforeach()
        if(WIN32)
            foreach(_t test_capi_udp_hello test_capi_rpc_roundtrip test_capi_events)
                target_sources(${_t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/winsock_init.cpp)
            endforeach()
        endif()
    endif()

    # Register available tests
    add_test(NAME PlatformThreadingTest COMMAND test_platform_threading)
    add_test(NAME SerializationTest COMMAND test_serialization)
    add_test(NAME MessageTest COMMAND test_message)
    add_test(NAME SessionManagerTest COMMAND test_session_manager)
    add_test(NAME EndpointTest COMMAND test_endpoint)
    add_test(NAME RpcTest COMMAND test_rpc)
    add_test(NAME SdTest COMMAND test_sd)
    add_test(NAME SdOfferFindSessionTest COMMAND test_sd_offer_find_session)
    add_test(NAME EventsTest COMMAND test_events)
    add_test(NAME EventgroupMulticastTest COMMAND test_eventgroup_multicast)
    add_test(NAME TcpTransportTest COMMAND test_tcp_transport)
    add_test(NAME UdpTransportTest COMMAND test_udp_transport)
    add_test(NAME MulticastMembershipTest COMMAND test_multicast_membership)
    add_test(NAME EventDrivenUdpTransportTest COMMAND test_event_driven_udp_transport)
    add_test(NAME EventDrivenTcpTransportTest COMMAND test_event_driven_tcp_transport)
    add_test(NAME TpTest COMMAND test_tp)
    add_test(NAME E2ETest COMMAND test_e2e)

    # Per-test timeout (seconds) to catch hangs in local and CI runs
    set(_ALL_TESTS
        PlatformThreadingTest SerializationTest MessageTest
        SessionManagerTest EndpointTest RpcTest SdTest SdOfferFindSessionTest EventsTest
        EventgroupMulticastTest
        TcpTransportTest UdpTransportTest ServiceDemuxTest MulticastMembershipTest
        EventDrivenUdpTransportTest EventDrivenTcpTransportTest TpTest E2ETest
    )
    if(NOT WIN32)
        list(APPEND _ALL_TESTS
            test_pal_freertos_mock test_pal_threadx_mock test_pal_zephyr_mock
        )
    endif()
    set_tests_properties(${_ALL_TESTS} PROPERTIES TIMEOUT 30)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        add_test(
            NAME ApiDocSources
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/python/test_published_api_pages.py
        )
        set_tests_properties(ApiDocSources PROPERTIES TIMEOUT 30 LABELS "docs")
    endif()
endif()
