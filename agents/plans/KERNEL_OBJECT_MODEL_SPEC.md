# Kernel Object Model Specification v0

## Purpose

This document defines the first-cut kernel object model for the new operating system.

The model must support:

- strong isolation,
- explicit delegation,
- message-first coordination,
- persistent identity where needed,
- agent-native operation,
- and a clean path from MVP to a long-lived system.

This is not a POSIX process table with extra features. It is an explicit object system for the kernel.

## Design Goals

- Make kernel object types explicit.
- Separate identity, authority, execution, storage, and policy.
- Avoid overloaded Unix concepts like "process owns everything."
- Permit fine-grained rights for humans, services, and agents.
- Support local and distributed control.
- Keep the MVP implementable on x86_64.

## Global Principles

### 1. Every kernel-visible entity is an object

Objects have:

- a type,
- an object ID,
- a lifecycle state,
- an owner or containing domain,
- a rights model,
- an audit surface,
- optional persistence metadata.

### 2. Identity and authority are separate

An object may exist without a caller being allowed to:

- inspect it,
- mutate it,
- destroy it,
- delegate rights to it,
- attach it to another object.

### 3. Containment is explicit

Every object lives:

- in a system root domain,
- in a cell,
- in a process,
- or in a store-backed persistent namespace.

### 4. Capabilities are handles, not names

Kernel APIs should operate primarily on capabilities or object handles, not on ambient global names.

### 5. Observation and control are distinct rights

The model must distinguish:

- discover,
- inspect,
- signal,
- suspend,
- resume,
- configure,
- destroy,
- delegate.

## Core Object Types

## 1. `cell`

The top-level administrative isolation object.

Owns or scopes:

- processes,
- ports and registries exposed inside the cell,
- attached stores and projections,
- network stack or interfaces,
- quotas,
- device grants,
- audit scope,
- agent policies.

Required fields:

- `cell_id`
- `state`
- `parent_cell_id` or `null`
- `root_namespace_id`
- `quota_profile_id`
- `audit_scope_id`
- `policy_set_id`

Lifecycle:

- `creating`
- `alive`
- `stopping`
- `frozen`
- `destroyed`

## 2. `process`

Protected address-space object.

Owns:

- threads,
- task runtime,
- ports created in-process,
- area mappings,
- executable image metadata,
- principal bindings.

Required fields:

- `process_id`
- `cell_id`
- `address_space_id`
- `principal_id`
- `entry_image_id`
- `state`

Lifecycle:

- `new`
- `runnable`
- `blocked`
- `terminating`
- `dead`

## 3. `thread`

Kernel-scheduled execution stream.

Owns:

- register state,
- scheduling class,
- CPU affinity,
- trap/exception state,
- current process binding.

Required fields:

- `thread_id`
- `process_id`
- `state`
- `priority`
- `sched_class`
- `affinity_mask`

Lifecycle:

- `new`
- `ready`
- `running`
- `waiting`
- `suspended`
- `terminated`

## 4. `task`

Logical unit of execution above threads.

Normally managed in user space, but represented in kernel when needed for:

- auditing,
- scheduling hints,
- cancellation,
- capability scoping,
- agent attribution.

Required fields:

- `task_id`
- `process_id`
- `principal_id`
- `state`
- `task_class`

Examples:

- UI event loop task
- agent action task
- background sync task
- realtime media task

## 5. `port`

Primary message endpoint.

Supports:

- async send,
- sync request/reply,
- capability transfer,
- shared-memory descriptor transfer,
- typed message headers.

Required fields:

- `port_id`
- `owning_process_id` or `system_service_id`
- `queue_depth`
- `policy_flags`
- `receiver_binding`

## 6. `area`

Memory region object.

Supports:

- anonymous memory,
- shared memory,
- mapped persistent memory,
- mapped file projections,
- DMA-safe regions later.

Required fields:

- `area_id`
- `backing_type`
- `owner_id`
- `size`
- `protection_flags`
- `mapping_flags`

## 7. `store`

Persistent storage root object.

Backs:

- soups,
- objects,
- snapshots,
- projections.

Required fields:

- `store_id`
- `cell_id`
- `backend_type`
- `durability_class`
- `encryption_profile_id`
- `replication_profile_id`

## 8. `soup`

Typed durable collection.

Stores:

- objects of one schema family,
- indexes,
- replication metadata,
- change history.

Required fields:

- `soup_id`
- `store_id`
- `schema_id`
- `index_set_id`
- `policy_set_id`

## 9. `kobject`

Persistent or semi-persistent typed object stored in a soup or store.

