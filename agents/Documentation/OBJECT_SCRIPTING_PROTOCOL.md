# QOS Object Scripting Protocol — Design Documentation

Updated: 2026-03-21.

---

## 1. Overview

QOS adopts and significantly extends the BeOS/Haiku object scripting model.
Every QOS object — windows, services, drivers, cells, tasks, stores, even
parts of the kernel control plane — is queryable and controllable through a
structured, typed, capability-gated message protocol.

This makes QOS's scripting model dramatically more powerful than POSIX shell
scripting. Where bash scripts glue together text streams from command-line
tools, QOS scripting directly addresses the live internal state of running
objects with type safety, capability enforcement, and audit trails.

---

## 2. How BeOS/Haiku Does It

Understanding the foundation is important before describing the QOS improvements.

### 2.1 The `BMessage` Scripting Protocol

BeOS invented a system where any running application — or any GUI widget
within it — is scriptable from the command line via typed `BMessage` objects.
The protocol is built into the base of the application framework, not bolted
on as an afterthought.

```mermaid
graph LR
    CLI["hey tool\n(command line)"] -->|BMessage over IPC| APP["Running Application\n(BLooper + BHandler chain)"]
    APP -->|BMessage reply| CLI
    APP -->|ResolveSpecifier()| HANDLER["Target BHandler\n(BWindow/BView/custom)"]
    HANDLER -->|GetSupportedSuites()| PROP["BPropertyInfo\n(runtime schema)"]
```

The `hey` command constructs a `BMessage`, sends it to the target application
via IPC, and prints the reply. Any application can receive these messages if
it runs a `BLooper`.

### 2.2 Verbs

The scripting protocol uses a fixed set of verbs mapped to `BMessage::what`
constants:

| Verb | BMessage what | Description |
|------|--------------|-------------|
| `get` | `B_GET_PROPERTY` | Read a property value |
| `set` | `B_SET_PROPERTY` | Write a property value |
| `do` | `B_EXECUTE_PROPERTY` | Invoke a command/action |
| `count` | `B_COUNT_PROPERTIES` | Count items in a collection |
| `create` | `B_CREATE_PROPERTY` | Create a new object/item |
| `delete` | `B_DELETE_PROPERTY` | Delete an object/item |
| `getsuites` | `B_GET_SUPPORTED_SUITES` | Introspect all scriptable properties |
| `quit` | `B_QUIT_REQUESTED` | Ask the app to quit |

`hey` also accepts raw 1-4 character message codes for application-defined commands,
and can resolve named commands from the `B_GET_SUPPORTED_SUITES` reply — so
applications can expose named actions that the tool discovers at runtime.

### 2.3 Property Specifiers

A specifier chain resolves which object and property to address. Specifiers
compose to navigate nested object hierarchies:

| Specifier Form | Example | Meaning |
|----------------|---------|---------|
| Direct | `Title` | The `Title` property of the target |
| Index | `View 0` | The `View` at index 0 |
| Reverse index | `View -1` | The last `View` |
| Range | `View 1 to 3` | Views 1 through 3 |
| Name | `View "Toolbar"` | The `View` named "Toolbar" |
| `of` chain | `Title of Window 0` | Navigate: Window 0, then its Title |
| `let ... do` | `let Messenger of Canvas 0 do set ...` | Resolve a messenger, then script through it |

```mermaid
sequenceDiagram
    participant hey
    participant Application
    participant BLooper
    participant BWindow
    participant BView

    hey->>Application: B_GET_PROPERTY "Title" of Window 0
    Application->>BLooper: dispatch scripting message
    BLooper->>BLooper: ResolveSpecifier("Window", index=0)
    BLooper->>BWindow: forward message (specifier consumed)
    BWindow->>BWindow: ResolveSpecifier("Title")
    BWindow-->>hey: reply { result: "My Window" }
```

### 2.4 `BHandler::ResolveSpecifier`

Every `BHandler` subclass can implement:

```cpp
BHandler* BHandler::ResolveSpecifier(
    BMessage* message,
    int32     index,
    BMessage* specifier,
    int32     what,        // specifier type (direct/index/name/range)
    const char* property
);
```

This method is called during message dispatch. It:
1. Examines the current specifier (property name + type)
2. Returns `this` if it handles the property itself
3. Returns another `BHandler*` to delegate further
4. Returns `NULL` with an error reply for unknown properties

