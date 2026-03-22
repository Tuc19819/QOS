# Object Scripting Protocol Specification v0

## Purpose

This document specifies the QOS object scripting protocol — the system by
which every live QOS object (kernel objects, userspace services, stores,
cells) is addressable, queryable, and controllable through a structured,
typed, capability-gated message protocol.

This is derived from the BeOS/Haiku `BMessage` scripting model but is
substantially more powerful. It replaces ad-hoc management CLIs and shell
scripting with a first-class typed protocol that is natively suited for both
human operators and AI agent use.

Full design rationale and implementation diagrams are in:
`agents/Documentation/OBJECT_SCRIPTING_PROTOCOL.md`

---

## 1. Relation to Existing Specs

This spec extends:
- `PORT_MESSAGE_FORMAT_SPEC.md` — scripting messages are port messages
- `KERNEL_OBJECT_MODEL_SPEC.md` — every kernel object type gets a property suite
- `CELL_CAPABILITY_MODEL_SPEC.md` — property suites are capability targets
- `SYSCALL_SURFACE_SPEC.md` — adds `sys_scripting_*` family

---

## 2. Core Types

```c
/*
 * Scripting verbs — stored in the message verb field.
 */
#define QOS_SCRIPT_GET        0x01
#define QOS_SCRIPT_SET        0x02
#define QOS_SCRIPT_DO         0x03
#define QOS_SCRIPT_COUNT      0x04
#define QOS_SCRIPT_CREATE     0x05
#define QOS_SCRIPT_DELETE     0x06
#define QOS_SCRIPT_WATCH      0x07
#define QOS_SCRIPT_UNWATCH    0x08
#define QOS_SCRIPT_INTROSPECT 0x09
#define QOS_SCRIPT_TRANSACT   0x0A

/*
 * Specifier types — how a property is addressed.
 */
#define QOS_SPEC_DIRECT       0x01  /* by name only */
#define QOS_SPEC_INDEX        0x02  /* by ordinal position */
#define QOS_SPEC_REV_INDEX    0x03  /* from end */
#define QOS_SPEC_RANGE        0x04  /* inclusive range */
#define QOS_SPEC_NAME         0x05  /* by string name in collection */

/*
 * Per-property capability rights (extend qos_rights_t).
 */
#define QOS_RIGHT_PROP_READ      (1u << 8)
#define QOS_RIGHT_PROP_WRITE     (1u << 9)
#define QOS_RIGHT_PROP_DO        (1u << 10)
#define QOS_RIGHT_PROP_WATCH     (1u << 11)
#define QOS_RIGHT_PROP_CREATE    (1u << 12)
#define QOS_RIGHT_PROP_DELETE    (1u << 13)
#define QOS_RIGHT_PROP_INTROSPECT (1u << 14)

/*
 * One entry in a property suite schema.
 */
typedef struct qos_property_info {
    const char        *name;
    uint32_t           verbs;           /* bitmask of QOS_SCRIPT_* */
    uint32_t           specifier_types; /* bitmask of QOS_SPEC_* */
    qos_type_id_t      value_type;
    qos_rights_t       min_rights;      /* minimum cap right to access */
    bool               audited;
    bool               transactional;
    const char        *description;
} qos_property_info_t;

/*
 * A property suite — a named, versioned collection of properties.
 * One object type may expose multiple suites.
 */
typedef struct qos_scripting_suite {
    const char             *name;           /* e.g. "suite/qos.cell.service" */
    const char             *uri;            /* stable identity URI */
    uint32_t                version;
    const qos_property_info_t *properties;
    uint32_t                property_count;
} qos_scripting_suite_t;
```

---

## 3. Standard Suites (Phase 2)

Every kernel object type ships a canonical suite registered at boot.

| Object Type | Suite Name | Key Properties |
|-------------|-----------|----------------|
| Cell | `suite/qos.cell` | Status, Name, CPUUsage, MemoryUsage, ActiveThreads, PrincipalID |
| Process | `suite/qos.process` | Status, Name, PID, MemoryMapped, ThreadCount, CellID |
| Thread | `suite/qos.thread` | Status, Name, PriorityBand, CPUTime, StackBase |
| Port | `suite/qos.port` | QueueDepth, QueueCount, Name, ObjectID |
| Area | `suite/qos.area` | Base, Size, Permissions, Name |
| Store | `suite/qos.store` | Name, SizeBytes, SoupCount, BackingPath |
| AuditStream | `suite/qos.audit` | RecordCount, EarliestTimestamp, LatestTimestamp |