Required fields:

- `object_id`
- `schema_id`
- `version`
- `state`
- `last_writer_principal_id`

## 10. `projection`

Derived representation of store contents.

Examples:

- filesystem projection,
- source-tree projection,
- package projection,
- readonly export view.

Required fields:

- `projection_id`
- `source_store_id` or `source_soup_id`
- `projection_type`
- `consistency_mode`

## 11. `device`

Kernel-visible device object.

Supports:

- grant to cells,
- attach to services,
- event routing,
- policy-based access.

Required fields:

- `device_id`
- `bus_type`
- `device_class`
- `grant_state`
- `driver_binding`

## 12. `principal`

Authority-bearing actor identity.

Examples:

- human user
- local system service
- local autonomous agent
- remote delegated agent
- installer/recovery authority

Required fields:

- `principal_id`
- `principal_type`
- `origin`
- `trust_profile_id`
- `revocation_state`

## 13. `capability`

Delegable handle granting rights to an object.

Required fields:

- `capability_id`
- `target_object_id`
- `target_type`
- `rights_mask`
- `holder_principal_id` or `holder_process_id`
- `delegable`
- `expiry_policy`

## 14. `policy_set`

Policy bundle attached to objects like cells, stores, and ports.

Examples:

- quota policy
- network policy
- delegation policy
- storage retention policy
- agent execution policy

## 15. `audit_stream`

Append-only event stream object.

Captures:

- capability use
- object mutation
- agent action
- remote command
- recovery override

## Rights Model

Each object type should define a rights table.

Baseline rights:

- `discover`
- `inspect`
- `read`
- `write`
- `configure`
- `signal`
- `suspend`
- `resume`
- `link`
- `attach`
- `destroy`
- `delegate`
- `own`

Not all rights apply to all object types.

Examples:

- `port`: `send`, `recv`, `peek`, `configure`, `destroy`, `delegate`
- `thread`: `inspect`, `signal`, `suspend`, `resume`, `destroy`
- `store`: `inspect`, `write`, `snapshot`, `project`, `replicate`, `destroy`
- `device`: `inspect`, `attach`, `detach`, `configure`, `destroy`

## Object Naming

The kernel object model uses three layers of reference:

1. `object_id`
   - stable identity

2. `capability`
   - authority-bearing reference

3. `name`
   - optional lookup within a namespace

Kernel APIs should accept capabilities by default.

## Namespaces

The MVP should support these namespace classes:

- cell-local service namespace
- projection filesystem namespace
- store/soup registry namespace
- device namespace

Names are late-bound policy conveniences, not the authority model.

## Lifecycle Rules

### General rules

- Every object has exactly one state machine.
- Every destruction path must emit audit events.
- Object destruction must fail cleanly if dependent capabilities or attachments still exist, unless force-destroy rights are present.

### Parent-child rules

- A cell owns processes.
- A process owns threads.
- A store owns soups.
- A soup owns objects.
- A projection depends on its source store/soup.

## Kernel API Shape

The MVP syscall families should be organized by object class:

- `obj_*`
- `cell_*`
- `proc_*`
- `thread_*`
- `task_*`
- `port_*`
- `area_*`
- `store_*`
- `soup_*`
- `projection_*`
- `device_*`
- `cap_*`
- `audit_*`

Examples:

- `cell_create`
- `proc_spawn`
- `thread_suspend`
- `port_send`
- `port_call`
- `area_map`
- `store_create`
- `soup_insert`
- `projection_mount`
- `cap_delegate`

## MVP Minimum Object Set

The MVP must implement:

- `cell`
- `process`
- `thread`
- `port`
- `area`
- `store`
- `soup`
- `kobject`
- `projection`
- `principal`
- `capability`
- `audit_stream`

`task` may begin as a user-space runtime abstraction with a kernel-visible audit identifier later in MVP.

## Non-Goals For MVP

- distributed transparent shared memory
- object migration between kernels
- full arm64 support
- hard realtime guarantees
- POSIX-first process model

## Open Questions

1. Should `task` be promoted to a first-class schedulable kernel object in v1 or remain runtime-managed?
2. Should `projection` objects be mounted only in user space at first?
3. What object IDs should be persistent across reboot versus reconstituted from store state?
4. How much of device policy belongs in kernel versus device-manager service?

## Immediate Implementation Plan

1. Define binary object headers and in-kernel object table structures.
2. Define capability encoding and lookup rules.
3. Define port and area syscalls first.
4. Define process/thread lifecycle state machines.
5. Define store/soup handles next so persistence is part of the early architecture, not bolted on later.
