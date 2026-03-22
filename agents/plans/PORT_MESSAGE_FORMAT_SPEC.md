# Port And Message Format Specification v0

## Purpose

This document defines the MVP message transport format for:

- `port` objects
- async send/receive
- sync request/reply
- capability transfer
- shared-memory descriptor transfer

Ports are the system's primary coordination primitive.

## Design Goals

- Make IPC the default coordination path.
- Support both human-facing services and agent runtimes.
- Keep message format typed and inspectable.
- Support capability transfer without ambient authority.
- Avoid XNU-level complexity in MVP while keeping room to grow.

## Port Model

A port is:

- a kernel object
- owned by a process or service
- backed by a bounded queue
- governed by explicit rights

Core rights:

- `send`
- `recv`
- `peek`
- `configure`
- `destroy`
- `delegate`

## Message Classes

The MVP supports:

- one-way async message
- request message
- reply message
- event/notification message

## Message Layout

Each message has:

1. fixed header
2. descriptor table
3. inline payload

## Fixed Header

Suggested MVP header:

```c
typedef struct msg_header_v0 {
    uint16_t version;
    uint16_t header_size;
    uint32_t flags;
    uint64_t txid;
    uint64_t opcode;
    uint64_t source_port_id;
    uint64_t reply_port_id;
    uint32_t descriptor_count;
    uint32_t payload_size;
} msg_header_v0_t;
```

## Header Fields

- `version`
  - message ABI version

- `header_size`
  - allows forward-compatible extensions

- `flags`
  - async
  - request
  - reply
  - event
  - kernel-originated

- `txid`
  - transaction or correlation ID

- `opcode`
  - message meaning within a service protocol

- `source_port_id`
  - inspectable source metadata

- `reply_port_id`
  - reply path for request/reply

- `descriptor_count`
  - number of descriptors

- `payload_size`
  - inline payload byte length

## Descriptor Types

MVP descriptor types:

### 1. Capability descriptor

Transfers a capability.

Fields:

- descriptor type
- rights mask
- capability handle or kernel transfer token

### 2. Area descriptor

Transfers or shares a memory area.

Fields:

- area capability
- mapping rights
- offset
- length

### 3. Inline blob descriptor

Describes a structured byte segment in payload.

Useful for:

- strings
- serialized records
- compact binary envelopes

## Suggested Descriptor Header

```c
typedef struct msg_desc_v0 {
    uint16_t type;
    uint16_t size;
    uint32_t flags;
    uint64_t a0;
    uint64_t a1;
    uint64_t a2;
} msg_desc_v0_t;
```

## Payload Encoding

The kernel should treat inline payload as opaque bytes.

Userspace service protocols may choose:

- fixed binary structs
- tagged binary records
- compact schema-driven encoding

MVP guidance:

- use simple tagged binary structs for system services
- avoid text-based formats for hot paths

## Request/Reply Semantics

For request/reply:

- sender includes `reply_port_id`
- receiver may send reply with same `txid`
- timeout enforced by caller or kernel helper path

`sys_port_call` is a convenience syscall layered on the same underlying message format.

## Queue Semantics

Each port has:

- bounded queue depth
- ordered delivery per port
- backpressure when full

MVP guarantees:

- FIFO ordering within one port queue
- no global ordering across ports

## Capability Transfer Rules

When a capability is sent in a message:

- sender must hold `delegate` right on the capability
- sent capability may be attenuated before transfer
- receiver gets a new capability instance
- audit event must record transfer

## Area Transfer Rules

When an area is sent:

- sender must hold rights allowing transfer
- receiver maps according to descriptor rights and mapping flags
- sender and receiver do not implicitly gain more rights than specified

## Port Limits

The MVP should enforce:

- max descriptor count
- max inline payload size
- max queue depth

Suggested starting limits:

- payload up to 64 KiB inline
- descriptor count up to 16

Larger transfers should use areas.

## Notifications And Events

Kernel or services may send event messages for:

- object lifecycle
- process exit
- thread state
- audit stream subscriptions
- device events

These should use the same base message format with event flags.

## Inspection And Debugging

The port system must support:

- queue depth inspection
- sender/source metadata
- txid correlation
- protocol/opcode visibility in debug tools

This is necessary for system debugging and agent auditability.

## Protocol Namespacing

The kernel message format does not standardize service opcodes globally.

Each service protocol should define:

- protocol ID or service name
- opcode table
- payload schema per opcode

The MVP can place protocol ID in:

- service binding metadata for a port
- or first field of payload header for service-specific protocols

## Reliability Model

Ports provide local-delivery reliability while:

- destination exists
- rights remain valid
- queue capacity permits

Ports do not provide:

- durable messaging by default
- distributed delivery by default

Durable messaging should be layered above ports through store-backed queues later.

## Security Model

Ports are capability-protected.

No process may:

- send to a port
- receive from a port
- inspect a port

without a suitable capability.

This avoids ambient IPC authority.

## MVP Kernel Responsibilities

The kernel must provide:

- port object creation and destruction
- queue management
- blocking send/recv semantics
- timeout handling
- capability transfer validation
- area transfer validation
- audit hooks

## MVP Non-Goals

- cross-machine transparent IPC
- zero-copy everywhere
- complex out-of-line object graphs
- language-specific RPC built into kernel

## Immediate Implementation Plan

1. define header and descriptor structs
2. implement kernel queue structure for ports
3. implement `send`, `recv`, and `call`
4. implement capability descriptor transfer
5. implement area descriptor transfer
6. add kernel debug dump for queued messages