---

## 4. Dispatch Protocol

### 4.1 Local dispatch

```
1. Client sends QOS_SCRIPT_* message to the object's scripting port.
   Message payload: specifier chain + value (for SET/DO).

2. Dispatcher checks:
   a. Caller holds capability for the target object's property suite.
   b. Capability includes the required right (READ/WRITE/DO/etc.).
   c. Capability includes right for the specific property (if scoped).

3. Dispatcher calls object's scripting handler:
   handler->ResolveSpecifier(message, specifier_chain)

4. Handler processes the innermost specifier and returns the result.

5. Dispatcher sends reply message to caller.

6. If mutation and audited=true: append audit record to object's cell audit stream.
```

### 4.2 Remote dispatch

Remote scripting is identical to local. The client holds a remote port
capability tunnelled through the cell gateway. From the dispatcher's
perspective, there is no difference — all authentication happened at the
gateway during capability establishment.

### 4.3 Watch dispatch

```
1. Client sends QOS_SCRIPT_WATCH with watch_port cap in payload.
2. Dispatcher registers watch_port as a subscriber for the property.
3. On each mutation: dispatcher sends QOS_SCRIPT_WATCH event message
   to watch_port with old_value and new_value.
4. Client sends QOS_SCRIPT_UNWATCH (with subscription token) to cancel.
```

---

## 5. Transaction Protocol

```
1. Client sends QOS_SCRIPT_TRANSACT with action=BEGIN.
   Dispatcher returns transaction_id.

2. Client sends scripting messages with transaction_id in header.
   Each mutation is staged (not committed): pre-change values are snapshotted.

3. Client sends QOS_SCRIPT_TRANSACT with action=COMMIT.
   All staged mutations are applied atomically.
   Audit records written with transaction_id.

4. Or client sends QOS_SCRIPT_TRANSACT with action=ROLLBACK.
   All staged mutations are discarded.
   Pre-change snapshots freed.

5. Timeout: transactions that are not committed or rolled back within
   a configurable deadline are automatically rolled back by the kernel.
```

---

## 6. Syscall Surface Addition

```c
/*
 * sys_scripting_introspect — get the property suite schema for an object.
 *
 * cap:       capability for the object (must include PROP_INTROSPECT)
 * suite_idx: which suite (0 = first; iterate until ERR_LIMIT)
 * out_suite: pointer to caller buffer; filled with qos_scripting_suite_t
 */
qos_status_t sys_scripting_introspect(qos_cap_t cap, uint32_t suite_idx,
                                       qos_scripting_suite_t *out_suite,
                                       size_t buf_size);

/*
 * sys_scripting_send — send a scripting message to an object.
 *
 * cap:        capability for the object (rights checked against verb)
 * verb:       QOS_SCRIPT_* constant
 * spec_chain: encoded specifier chain (property names + specifier types)
 * spec_count: number of specifiers
 * value:      input value (for SET/DO; NULL for GET/COUNT)
 * reply_port: port capability to receive the reply on
 */
qos_status_t sys_scripting_send(qos_cap_t cap, uint32_t verb,
                                 const qos_script_specifier_t *spec_chain,
                                 uint32_t spec_count,
                                 const qos_value_t *value,
                                 qos_cap_t reply_port);

/*
 * sys_scripting_transact — manage a scripting transaction.
 */
qos_status_t sys_scripting_transact(qos_cap_t cell_cap,
                                     uint32_t action, /* BEGIN/COMMIT/ROLLBACK */
                                     uint64_t *inout_transaction_id);
```

---

## 7. Phase Assignments

| Phase | Work |
|-------|------|
| Phase 2 | Define types; register standard suites for all kernel object types; implement sys_scripting_introspect + sys_scripting_send (local, no transactions); integrate with capability table |
| Phase 3 | qsh shell MVP; watch/subscribe; transaction support; remote scripting via cell gateway |
| Phase 4 | Agent SDK integration; cross-cell read-only prop cap issuance; AI operations tooling |

---

## 8. Key Invariants

1. **No property access without a capability.** The scripting dispatcher
   never bypasses the capability table.

2. **Audit before reply.** The audit record is written before the reply
   is sent to the caller, so the audit stream is never behind reality.

3. **Transactions are kernel-scoped.** Transaction state lives in the kernel,
   not in userspace, so a crashing client cannot leave objects in a partial
   state.

4. **Suites are versioned.** Callers can check `suite.version` to know
   whether a property they depend on is present.

5. **Remote and local are identical.** The scripting protocol is fully
   location-transparent.