The looper walks the specifier stack, calling `ResolveSpecifier` at each
level, consuming one specifier per hop, until the final target is reached.

### 2.5 `BHandler::GetSupportedSuites`

```cpp
status_t BHandler::GetSupportedSuites(BMessage* data);
```

Responds to `B_GET_SUPPORTED_SUITES` by appending to `data`:
- `"suites"`: array of `B_STRING_TYPE` suite names (e.g. `"suite/vnd.Be-handler"`)
- `"messages"`: array of `B_PROPERTY_INFO_TYPE` blobs (full `BPropertyInfo` records)

`BPropertyInfo` encodes for each scriptable property:
- Property name
- Supported verbs (commands)
- Supported specifier types
- Value types (return and parameter types)
- Usage documentation string

This is a **live runtime schema**. Running `hey <App> getsuites` gives you a
complete description of everything the application exposes to scripts — including
application-defined commands not in the standard verb set.

### 2.6 Built-in Properties on Every Handler

Every `BHandler` (and therefore every `BLooper`, `BWindow`, `BApplication`,
`BView`) inherits three scriptable properties for free:

| Property | Verb | Returns |
|----------|------|---------|
| `Suites` | `get` | Full BPropertyInfo schema |
| `Messenger` | `get` | A `BMessenger` to this handler |
| `InternalName` | `get` | The handler's name string |

The `Messenger` property is particularly powerful: `let ... do` in `hey`
first fetches a `BMessenger` from one application, then uses it to script
a second application through that messenger — enabling cross-application
scripting without knowing the second app's signature in advance.

### 2.7 Observer Pattern

`BHandler` also includes a publish/subscribe observer model. Other handlers
can register to observe specific `what` codes and receive notifications when
the handler calls `SendNotices(what, message)`. This is the model for live
reactive scripting: watch a property, get notified on change.

### 2.8 Limitations of the BeOS Model

| Limitation | Impact |
|------------|--------|
| No access control | Any process can script any app it can find by name or team ID |
| Trust is binary | Either a process can reach the app (all rights) or it can't (no rights) |
| No audit trail | No record of who changed what, when |
| Single machine only | `BMessenger` is local-only; cross-machine scripting requires manual network code |
| No rollback | Scripted state changes are permanent |
| Type system is flat | Message data types are limited to the fixed BMessage type constants |
| Discovery limited | `B_GET_SUPPORTED_SUITES` works but not universally implemented |

---

## 3. QOS Object Scripting Protocol

QOS inherits the power of the BeOS model and removes all of its limitations.

### 3.1 Design Goals

1. **Every live QOS object is scriptable** — ports, threads, cells, tasks,
   stores, projections, devices, principals, audit streams.
2. **Capability-gated access** — scripting a property requires the appropriate
   capability right. No capability, no access, regardless of trust level.
3. **Remote execution over secure channel** — the same scripting protocol
   works over the network, authenticated by the cell's principal.
4. **Agent-native integration** — the scripting protocol is first-class for
   AI agent use: typed, introspectable, audited, with rollback.
5. **Full audit trail** — every scripted mutation is recorded to an audit stream.
6. **Transactional rollback** — scripted state changes can be bundled into
   atomic transactions that roll back on failure.
7. **Cross-cell queries** — cells can expose read-only property views to
   other cells through explicitly granted capabilities.

### 3.2 Architecture

```mermaid
graph TD
    SHELL["qsh / agent / remote client"] -->|qos_msg_t scripting message| BROKER["Capability Broker\n(issues scoped property caps)"]
    BROKER -->|capability check| CAP_TABLE["Capability Table"]
    BROKER -->|forward with rights| DISPATCHER["Object Scripting Dispatcher\n(per-cell, per-object)"]
    DISPATCHER -->|ResolveSpecifier| TARGET["Target Object Handler\nqos_scripting_handler_t"]
    TARGET -->|reply| DISPATCHER
    DISPATCHER -->|audit record| AUDIT["Audit Stream\n(append-only)"]
    DISPATCHER -->|reply| SHELL

    TARGET --> STORE["Object Store\n(soup query / property read)"]
    TARGET --> KERNEL["Kernel Objects\n(threads, ports, cells, devices)"]
    TARGET --> USERSPACE["Userspace Services\n(window server, audio, network stack)"]
```

### 3.3 Scripting Message Format

QOS scripting reuses the existing `qos_msg_t` / port IPC infrastructure.
Scripting messages are regular QOS port messages with a well-known verb in
the header and a specifier stack in the payload.

