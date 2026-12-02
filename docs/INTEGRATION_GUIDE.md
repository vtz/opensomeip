<!--
  Copyright (c) 2025 Vinicius Tadeu Zein

  See the NOTICE file(s) distributed with this work for additional
  information regarding copyright ownership.

  This program and the accompanying materials are made available under the
  terms of the Apache License Version 2.0 which is available at
  https://www.apache.org/licenses/LICENSE-2.0

  SPDX-License-Identifier: Apache-2.0
-->

# Integration Guide

This guide provides comprehensive instructions for integrating the SOME/IP stack into your projects, whether as a static library, dynamic library, or embedded component.

## Table of Contents

1. [Quick Integration](#quick-integration)
2. [Library Integration](#library-integration)
3. [CMake Integration](#cmake-integration)
4. [Safety-Oriented Integration](#safety-oriented-integration-non-certified)
5. [Transport Layer Integration](#transport-layer-integration)
6. [Service Development](#service-development)
7. [Testing Integration](#testing-integration)
8. [Deployment Considerations](#deployment-considerations)
9. [Troubleshooting](#troubleshooting)

## Quick Integration

### Minimal Example

```cpp
// Include headers
#include "someip/message.h"
#include "serialization/serializer.h"

// Create and use a message
MessageId msg_id(0x1000, 0x0001);
Message msg(msg_id, RequestId(0x1234, 0x5678));

// Serialize data
Serializer serializer;
serializer.serialize_uint32(42);
msg.set_payload(serializer.get_buffer());

// Process message
auto data = msg.serialize();
std::cout << "Message: " << msg.to_string() << std::endl;
```

### Build Integration

```bash
# Add to your build system
clang++ -std=c++17 -I/path/to/someip/include \
    -L/path/to/someip/lib -lsomeip-common \
    your_code.cpp -o your_app
```

## Library Integration

### Static Library Linking

1. **Build the SOME/IP libraries:**
   ```bash
   # Build core components
   clang++ -std=c++17 -Iinclude -c src/common/result.cpp
   clang++ -std=c++17 -Iinclude -c src/someip/types.cpp
   ar rcs libsomeip-common.a result.o types.o

   # Build serialization
   clang++ -std=c++17 -Iinclude -c src/serialization/serializer.cpp
   ar rcs libsomeip-serialization.a serializer.o
   ```

2. **Link in your application:**
   ```cpp
   // main.cpp
   #include "someip/message.h"

   int main() {
       Message msg(MessageId(0x1000, 0x0001), RequestId(0x1234, 0x5678));
       return 0;
   }
   ```

3. **Compile and link:**
   ```bash
   clang++ -std=c++17 -I/path/to/someip/include \
       main.cpp \
       -L/path/to/someip/lib \
       -lsomeip-common -lsomeip-serialization \
       -o my_app
   ```

### Dynamic Library Linking

```bash
# Build shared libraries
clang++ -std=c++17 -fPIC -Iinclude -c src/common/result.cpp
clang++ -std=c++17 -fPIC -Iinclude -c src/someip/types.cpp
clang++ -shared -o libsomeip-common.so result.o types.o

# Link dynamically
clang++ -std=c++17 -Iinclude main.cpp -L. -lsomeip-common -o my_app

# Set library path at runtime
export LD_LIBRARY_PATH=/path/to/someip/lib:$LD_LIBRARY_PATH
./my_app
```

### Header-Only Integration

For minimal deployments, you can copy the header files and implement only what you need:

```cpp
// Copy these headers to your project
#include "someip/types.h"        // Basic types and enums
#include "common/result.h"       // Error handling
// Implement serialization as needed
```

## CMake Integration

### Add as Subdirectory

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_project)

add_subdirectory(vendor/opensomeip)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE someip-transport)
```

### Lightweight Integration

By default, OpenSOME/IP builds tests (which downloads GoogleTest), examples, and registers development tool targets (clang-tidy, clang-format, traceability). When integrating the library into your own project, you can disable everything you don't need:

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_project)

# Disable tests (avoids GoogleTest download), examples, and dev tools
set(BUILD_TESTS OFF CACHE BOOL "")
set(BUILD_EXAMPLES OFF CACHE BOOL "")
set(SOMEIP_DEV_TOOLS OFF CACHE BOOL "")

add_subdirectory(vendor/opensomeip)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE someip-transport)
```

| Option | Default | What it controls |
|--------|---------|------------------|
| `BUILD_TESTS` | `ON` | Unit tests and GoogleTest download |
| `BUILD_EXAMPLES` | `ON` | Example programs |
| `SOMEIP_DEV_TOOLS` | `ON` | Static analysis, formatting, and traceability targets |
| `SOMEIP_USE_FREERTOS` | `OFF` | FreeRTOS kernel (FetchContent) |
| `SOMEIP_USE_THREADX` | `OFF` | Eclipse ThreadX kernel (FetchContent) |
| `SOMEIP_USE_LWIP` | `OFF` | lwIP networking stack (FetchContent) |
| `SOMEIP_USE_SCORE` | `OFF` | S-CORE PAL in `include/platform/score` |

Platform backends (FreeRTOS, ThreadX, lwIP) are **never** fetched unless explicitly enabled. The Zephyr port uses a separate West/Zephyr build and is not part of the root CMake tree.

### QNX Neutrino

QNX Neutrino uses the POSIX socket backend through [`cmake/toolchains/qnx-sdp.cmake`](../cmake/toolchains/qnx-sdp.cmake). It is not a new PAL. The port was not compiled with a licensed SDP, and CI does not claim a QNX compile. See [QNX_PORT.md](QNX_PORT.md).

### S-CORE / baselibs

`SOMEIP_USE_SCORE` selects `include/platform/score`. This is not an RTOS preset that replaces the host build. The option defaults to off.

`tests/test_pal_score_mock.cpp` builds that PAL with the fake baselibs headers in `tests/mocks/score`. someipd links `@score_baselibs` instead of compiling it.

### External Project

```cmake
include(ExternalProject)

ExternalProject_Add(someip
    GIT_REPOSITORY https://github.com/vtz/opensomeip.git
    CMAKE_ARGS
        -DCMAKE_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/vendor
        -DBUILD_TESTS=OFF
        -DBUILD_EXAMPLES=OFF
        -DSOMEIP_DEV_TOOLS=OFF
)

include_directories(${CMAKE_BINARY_DIR}/vendor/include)
link_directories(${CMAKE_BINARY_DIR}/vendor/lib)
```

### Find Package

After `cmake --install`, a POSIX/host build that did not fetch ETL, FreeRTOS,
or ThreadX installs `opensomeipConfig.cmake`. Consumers then use:

```cmake
find_package(opensomeip REQUIRED)
target_link_libraries(my_app PRIVATE opensomeip::opensomeip)
```

C API consumers link `opensomeip::opensomeip_capi` (it pulls in the C++ core).
In-tree `add_subdirectory` builds still expose the legacy aliases
(`someip-common`, `someip-transport`, …); those aliases are **not** part of
the installed export set.

Package export is skipped when FetchContent'd `etl`, `freertos_kernel`, or
`threadx` targets are present, because those third-party targets cannot be
placed in the export set. Headers and library artifacts are still installed;
`opensomeipTargets.cmake`, `opensomeipConfig.cmake`, and
`opensomeipConfigVersion.cmake` are omitted, so `find_package(opensomeip)`
is not available.

## Safety-Oriented Integration (non-certified)

### Safety Setup (optional)

```cpp
// Enable available safety checks (non-certified)
#define SOMEIP_SAFETY_CHECKS

#include "someip/message.h"

// Operations now include additional safety checks
Message msg(MessageId(0x1000, 0x0001), RequestId(0x1234, 0x5678));
if (!msg.is_valid()) {
    // Handle safety violation
    safety_error_handler();
}
```

### Fault Containment

```cpp
// Implement fault containment boundaries
class SafeSomeIPHandler {
public:
    Result process_message(const Message& msg) {
        // Validate input
        if (!msg.is_valid()) {
            return Result::INVALID_MESSAGE;
        }

        // Process in safe context
        try {
            return do_process(msg);
        } catch (const std::exception& e) {
            // Log safety event
            safety_logger.log_fault(e.what());
            return Result::SAFETY_VIOLATION;
        }
    }

private:
    Result do_process(const Message& msg) {
        // Actual processing logic
        return Result::SUCCESS;
    }
};
```

### Error Recovery

```cpp
class SafeTransport : public ITransportListener {
public:
    void on_error(Result error) override {
        switch (error) {
            case Result::NETWORK_ERROR:
                // Attempt reconnection
                initiate_recovery();
                break;
            case Result::SAFETY_VIOLATION:
                // Enter safe state
                enter_safe_state();
                break;
            default:
                // Log and continue
                logger.log_error(error);
                break;
        }
    }

private:
    void initiate_recovery() {
        // Implement recovery logic
        reconnect_transport();
        resend_pending_messages();
    }

    void enter_safe_state() {
        // Implement safe state logic
        stop_all_operations();
        notify_safety_monitor();
    }
};
```

## Transport Layer Integration

### Receive Model: Listener vs Polling

Transports support two **mutually exclusive** receive modes:

| Mode | Activation | How messages arrive |
|------|-----------|---------------------|
| **Listener (async)** | Call `set_listener(ptr)` with a non-null `ITransportListener*` | `on_message_received()` callback on the transport's receive thread |
| **Polling (sync)** | Never call `set_listener()`, or pass `nullptr` | Call `receive_message()` (or `receive_message_with_sender()` for UDP) |

**Key rules:**

- When a listener is installed, incoming messages are dispatched **only** to the listener. They are *not* enqueued, so `receive_message()` returns `nullptr`.
- When no listener is set, incoming messages are enqueued for polling via `receive_message()`.
- Messages already queued before a listener is installed remain drainable via `receive_message()`; only new arrivals go to the listener.
- Clearing the listener (`set_listener(nullptr)`) restores polling mode for subsequent messages.
- **Do not** mix listener and polling for the same traffic. Prior to v0.2.0, messages were both enqueued and dispatched, causing memory leaks (POSIX) or pool exhaustion (FreeRTOS).

#### Listener Mode (recommended for most applications)

```cpp
#include "transport/udp_transport.h"

class MyApplication : public ITransportListener {
public:
    bool initialize() {
        // Ephemeral local bind. Application destinations are explicit.
        // Port 0 with an explicit address is a local bind, not a remote port.
        transport_ = std::make_unique<UdpTransport>(Endpoint("0.0.0.0", 0));
        transport_->set_listener(this);
        return transport_->start() == Result::SUCCESS;
    }

    void send_message(const Message& msg) {
        Endpoint server("192.168.1.100", 40000);  // offered service port, not SD 30490
        transport_->send_message(msg, server);
    }

private:
    void on_message_received(MessagePtr message, const Endpoint& sender) override {
        process_message(*message);
    }

    void on_connection_lost(const Endpoint& endpoint) override {
        handle_disconnect(endpoint);
    }

    void on_connection_established(const Endpoint& /*endpoint*/) override {}
    void on_error(Result /*error*/) override {}

    std::unique_ptr<UdpTransport> transport_;
};
```

#### Polling Mode (for simple request/response or event loops)

```cpp
#include "transport/udp_transport.h"

// No listener — messages are enqueued for polling
UdpTransport transport(Endpoint{"127.0.0.1", 0});
transport.start();

// Send a request
transport.send_message(request, server_endpoint);

// Poll for response
while (running) {
    MessagePtr msg = transport.receive_message();
    if (msg) {
        process(msg);
        break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

// UDP-specific: poll with sender endpoint for reply addressing
Endpoint sender;
MessagePtr msg = transport.receive_message_with_sender(sender);
if (msg) {
    // sender contains the originating address/port
    transport.send_message(reply, sender);
}
```

### Multicast membership failures

`UdpTransport::join_multicast_group` returns `Result::MULTICAST_ERROR` when
`IP_ADD_MEMBERSHIP` fails (it must not be treated as success). Call
`last_multicast_error()` for the group, interface, and platform errno.
Service discovery surfaces the same fact without conflating it with peer
acceptance:

- **SdServer**: still starts (unicast SD works) but `multicast_state()` reports
  `RETRYING` or `EXHAUSTED` while bounded re-attempts run on the offer timer.
- **SdClient**: `initialize()` remains fail-closed if the SD group join fails.
  After a `SubscribeEventgroupAck`, `eventgroup_multicast_state()` reports local
  membership independently of `get_eventgroup_subscription_state()`.

Tune `SdConfig::multicast_rejoin_max_attempts` (0 disables) and
`multicast_rejoin_interval`. Leaving a group or unsubscribing cancels pending
re-attempts for that ownership.

### Event-Driven Transports (adapter / callback stacks)

`UdpTransport` and `TcpTransport` poll sockets on worker threads. For stacks
that deliver bytes via callbacks (or when you already own the socket), use the
event-driven path:

1. Implement `IUdpSocketAdapter` or `ITcpSocketAdapter` around your socket.
2. Construct `EventDrivenUdpTransport` / `EventDrivenTcpTransport` with that
   adapter.
3. For TCP, call `initialize()` (and optionally `enable_server_mode()`) before
   `start()`.
4. Install an `ITransportListener` **or** poll `receive_message()` — same
   mutually exclusive contract as the threaded transports.

Adapter contract (short):

- Deliver `connected` before any `receive` that depends on the peer endpoint;
  do not run those callbacks concurrently for one connection.
- Clearing callbacks from outside an active callback must quiesce in-flight
  work; clearing from *inside* the active callback must return without waiting
  for itself (so `stop()` from `on_message_received` cannot deadlock on a
  single-threaded adapter).

```cpp
#include "transport/event_driven_udp_transport.h"
#include "transport/udp_socket_adapter.h"

class MyUdpAdapter : public IUdpSocketAdapter {
    // open/close/send/join/leave + set_receive_callback ...
};

MyUdpAdapter adapter;
EventDrivenUdpTransport transport(adapter, Endpoint{"0.0.0.0", 30490});
transport.set_listener(&app);
transport.start();
// From your I/O path: adapter invokes the registered receive callback.
```

### Custom Transport Implementation

```cpp
class CustomTransport : public ITransport {
public:
    Result send_message(const Message& message, const Endpoint& endpoint) override {
        // Implement custom transport logic
        return send_via_custom_protocol(message, endpoint);
    }

    MessagePtr receive_message() override {
        // Implement custom receive logic
        return receive_via_custom_protocol();
    }

    // ... other ITransport methods
};
```

### Injecting a Transport into RPC, Events, and Service Discovery

The following C++ constructor overloads accept an existing `ITransport`:

| API | Injected constructor |
|-----|----------------------|
| `RpcClient` | `(client_id, transport, interface_version = 0x01)` |
| `RpcServer` | `(service_id, transport, interface_version = 0x01)` |
| `EventPublisher` | `(service_id, instance_id, transport)` |
| `EventSubscriber` | `(client_id, transport)` |
| `SdClient` | `(config, transport)` |
| `SdServer` | `(config, transport)` |

The caller owns the transport object and must keep it alive until the facade is
destroyed. The facade exclusively manages that transport's listener and
start/stop lifecycle. Construction does not register a listener or start the
transport. Existing constructors continue to own a private UDP transport.

```cpp
#include "rpc/rpc_client.h"
#include "transport/udp_transport.h"

someip::Result use_transport(someip::transport::ITransport& network) {
    someip::rpc::RpcClient client(0x0007, network);
    if (!client.initialize()) {
        return client.get_transport_result();
    }
    client.set_remote_endpoint(someip::transport::Endpoint("192.0.2.1", 30501));
    // Make RPC calls through client here.
    client.shutdown();
    return client.get_transport_result();
}
```

Custom backends and deterministic test transports can implement `ITransport`
without changing RPC/event implementations. No event-driven backend is required.
The injected backend owns endpoint selection and any prior configuration; the
facade does not impose the default RPC port or create a multicast membership.
SD facades also require the borrowed transport to implement `IMulticastTransport`
and to return that interface from `ITransport::multicast_transport()`.
A transport that cannot join a multicast group is rejected at `initialize()`.
The caller joins nothing itself: the facade joins the SD group after start and
leaves it before stop. RPC and event facades do not join multicast.

**Lifecycle contract**

- Supply a stopped transport with no listener. Do not share it with another
  facade, start it independently, or replace its listener while borrowed.
  `initialize()` rejects an already-running transport with `INVALID_STATE`
  without stealing its listener or stopping it.
  The no-listener precondition is caller-guaranteed; `ITransport` has no listener
  query with which to check it.
- Lifecycle operations must not throw. The injected `stop()` must synchronously
  drain callbacks and stop receive producers, even when returning an error or
  cleaning up a failed `start()`. Detaching the listener alone is not a
  callback-draining barrier. A backend that continues receiving after a failed
  stop violates this contract; retry support cannot make that behavior safe.
- The facade stops the transport before detaching its listener, then discards
  queued receive messages from the completed session before clearing callback
  state. This avoids switching live traffic to polling mode during shutdown and
  retaining pooled messages across restarts. Failed initialization stops and
  detaches but preserves the lender's pre-existing queue. After a successful
  initialization, stopped-session cleanup also consumes borrowed queued data; its
  `receive_message()` must be non-blocking and eventually return `nullptr`.
  If `stop()` reports an error while `is_running()` remains true, another
  `shutdown()` retries the owned session's cleanup, including after failed
  initialization. A successful stop with a still-running backend reports
  `INVALID_STATE`. This recovery path does not make a backend that violates the
  callback-draining contract safe.
  Pending RPC completion callbacks now run after the transport is stopped,
  rather than before the stop operation.
  Synchronous RPC waiters are private registrations completed only under the
  pending-call mutex, never exported as application callbacks. Timeout removes
  the registration under that same mutex, and scope-bound cleanup unregisters
  it on exceptions. An already-completed response wins over a competing timeout.
  Calls do not wait for unrelated application callbacks or allocate shared wait
  state. The response-time budget starts after the transport send returns, so a
  backend that blocks in `send_message()` does not consume the reply budget;
  scheduling still follows the backend's tick granularity, and the observed call
  time therefore includes the send. Submission refused because the client is
  stopped or its pending-call/session capacity is full reports `SERVICE_NOT_AVAILABLE`.
  Shutdown completes all synchronous calls before invoking asynchronous
  callbacks and attempts every one of them. `shutdown()` is no-throw: a throwing
  application callback is not propagated. Applications that need to observe
  callback exceptions must handle/report them inside their callback; transport
  lifecycle diagnostics do not record application callback failures.
  Call handles are never `0`; that value is reserved as the "no handle"
  sentinel and is skipped when the counter wraps.
  A call's session-manager entry is released when it completes, is cancelled, or
  is swept by shutdown. Fire-and-forget calls release the entry after sending,
  and submission exceptions release it before a pending call takes ownership.
  An unanswered asynchronous call still occupies capacity until cancellation
  or shutdown; automatic asynchronous timeout sweeping is not added here.
  Subscriber and RPC-server teardown release stored callbacks one entry at a time,
  avoiding a whole fixed-capacity map on the shutdown stack. The value moved
  out of the map is destroyed outside the facade's mutexes. Note that with
  inplace callable storage (`SOMEIP_STATIC_ALLOC`) moving a capture also
  destroys the moved-from source in place, so a capture destructor that calls
  back into the facade must still not rely on being invoked unlocked. Callback
  capture copy/move operations and destructors must not re-enter the facade.
  Shared owners whose moved-from destruction is inert can release their last
  reference after unlocking.
- Each subscriber supports one instance/eventgroup key per service. It rejects
  a distinct same-service key before sending or mutating the existing subscription;
  exact-key renewal and different services remain supported. Wire notifications
  lack instance/eventgroup identity, and optional filters are stored metadata,
  not enforced routing rules. The same admission restriction applies to the C API.
- Subscriber notification and field handlers are invoked from snapshots after
  releasing the subscription and field mutexes. A handler may query state,
  unsubscribe, or request the next field value. The accepted notification's
  field callback is removed before invocation, so a reentrant request belongs
  to the next response. Snapshotting does not serialize application callbacks
  across concurrent transport deliveries.
  External `unsubscribe_eventgroup()` calls serialize and wait for notification
  dispatches admitted before removal, including their local callback copies.
  Dispatches admitted after removal do not extend the barrier. Unsubscription
  from a callback of the same subscriber bypasses the wait and serialization
  gate; that callback and overlapping callbacks may still use their captured
  state until they return.
  A duplicate pending field request is rejected before sending, preserving the
  first callback. A missing response occupies that field key until shutdown:
  field cancellation/timeouts are not introduced here.
- Reinitialization registers the listener again. Destruction without
  initialization does not touch the borrowed transport; destruction after a
  successful initialization shuts it down without deleting it.
  It does not restore cleared method registrations, published event definitions
  or field caches, subscriptions, or pending field callbacks: register them again.
- `RpcServer` serializes initialization and complete shutdown internally, including
  cleanup retries. Method registration is allowed before initialization and after
  shutdown, but rejected while teardown is in progress. A registration that wins
  the method lock before shutdown begins can succeed and then be cleared.
  Other facades still require external lifecycle serialization.
- Serialize lifecycle calls externally where required and quiesce application mutations of
  registrations/subscriptions before shutdown. Join outstanding calls before
  destroying the facade. Do not initialize, shut down, or destroy
  a facade from a transport or application callback: stopping there could wait
  for the callback itself.
- `get_transport_result()` reports the latest lifecycle result, not asynchronous
  receive errors. A cleanup failure takes precedence over the original failed
  start. Repeated `initialize()`/`shutdown()` calls that do no work retain the
  result. Existing boolean initialization and void shutdown signatures remain
  unchanged.
  If start fails and `stop()` returns `SUCCESS`, the start error remains the
  reported cause. If the backend's `stop()` returns `SUCCESS` while
  `is_running()` is still true, `stop()` and `get_transport_result()` both
  report `INVALID_STATE`, including when that stop cleans up a failed start.
  That status takes precedence over the start error so cleanup can be retried.
  A later successful cleanup reports `SUCCESS`; this accessor is not a history
  of all earlier failures.

This completes the exclusive-transport slice of
[#341](https://github.com/vtz/opensomeip/issues/341) for RPC, events, and
service discovery, including the renewal and lifecycle corrections identified
on [#345](https://github.com/vtz/opensomeip/pull/345). It is not a shared-socket
dispatcher or a runtime coordinator. One `ITransport` has one listener, so each
facade borrows its own transport; the application is the coordinator when
several facades run together. Sharing one running transport, and new C
constructors that accept a transport, remain out of scope. Existing C API
signatures and default UDP construction remain unchanged. C event subscribe
forwards the C++ `Result` (unresolved destination, duplicate key, and send
failure stay distinct). Event subscriptions follow the admission restriction
above.
The implementation keeps owned default transports inline and does not introduce
a heap allocation for the borrowed transport in static-allocation builds.
That choice reserves a disengaged UDP storage slot even for a borrowed backend,
inside the existing fixed-size facade storage. It trades storage for a single
implementation and unchanged public object sizes. Both default and injected
paths dispatch through `ITransport`; no performance improvement is claimed.

## Service Development

### Service Definition

```cpp
// Service constants
static constexpr uint16_t MY_SERVICE_ID = 0x2000;
static constexpr uint16_t ECHO_METHOD_ID = 0x0001;
static constexpr uint16_t CALCULATE_METHOD_ID = 0x0002;

// Request/Response structures
struct EchoRequest {
    std::string message;
};

struct EchoResponse {
    std::string echo_message;
    uint32_t timestamp;
};

struct CalculateRequest {
    uint32_t operand1;
    uint32_t operand2;
    std::string operation;
};

struct CalculateResponse {
    uint32_t result;
    bool success;
};
```

### Service Implementation

```cpp
class CalculatorService {
public:
    MessagePtr handle_method_call(const Message& request) {
        switch (request.get_method_id()) {
            case ECHO_METHOD_ID:
                return handle_echo(request);
            case CALCULATE_METHOD_ID:
                return handle_calculate(request);
            default:
                return create_error_response(request, ReturnCode::E_UNKNOWN_METHOD);
        }
    }

private:
    MessagePtr handle_echo(const Message& request) {
        // Deserialize request
        Deserializer deserializer(request.get_payload());
        std::string message = deserializer.deserialize_string();

        // Create response
        MessageId response_id(MY_SERVICE_ID, ECHO_METHOD_ID);
        Message response(response_id, request.get_request_id(),
                        MessageType::RESPONSE, ReturnCode::E_OK);

        // Serialize response
        Serializer serializer;
        serializer.serialize_string(message);
        serializer.serialize_uint32(get_timestamp());
        response.set_payload(serializer.get_buffer());

        return std::make_shared<Message>(response);
    }

    MessagePtr handle_calculate(const Message& request) {
        // Deserialize request
        Deserializer deserializer(request.get_payload());
        uint32_t op1 = deserializer.deserialize_uint32();
        uint32_t op2 = deserializer.deserialize_uint32();
        std::string operation = deserializer.deserialize_string();

        // Perform calculation
        uint32_t result = 0;
        bool success = false;

        if (operation == "add") {
            result = op1 + op2;
            success = true;
        } else if (operation == "multiply") {
            result = op1 * op2;
            success = true;
        }

        // Create response
        MessageId response_id(MY_SERVICE_ID, CALCULATE_METHOD_ID);
        Message response(response_id, request.get_request_id(),
                        MessageType::RESPONSE, ReturnCode::E_OK);

        // Serialize response
        Serializer serializer;
        serializer.serialize_uint32(result);
        serializer.serialize_bool(success);
        response.set_payload(serializer.get_buffer());

        return std::make_shared<Message>(response);
    }

    MessagePtr create_error_response(const Message& request, ReturnCode error_code) {
        MessageId response_id(request.get_service_id(), request.get_method_id());
        Message response(response_id, request.get_request_id(),
                        MessageType::ERROR, error_code);
        return std::make_shared<Message>(response);
    }

    uint32_t get_timestamp() {
        return static_cast<uint32_t>(std::time(nullptr));
    }
};
```

### Client Implementation

```cpp
class CalculatorClient {
public:
    void call_echo(const std::string& message) {
        MessageId msg_id(MY_SERVICE_ID, ECHO_METHOD_ID);
        Message request(msg_id, RequestId(client_id_, next_session_id_++),
                       MessageType::REQUEST, ReturnCode::E_OK);

        // Serialize request
        Serializer serializer;
        serializer.serialize_string(message);
        request.set_payload(serializer.get_buffer());

        // Send request (implementation depends on transport)
        send_request(request);
    }

    void call_calculate(uint32_t op1, uint32_t op2, const std::string& operation) {
        MessageId msg_id(MY_SERVICE_ID, CALCULATE_METHOD_ID);
        Message request(msg_id, RequestId(client_id_, next_session_id_++),
                       MessageType::REQUEST, ReturnCode::E_OK);

        // Serialize request
        Serializer serializer;
        serializer.serialize_uint32(op1);
        serializer.serialize_uint32(op2);
        serializer.serialize_string(operation);
        request.set_payload(serializer.get_buffer());

        // Send request
        send_request(request);
    }

private:
    uint16_t client_id_ = 0x1000;
    uint16_t next_session_id_ = 1;
};
```

## Testing Integration

### Unit Test Integration

```cpp
#include <gtest/gtest.h>
#include "someip/message.h"

// Test fixture
class MessageTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Setup test data
        msg_id_ = MessageId(0x1000, 0x0001);
        req_id_ = RequestId(0x1234, 0x5678);
    }

    MessageId msg_id_;
    RequestId req_id_;
};

TEST_F(MessageTest, SerializationRoundTrip) {
    Message original(msg_id_, req_id_);

    // Serialize
    auto data = original.serialize();

    // Deserialize
    Message deserialized;
    ASSERT_TRUE(deserialized.deserialize(data));

    // Verify
    EXPECT_EQ(deserialized.get_service_id(), original.get_service_id());
    EXPECT_EQ(deserialized.get_payload(), original.get_payload());
}
```

### Integration Test Setup

```cpp
class IntegrationTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Start test transport
        server_transport_ = std::make_unique<UdpTransport>(Endpoint("127.0.0.1", 0));
        client_transport_ = std::make_unique<UdpTransport>(Endpoint("127.0.0.1", 0));

        server_transport_->set_listener(&server_handler_);
        client_transport_->set_listener(&client_handler_);

        ASSERT_EQ(server_transport_->start(), Result::SUCCESS);
        ASSERT_EQ(client_transport_->start(), Result::SUCCESS);
    }

    void TearDown() override {
        server_transport_->stop();
        client_transport_->stop();
    }

    std::unique_ptr<UdpTransport> server_transport_;
    std::unique_ptr<UdpTransport> client_transport_;
    TestMessageHandler server_handler_;
    TestMessageHandler client_handler_;
};
```

## Deployment Considerations

### Memory Constraints

```cpp
// For embedded systems, minimize allocations
class EmbeddedMessagePool {
public:
    MessagePtr acquire() {
        // Return from pool or create new
        return pool_.empty() ? std::make_shared<Message>() : pool_.extract(pool_.begin()).value();
    }

    void release(MessagePtr msg) {
        // Reset and return to pool
        msg->set_payload(std::vector<uint8_t>()); // Clear payload
        pool_.insert(std::move(msg));
    }

private:
    std::set<MessagePtr> pool_;
};
```

### Threading Considerations

```cpp
// Thread-safe message processing
class ThreadSafeProcessor {
public:
    void process_message_async(MessagePtr message) {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        message_queue_.push(message);
        queue_cv_.notify_one();
    }

private:
    void processing_thread() {
        while (running_) {
            MessagePtr message;
            {
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait(lock, [this]() {
                    return !message_queue_.empty() || !running_;
                });

                if (!running_) break;

                message = message_queue_.front();
                message_queue_.pop();
            }

            // Process message in thread context
            process_message(*message);
        }
    }

    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::queue<MessagePtr> message_queue_;
    std::atomic<bool> running_{true};
};
```

### Performance Optimization

```cpp
// Zero-copy message handling where possible
class ZeroCopyTransport {
public:
    // Use shared buffers to avoid copying
    using BufferPtr = std::shared_ptr<std::vector<uint8_t>>;

    Result send_zero_copy(BufferPtr buffer, const Endpoint& endpoint) {
        // Send buffer without copying
        return send_buffer_directly(buffer, endpoint);
    }

    BufferPtr receive_zero_copy() {
        // Receive into shared buffer
        return receive_buffer_directly();
    }
};
```

## Troubleshooting

### Common Integration Issues

#### Linker Errors
```bash
# Check library dependencies
nm -D libsomeip-common.so | grep "U "

# Ensure correct link order
clang++ ... -lsomeip-transport -lsomeip-common
```

#### Runtime Errors
```cpp
// Enable detailed logging
#define SOMEIP_ENABLE_LOGGING
#include "common/logging.h"

// Check message validity before processing
if (!message.is_valid()) {
    SOMEIP_LOG_ERROR("Invalid message received");
    return Result::INVALID_MESSAGE;
}
```

#### Memory Issues
```cpp
// Monitor memory usage
class MemoryMonitor {
public:
    void check_memory_usage() {
        // Implement memory monitoring
        if (get_current_usage() > MAX_MEMORY) {
            trigger_gc();
        }
    }
};
```

#### Threading Issues
```cpp
// Use thread sanitizer
clang++ -fsanitize=thread -g ...

// Check for race conditions
std::mutex debug_mutex;
#define DEBUG_LOCK() std::lock_guard<std::mutex> lock(debug_mutex)
```

### Debug Builds

```bash
# Build with debug information
cmake .. -DCMAKE_BUILD_TYPE=Debug \
         -DSOMEIP_ENABLE_DEBUG=ON \
         -DENABLE_LOGGING=ON

# Run with verbose output
export SOMEIP_LOG_LEVEL=DEBUG
./my_application
```

### Performance Profiling

```bash
# Profile message processing
perf record -g ./my_application
perf report

# Memory profiling
valgrind --tool=massif ./my_application
ms_print massif.out.*
```

## Best Practices

### Code Organization
```
my_project/
├── include/
│   └── my_service.h          # Service interfaces
├── src/
│   ├── main.cpp             # Application entry point
│   ├── service_impl.cpp     # Service implementations
│   └── transport_config.cpp # Transport configuration
├── vendor/
│   └── some-ip/             # SOME/IP stack
└── CMakeLists.txt
```

### Error Handling
```cpp
Result process_message(const Message& msg) {
    // Validate first
    if (!msg.is_valid()) {
        return Result::INVALID_MESSAGE;
    }

    // Process with error checking
    try {
        return do_process(msg);
    } catch (const std::exception& e) {
        log_error(e.what());
        return Result::INTERNAL_ERROR;
    }
}
```

### Resource Management
```cpp
class SafeResourceManager {
public:
    ~SafeResourceManager() {
        // Ensure clean shutdown
        cleanup_resources();
    }

    Result allocate_resource() {
        std::lock_guard<std::mutex> lock(resource_mutex_);
        if (resources_.size() >= MAX_RESOURCES) {
            return Result::RESOURCE_EXHAUSTED;
        }
        resources_.push_back(create_resource());
        return Result::SUCCESS;
    }

private:
    std::mutex resource_mutex_;
    std::vector<ResourcePtr> resources_;
};
```

### Testing Strategy
```cpp
// Unit tests for components
TEST(MessageTest, Serialization) { ... }

// Integration tests for workflows
TEST(IntegrationTest, ClientServerCommunication) { ... }

// Safety tests for critical functions
TEST(SafetyTest, FaultInjection) { ... }

// Performance tests for requirements
TEST(PerformanceTest, LatencyRequirements) { ... }
```

This integration guide provides a comprehensive foundation for incorporating the SOME/IP stack into your projects while maintaining safety-oriented practices; no safety certification is implied.
