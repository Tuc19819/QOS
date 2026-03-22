# Syscall Surface Specification v0

## Purpose

This document defines the initial syscall surface for the MVP operating system.

The syscall layer must reflect the object model already defined in:

- [`KERNEL_OBJECT_MODEL_SPEC.md`](/Volumes/ThunderBlade/QOS/research/KERNEL_OBJECT_MODEL_SPEC.md)
- [`CELL_CAPABILITY_MODEL_SPEC.md`](/Volumes/ThunderBlade/QOS/research/CELL_CAPABILITY_MODEL_SPEC.md)
- [`STORAGE_MODEL_SPEC.md`](/Volumes/ThunderBlade/QOS/research/STORAGE_MODEL_SPEC.md)

This is not a POSIX compatibility layer. It is the native kernel interface.

## Design Goals

- Keep the syscall set small enough for MVP implementation.
- Make syscalls object-oriented and capability-oriented.
- Avoid path-centric and PID-centric API design.
- Separate creation, control, inspection, and destruction operations.
- Make message-passing the primary coordination mechanism.

## Calling Convention

MVP target:

- x86_64
- syscall/sysret fast path
- C ABI-compatible userspace stubs

General syscall result model:

- non-negative return for success values
- negative or separate out-parameter error code convention

Preferred userspace ABI style:

- `status_t` return
- explicit out-parameters for returned capabilities, IDs, and buffers

## Syscall Families

The native families are:

- `sys_obj_*`
- `sys_cell_*`
- `sys_proc_*`
- `sys_thread_*`
- `sys_port_*`
- `sys_area_*`
- `sys_cap_*`
- `sys_store_*`
- `sys_soup_*`
- `sys_projection_*`
- `sys_audit_*`
- `sys_time_*`

## Common Types

Suggested MVP userspace types:

```c
typedef int64_t status_t;
typedef uint64_t cap_t;
typedef uint64_t object_id_t;
typedef uint64_t tx_id_t;
typedef uint64_t time_ns_t;
typedef uint32_t rights_t;
typedef uint32_t flags_t;
```

## Common Error Classes

- `ERR_INVALID_CAP`
- `ERR_WRONG_TYPE`
- `ERR_NO_RIGHTS`
- `ERR_NOT_FOUND`
- `ERR_BAD_STATE`
- `ERR_ALREADY_EXISTS`
- `ERR_LIMIT`
- `ERR_TIMEOUT`
- `ERR_BUSY`
- `ERR_UNSUPPORTED`
- `ERR_IO`
- `ERR_CORRUPT`

## 1. Generic Object Syscalls

## `sys_obj_identify`

Purpose:

- retrieve object metadata for a capability

Inputs:

- `cap_t object`

Outputs:

- object type
- object ID
- lifecycle state

## `sys_obj_inspect`

Purpose:

- retrieve type-specific inspectable metadata

Inputs:

- `cap_t object`
- inspect flavor

Outputs:

- structured metadata buffer

## `sys_obj_destroy`

Purpose:

- destroy an object if caller has rights and state permits

Inputs:

- `cap_t object`
- destroy flags

## 2. Cell Syscalls

## `sys_cell_create`

Purpose:

- create a new cell

Inputs:

- parent/admin capability
- cell class
- quota profile
- policy set

Outputs:

- `cap_t new_cell`

## `sys_cell_start`

Purpose:

- move cell to runnable/alive state

## `sys_cell_stop`

Purpose:

- request orderly stop

## `sys_cell_freeze`

Purpose:

- suspend execution within cell for snapshot/maintenance

## `sys_cell_thaw`

Purpose:

- resume frozen cell

## `sys_cell_attach_store`

Purpose:

- attach store to cell namespace

## `sys_cell_grant_device`

Purpose:

- grant device access to cell

## 3. Process Syscalls

## `sys_proc_spawn`

Purpose:

- create process inside a cell

Inputs:

- cell capability
- image or bootstrap descriptor
- initial capability set
- spawn flags

Outputs:

- process capability
- primary thread capability

## `sys_proc_exit`

Purpose:

- terminate current process

## `sys_proc_wait`

Purpose:

- wait for process termination or state change

## `sys_proc_get_principal`

Purpose:

- inspect principal bound to process

## 4. Thread Syscalls

## `sys_thread_create`

Purpose:

- create thread in an existing process

## `sys_thread_yield`

Purpose:

- voluntary yield

## `sys_thread_suspend`