```c
/* Scripting verbs — in qos_msg_header_v0_t::verb */
#define QOS_SCRIPT_GET       0x01   /* read a property */
#define QOS_SCRIPT_SET       0x02   /* write a property */
#define QOS_SCRIPT_DO        0x03   /* invoke an action */
#define QOS_SCRIPT_COUNT     0x04   /* count items in a collection */
#define QOS_SCRIPT_CREATE    0x05   /* create a new object */
#define QOS_SCRIPT_DELETE    0x06   /* delete an object */
#define QOS_SCRIPT_WATCH     0x07   /* subscribe to property change events */
#define QOS_SCRIPT_UNWATCH   0x08   /* unsubscribe */
#define QOS_SCRIPT_INTROSPECT 0x09  /* get supported properties (like GETSUITES) */
#define QOS_SCRIPT_TRANSACT  0x0A   /* begin/commit/rollback a scripting transaction */
```

### 3.4 Capability-Gated Property Access

Every scriptable property belongs to a **property suite**. Suites are
first-class capability targets, just like ports:

```mermaid
flowchart TD
    REQUEST["Script Request\nSET WindowTitle to 'foo'"] --> CHECK["Resolve cap for\nobject property suite"]
    CHECK --> CAP{"Capability\ncheck"}
    CAP -- "has QOS_RIGHT_PROP_WRITE" --> DISPATCH["Dispatch to handler"]
    CAP -- "no right" --> ERR["QOS_ERR_NO_RIGHTS\n(returned to caller)"]
    DISPATCH --> AUDIT["Append audit record:\nwho, what, when, from, to-value"]
    DISPATCH --> EXEC["Execute mutation"]
```

Capability rights for scripting:

| Right | Meaning |
|-------|---------|
| `QOS_RIGHT_PROP_READ` | Read properties of the object |
| `QOS_RIGHT_PROP_WRITE` | Write/mutate properties |
| `QOS_RIGHT_PROP_DO` | Invoke actions |
| `QOS_RIGHT_PROP_WATCH` | Subscribe to property change events |
| `QOS_RIGHT_PROP_CREATE` | Create child objects |
| `QOS_RIGHT_PROP_DELETE` | Delete child objects |
| `QOS_RIGHT_PROP_INTROSPECT` | Read the property schema |

These rights can be scoped further to **specific property names** within a
suite — so a capability can grant read access to `Title` but not `SecurityKey`.

### 3.5 The Property Suite System

Each QOS object type publishes a **property suite** — equivalent to
`BPropertyInfo` but richer:

```c
typedef struct qos_property_info {
    const char        *name;           /* property name */
    uint32_t           verbs;          /* bitmask of QOS_SCRIPT_* verbs */
    uint32_t           specifier_types; /* bitmask of supported specifier forms */
    qos_type_id_t      value_type;     /* typed: not a flat BMessage type code */
    qos_rights_t       min_rights;     /* minimum capability right required */
    bool               audited;        /* whether mutations are audit-logged */
    bool               transactional;  /* whether mutations can be rolled back */
    const char        *description;    /* human-readable doc string */
} qos_property_info_t;
```

```mermaid
classDiagram
    class qos_scripting_suite_t {
        const char* suite_name
        const char* suite_uri
        qos_version_t version
        qos_property_info_t* properties
        uint32_t property_count
    }
    class qos_scripting_handler_t {
        qos_object_id_t object_id
        qos_scripting_suite_t** suites
        ResolveSpecifier()
        GetSupportedSuites()
        HandleScriptMessage()
    }
    qos_scripting_handler_t --> qos_scripting_suite_t : exposes one or more
    qos_scripting_suite_t --> qos_property_info_t : array of properties
```

Every kernel object type ships a canonical suite. Userspace service objects
register suites through the scripting broker.

### 3.6 Remote Scripting

QOS scripting messages are **port messages** — and ports can be tunnelled
over the network through the distributed IPC layer (Phase 3+). This is a
direct consequence of the design: once you have a capability to a remote
port, scripting through it works identically to local scripting.

```mermaid
sequenceDiagram
    participant Agent as "Remote Agent\n(authenticated by principal)"
    participant Transport as "Secure Transport\n(TLS + mutual auth)"
    participant Gateway as "Cell Gateway\n(receives remote caps)"
    participant Dispatcher as "Local Scripting Dispatcher"

    Agent->>Transport: QOS_SCRIPT_GET "CPULoad" of Cell "web-frontend"
    Transport->>Gateway: authenticated scripting message
    Gateway->>Gateway: verify principal capability
    Gateway->>Dispatcher: forward to target cell
    Dispatcher-->>Agent: reply { result: 0.34 }
```

The session key is bound to a principal capability. The gateway checks that
the remote caller's principal was granted `QOS_RIGHT_PROP_READ` for the
target cell's metrics suite. No special remote-scripting API — it is the
same message protocol.

### 3.7 Agent-Native Scripting

For AI agent use, QOS scripting provides features beyond human-interactive
shell use:

#### Introspection-first workflow

An agent discovers what any object does before touching it:

```
qsh> introspect Cell "storage-service"
→ Suite: suite/qos.cell.service (v2)
  Properties:
    Status           [get]         → enum { running, stopped, degraded }
    ActiveConnections [get]        → uint32
    StorageUsed      [get, watch]  → uint64 (bytes)
    MaxConnections   [get, set]    → uint32  (requires PROP_WRITE)
    Restart          [do]          → (requires PROP_DO)
    SnapshotNow      [do]          → (requires PROP_DO)
```

The agent receives a typed, structured schema — not a man page. It can reason
about what operations are safe, what capabilities it holds, and plan a
sequence of actions.

#### Watch + react

```
qsh> watch StorageUsed of Cell "storage-service"
→ subscribed (token: 0xA3B7)
→ event: StorageUsed changed 10GB → 10.4GB
→ event: StorageUsed changed 10.4GB → 10.8GB
```

Watch events arrive as typed port messages. An agent can subscribe to
multiple objects, receive change events in a unified port, and react in
real time without polling.

#### Transactional mutation

```
qsh> transact begin
qsh>   set MaxConnections of Cell "web-frontend" to 200
qsh>   set MaxConnections of Cell "api-backend" to 400
qsh> transact commit
→ transaction 0x7F committed: 2 mutations applied
```

If either mutation fails, neither takes effect. The kernel's scripting
dispatcher holds the pre-change snapshot until commit or rollback.

```mermaid
stateDiagram-v2
    [*] --> OPEN : transact begin
    OPEN --> OPEN : add mutation
    OPEN --> COMMITTED : transact commit\n(all succeed)
    OPEN --> ROLLED_BACK : transact rollback\n(explicit or error)
    COMMITTED --> [*]
    ROLLED_BACK --> [*]
```

### 3.8 Cross-Cell Property Queries

A cell can grant a narrowly-scoped property capability to another cell.
This enables monitoring, orchestration, and AI agent observability without
breaking cell isolation:

```mermaid
flowchart LR
    MONITOR_CELL["Monitor Cell\n(agent runner)"] -->|"cap: PROP_READ 'Metrics' suite"| FRONTEND["web-frontend Cell"]
    MONITOR_CELL -->|"cap: PROP_READ 'Metrics' suite"| BACKEND["api-backend Cell"]
    MONITOR_CELL -->|"cap: PROP_READ 'Metrics' suite"| DB_CELL["db-primary Cell"]

    FRONTEND -->|"read-only metrics"| MONITOR_CELL
    BACKEND -->|"read-only metrics"| MONITOR_CELL
    DB_CELL -->|"read-only metrics"| MONITOR_CELL
```

The monitor cell never gets `PROP_WRITE` rights. It cannot mutate the cells
it observes. The capability broker issues these scoped caps during cell
configuration. This is the foundation of the system health dashboard and
AI operations agents.

### 3.9 Audit Trail

Every scripted mutation that affects persistent state is appended to an
audit stream. The audit record format:

```c
typedef struct qos_audit_script_record {
    uint64_t         timestamp_ns;     /* kernel monotonic clock */
    qos_object_id_t  actor_principal;  /* who performed the action */
    qos_object_id_t  target_object;    /* which object was mutated */
    const char      *property_name;    /* which property */
    uint32_t         verb;             /* QOS_SCRIPT_SET / DO / CREATE / DELETE */
    qos_object_id_t  source_cell;      /* from which cell */
    qos_value_t      old_value;        /* pre-mutation snapshot (for SET) */
    qos_value_t      new_value;        /* post-mutation value (for SET) */
    uint64_t         transaction_id;   /* 0 if not in a transaction */
} qos_audit_script_record_t;
```