## `sys_thread_resume`

## `sys_thread_set_sched`

Purpose:

- set priority/class/affinity metadata

## `sys_thread_wait`

Purpose:

- block on wait object, port, or timeout

## 5. Port Syscalls

## `sys_port_create`

Purpose:

- create a message port

Inputs:

- owner process or service capability
- queue depth
- policy flags

Outputs:

- port capability

## `sys_port_send`

Purpose:

- async message send

Inputs:

- destination port capability
- pointer to message buffer
- send flags

## `sys_port_recv`

Purpose:

- receive next message

Inputs:

- local port capability
- timeout

Outputs:

- message buffer

## `sys_port_call`

Purpose:

- synchronous request/reply helper

Inputs:

- destination port
- request message
- timeout

Outputs:

- reply message

## `sys_port_reply`

Purpose:

- reply to a received call message

## `sys_port_peek`

Purpose:

- inspect queue metadata

## `sys_port_close`

Purpose:

- close sender/receiver endpoint

## 6. Area Syscalls

## `sys_area_create`

Purpose:

- create anonymous or shared area

Inputs:

- backing type
- size
- protection flags
- mapping flags

Outputs:

- area capability

## `sys_area_map`

Purpose:

- map area into current process

## `sys_area_unmap`

## `sys_area_resize`

## `sys_area_protect`

## 7. Capability Syscalls

## `sys_cap_clone`

Purpose:

- duplicate a capability without attenuation

## `sys_cap_delegate`

Purpose:

- delegate attenuated capability to another process/port/bootstrap context

Inputs:

- source capability
- rights mask subset
- delegation flags

Outputs:

- new capability

## `sys_cap_revoke`

Purpose:

- revoke capability

## `sys_cap_query`

Purpose:

- inspect rights and expiry/revocation metadata

## 8. Store Syscalls

## `sys_store_create`

Purpose:

- create local store

Outputs:

- store capability

## `sys_store_snapshot`

Purpose:

- create snapshot of store

## `sys_store_rollback`

Purpose:

- rollback store to snapshot

## `sys_store_sync`

Purpose:

- force durable commit to physical backend

## `sys_store_inspect`

Purpose:

- retrieve store metadata

## 9. Soup Syscalls

## `sys_soup_create`

Purpose:

- create typed collection in a store

## `sys_soup_insert`

Purpose:

- insert object

Outputs:

- object ID

## `sys_soup_update`

Purpose:

- write new object version

## `sys_soup_get`

Purpose:

- fetch object by ID

## `sys_soup_query`

Purpose:

- run indexed query

MVP note:

- keep query language minimal
- exact match and range filters only

## `sys_soup_delete`

Purpose:

- tombstone object

## 10. Projection Syscalls

## `sys_projection_create`

Purpose:

- create projection over store/soup

## `sys_projection_mount`

Purpose:

- mount projection into a cell namespace

## `sys_projection_sync`

Purpose:

- flush writeback projection changes into canonical store

## 11. Audit Syscalls

## `sys_audit_subscribe`

Purpose:

- subscribe to audit stream

## `sys_audit_read`

Purpose:

- read audit events

## `sys_audit_emit_user`

Purpose:

- emit structured user/runtime event into current audit scope

## 12. Time Syscalls

## `sys_time_now`

## `sys_time_sleep`

## `sys_time_timer_create`

## Minimum MVP Syscall Set

Must exist for first bring-up:

- `sys_thread_yield`
- `sys_port_create`
- `sys_port_send`
- `sys_port_recv`
- `sys_area_create`
- `sys_area_map`
- `sys_cap_query`
- `sys_obj_identify`
- `sys_time_now`
- `sys_time_sleep`

Must exist before multi-service userspace:

- `sys_cell_create`
- `sys_proc_spawn`
- `sys_thread_create`
- `sys_cap_delegate`
- `sys_store_create`
- `sys_soup_create`
- `sys_soup_insert`
- `sys_soup_get`

## Userspace Compatibility Layer

The MVP may expose:

- libc-style wrappers
- optional POSIX-like adaptation later

But the native kernel ABI remains the syscall surface above.

## Non-Goals

- POSIX syscall parity
- Unix signals as the central coordination mechanism
- pathname-first filesystem syscalls as the primary object model

## Immediate Implementation Order

1. thread/time syscalls
2. area syscalls
3. port syscalls
4. process spawn/exit
5. capability delegation/revoke
6. store/soup create/get/insert