The audit stream is a first-class QOS object. It can be read by principals
with `QOS_RIGHT_READ` on the audit stream — typically the system monitor,
AI operations agents, and the maintenance shell.

### 3.10 The `qsh` Shell

`qsh` is the QOS native shell. Unlike bash, it is not a text-processing
language — it is a **typed object scripting language**. Every variable in
`qsh` is a typed QOS value. Assignment and reading go through the scripting
protocol.

```
# BeOS hey equivalent:
hey Tracker get Name of Entry 0 of Poses of Window "Tracker"

# QOS qsh equivalent:
get Name of Entry 0 of Collection "Documents" in Store "user-store"
```

```
# Shell scripting — set a service property and check it
set MaxConnections of Cell "api-backend" to 500
count of ActiveConnections of Cell "api-backend"

# Watch a property change and trigger an action
watch StorageUsed of Cell "db-primary" | do Compact of Cell "db-primary" when StorageUsed > 80%
```

`qsh` differences from BeOS `hey`:

| Feature | `hey` (BeOS) | `qsh` (QOS) |
|---------|--------------|-------------|
| Target discovery | By app name or team ID | By object ID or cell/name |
| Access control | None (any process can script any app) | Capability required |
| Type system | Flat BMessage types | Full QOS typed value system |
| Remote targets | Not supported | First-class (same syntax) |
| Watch/subscribe | Not supported | `watch` keyword |
| Transactions | Not supported | `transact` block |
| Audit | None | Automatic for all mutations |
| Rollback | Not supported | `transact rollback` |
| Introspection | `getsuites` | `introspect` (richer schema) |
| Pipelining | Limited (-o flag) | Native value pipeline |
| Agent integration | None | First-class (typed events + async) |

---

## 4. Implementation Plan

### Phase 2 (Kernel control plane)

- Define `qos_scripting_suite_t` and `qos_property_info_t` types in a new
  `kernel/include/qos/kernel/scripting.h`
- Register canonical suites for: Cell, Process, Thread, Port, Area objects
- Implement `sys_scripting_*` syscall family (introspect, get, set, do)
- Integrate with capability table: property suite caps issued by broker

### Phase 3 (Userspace + remote)

- `qsh` shell MVP: typed interactive scripting, introspect, get, set, do, watch
- Remote scripting over secure port tunnel (cell gateway)
- Transaction support (kernel-side snapshot + commit/rollback)

### Phase 4 (Agent integration)

- Agent SDK exposes scripting protocol as typed async API
- AI agent can subscribe to watch events, execute transactions, query audit streams
- Cross-cell read-only property cap issuance via broker policy

---

## 5. Comparison Summary

```mermaid
graph LR
    subgraph BeOS["BeOS / Haiku"]
        B1["hey tool\n(text shell)"]
        B2["BMessage IPC\n(local only)"]
        B3["BHandler::ResolveSpecifier\n(manual per-class)"]
        B4["BPropertyInfo\n(flat schema)"]
        B5["No access control"]
        B6["No audit"]
        B7["No remote"]
        B8["No rollback"]
    end

    subgraph QOS_BOX["QOS"]
        Q1["qsh / agent SDK\n(typed pipeline)"]
        Q2["Port message IPC\n(local + remote)"]
        Q3["qos_scripting_handler_t\n(registered suites)"]
        Q4["qos_property_info_t\n(typed + versioned schema)"]
        Q5["Capability rights per property"]
        Q6["Append-only audit stream"]
        Q7["Remote via cell gateway"]
        Q8["Transactional rollback"]
        Q9["Watch/subscribe events"]
        Q10["Agent-native introspection"]
    end

    BeOS --> QOS_BOX
```

---

## 6. References

- `hey.cpp`: `research/haiku/haiku/src/bin/hey.cpp` — BeOS `hey` tool implementation
- `Handler.cpp`: `research/haiku/haiku/src/kits/app/Handler.cpp` — `BHandler` scripting dispatch
- `Handler.h`: `research/haiku/haiku/headers/os/app/Handler.h` — `BHandler` API
- `PORT_MESSAGE_FORMAT_SPEC.md`: QOS port message format
- `KERNEL_OBJECT_MODEL_SPEC.md`: QOS kernel object model
- `CELL_CAPABILITY_MODEL_SPEC.md`: Capability system
- `SYSCALL_SURFACE_SPEC.md`: Syscall surface including scripting family
