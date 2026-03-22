# QOS AI Agent Integration — Architecture

Updated: 2026-03-21.

---

## 1. The Core Problem

Current LLM interfaces (HTTP REST APIs, tool calling, MCP) work and produce
useful results. But they treat the AI as an **external service** rather than
a **first-class participant in the system**. That is the architectural gap.

Today when an agent acts on a computer, the OS sees a process making syscalls.
It has no idea:

- Whether the action was human-directed or AI-directed
- What the agent was authorized to do versus what it is actually doing
- Who delegated what authority to which agent
- How to reverse what the agent did

This forces a choice between giving the agent full credentials (all-or-nothing)
or building a custom permissions layer in every application. Neither is correct.

---

## 2. The Model-Location Problem

The future split between local models, local server-based models, and cloud
APIs is uncertain. The practical reality:

| Model location | Quality | Privacy | Latency | Cost |
|----------------|---------|---------|---------|------|
| Cloud API | Frontier | Data leaves device | ~200-500ms | Per token |
| Local server (Ollama, etc.) | Competitive | Stays local | ~50-200ms | Hardware |
| Local on-device | Limited | Fully local | Variable | Hardware upfront |

The right answer for an OS is to be **neutral about model location**. Treat
the model as a service behind a port, not a hardcoded API endpoint. Whether
the model runs in the same cell, a different cell on the same machine, or
across the network, the calling convention should be identical. QOS's
port/IPC model is well-suited for this.

---

## 3. What Is Missing — Five Primitives Not Yet Built

### 3.1 Agent as a First-Class Kernel Principal

An agent should not be just a process. It should be a **principal** with:

- A bounded capability set (can read documents in cell X, cannot send email)
- An identity (who authorized this agent, when, with what scope)
- A live audit trail the user can inspect and terminate at any time
- Revocable delegation — the user can always pull the agent's capabilities

```mermaid
graph TD
    USER["Human Principal\n(user)"]
    BROKER["Capability Broker\n(issues scoped agent caps)"]
    AGENT["Agent Principal\n(bounded + audited)"]
    CELL["Target Cell\n(application or service)"]
    AUDIT["Audit Stream\n(every action logged)"]

    USER -->|"delegates via broker\n(scope + expiry)"| BROKER
    BROKER -->|"capability bundle"| AGENT
    AGENT -->|"acts within bounds"| CELL
    AGENT -->|"every action appended"| AUDIT
    USER -->|"can inspect, pause, revoke\nat any time"| AGENT
```

This is QOS's `principal` object type connected to an agent policy model.

### 3.2 Structured Ambient Context

Agents that need system context currently resort to screen scraping, file
reads, or explicit tool calls. That is fragile and grants excessive access.

What should exist: a typed event stream the agent subscribes to — using
the scripting protocol's `QOS_SCRIPT_WATCH` verb — delivering events like:

- "user opened document X in cell Y"
- "application Z moved to foreground"
- "battery below 20%"
- "network condition changed"
- "file in store S was modified"

The agent receives the context it needs without being granted broad read access
to the system. The events are typed, not text. The capability to subscribe to
a specific suite's watch events is itself capability-gated.

```mermaid
sequenceDiagram
    participant Agent
    participant ScriptingDispatcher
    participant SystemSuites

    Agent->>ScriptingDispatcher: WATCH "FocusedDocument" of Suite "system.workspace"
    ScriptingDispatcher->>ScriptingDispatcher: check: agent has PROP_WATCH right
    ScriptingDispatcher-->>Agent: subscription token
    SystemSuites->>ScriptingDispatcher: FocusedDocument changed → "report.md"
    ScriptingDispatcher->>Agent: typed event message { old: "notes.md", new: "report.md" }
```

### 3.3 Capability-Scoped Tool Execution

The OS should know that an action was AI-directed. Every agent action should
carry the agent's principal identity through the kernel:

```
"Agent A (authorized by principal P) called sys_port_send on port X
 in cell C at time T, transaction ID 0x7F"
```

This is not just for auditing. It enables:

| Feature | Mechanism |
|---------|-----------|
| **Rollback** | Undo everything agent A did in the last session |
| **Scope enforcement** | Agent A's cap does not include ports in cell B |
| **User override** | User can interrupt and redirect agent mid-action |
| **Accountability** | Clear record of what was AI-initiated vs. human-initiated |

### 3.4 Model-Neutral LLM Invocation Protocol

What should exist: a port-based inference protocol that works identically
regardless of where the model runs.

```mermaid
graph LR
    APP["Application Cell\n(caller)"] -->|"typed inference_request\nport message"| BROKER["LLM Broker Cell\n(system service)"]
    BROKER -->|"local model call"| LOCAL["Local Model Cell\n(llama.cpp / Ollama)"]
    BROKER -->|"or network call"| GW["Network Gateway Cell\n(cloud API proxy)"]
    LOCAL -->|"inference_response"| BROKER
    GW -->|"inference_response"| BROKER
    BROKER -->|"typed response"| APP
```

The application never knows or cares whether the model is local or remote.
The LLM broker cell routes based on policy: capability, latency requirement,
privacy classification of the context, cost budget.

**Message format (sketch):**
```c
typedef struct qos_inference_request {
    qos_msg_header_v0_t  header;        /* verb = QOS_SCRIPT_DO, property = "Infer" */
    uint32_t             model_hint;    /* preferred model class; broker may override */
    uint32_t             max_tokens;
    uint32_t             context_size;  /* bytes of context in following descriptor */
    qos_msg_desc_v0_t    context_desc;  /* area cap pointing to context text         */
    uint32_t             flags;         /* streaming, structured output, etc.        */
} qos_inference_request_t;

typedef struct qos_inference_response {
    qos_msg_header_v0_t  header;
    qos_status_t         status;
    uint32_t             tokens_used;
    uint32_t             finish_reason; /* stop, length, tool_call, etc.             */
    qos_msg_desc_v0_t    output_desc;   /* area cap pointing to output text          */
} qos_inference_response_t;
```

Context is passed as an area cap, not inline payload, so large context
windows don't hit the 128-byte inline limit.

### 3.5 Persistent Agent Memory in the Object Store

An agent's "memory" should be a **soup** — a typed, queryable, durable
collection — not an external vector database the agent manages itself.

```mermaid
classDiagram
    class AgentMemorySoup {
        soup_id: qos_object_id_t
        schema: AgentMemoryEntry
        index: by_relevance_score
        index: by_timestamp
        index: by_source_cell
    }
    class AgentMemoryEntry {
        entry_id: qos_object_id_t
        timestamp_ns: uint64_t
        source_cell: qos_object_id_t
        content_type: enum
        content: blob
        relevance_score: float32
        tags: string[]
    }
    AgentMemorySoup --> AgentMemoryEntry : contains
```

Properties:
- The agent has read/write access within its capability bounds
- The **user** can inspect, edit, or wipe the memory at any time
- Retention policies are set by the cell's policy bundle (e.g., "max 90 days")
- Memory is backed up and restored with the rest of the system state — no
  separate vector DB infrastructure required

---

## 4. The Deeper Problem: Three Separated Interfaces

The current paradigm has three separate interaction interfaces with no
coherent model connecting them:

```mermaid
graph LR
    H["Human"]
    AI["AI / LLM"]
    OS["Computer / OS"]

    H -->|"GUI / CLI"| OS
    H -->|"chat / API"| AI
    AI -->|"tool calling / MCP"| OS

    style H fill:#f9f,stroke:#333
    style AI fill:#bbf,stroke:#333
    style OS fill:#bfb,stroke:#333
```

None of these are unified. The human has no first-class way to observe what
the AI is doing to the computer. The computer cannot distinguish AI-directed
actions from human-directed ones. The AI has no persistent, system-managed
context about the human's state.

### What QOS enables instead

```mermaid
graph TD
    H["Human Principal"]
    BROKER["Capability Broker"]
    AGENT["Agent Principal\n(scoped + auditable)"]
    LLM_BROKER["LLM Broker Cell\n(model-neutral)"]
    CELLS["Application / Service Cells"]
    AUDIT["Audit Stream"]
    MEMORY["Agent Memory Soup"]

    H -->|"delegate via broker"| BROKER
    BROKER -->|"bounded capability bundle"| AGENT
    AGENT -->|"scripting protocol\n(typed, capability-gated)"| CELLS
    AGENT -->|"inference requests\n(port messages)"| LLM_BROKER
    LLM_BROKER -->|"routes to local or cloud"| LLM_BROKER
    AGENT <-->|"read/write within bounds"| MEMORY
    AGENT -->|"every action"| AUDIT
    H -->|"inspect / pause / revoke\nvia qsh"| AGENT
    H -->|"inspect memory\nvia qsh"| MEMORY
    H -->|"read audit trail\nvia qsh"| AUDIT
```

The human, the AI, and the OS are all **participants in the same
capability-gated, audited, observable system**. No part of this requires
screen scraping, credential sharing, or trusting the agent with more than
it needs.

---

## 5. Human-in-the-Loop Interrupt Protocol

Agents need a first-class way to pause and request human attention. Humans
need a first-class way to interrupt agents mid-action. This is distinct from
IPC — it is an **attention model**.

```mermaid
stateDiagram-v2
    [*] --> RUNNING : agent starts task
    RUNNING --> PAUSED : human interrupt\n(or agent requests input)
    PAUSED --> RUNNING : human resumes
    PAUSED --> ROLLED_BACK : human rejects\n(transaction rolled back)
    RUNNING --> COMPLETED : task finished
    RUNNING --> ROLLED_BACK : error + rollback
    COMPLETED --> [*]
    ROLLED_BACK --> [*]
```

Implementation in QOS:
- Agent tasks are wrapped in scripting transactions (Phase 3 scripting protocol)
- The agent can send a `QOS_SCRIPT_DO "RequestAttention"` message to the
  user attention port — a well-known port in the user's cell
- The human's shell displays the attention request; human responds with
  resume or rollback
- Until the human responds, the transaction is held open (agent's capabilities
  are not exercised further)

---

## 6. What Exists Today vs. What Needs to Be Built

### What QOS already has (correct foundation)

| Primitive | Phase | How it serves agent integration |
|-----------|-------|----------------------------------|
| Capabilities | Phase 0 | Bounded, delegable, revocable authority |
| Cells | Phase 2 | Isolation boundary for agent processes |
| Ports + typed messages | Phase 1 | Universal communication including model invocation |
| Audit streams | Phase 0 (type defined) | Every action loggable |
| Scripting protocol | Spec complete | Control plane + ambient context via WATCH |
| Object store / soups | Phase 3 | Agent memory substrate |

### What needs to be built (Phase 4/5)

| Component | Phase | Description |
|-----------|-------|-------------|
| **Agent principal policy** | Phase 4 | Broker-issued capability bundles for agents, with expiry and scope |
| **LLM broker cell** | Phase 4 | Model-neutral inference routing (local / server / cloud) |
| **Ambient context suite** | Phase 4 | System-wide property suites for workspace, focus, device state |
| **Human-in-the-loop port** | Phase 5 | Standard attention-request protocol between agents and user shell |
| **Agent memory soup schema** | Phase 5 | Standard schema for agent working memory in object store |
| **Inference message format** | Phase 4 | Typed port messages for context + response (area-backed) |

---

## 7. Key Design Mandates

1. **The OS does not know about transformer weights or token budgets.** It
   knows about principals, capabilities, ports, and audit streams. The AI is
   a service behind a port.

2. **Model location is a routing detail.** The application cell sends a
   typed port message. Whether that reaches a local quantized model or
   GPT-4 is the LLM broker's decision, based on policy.

3. **Every agent action is auditable by the user.** The audit stream is
   a first-class object. The user has a capability to read it. This is
   non-negotiable.

4. **The user can always revoke.** Agent principal capabilities have an
   expiry and can be revoked at any time through the scripting protocol.
   `qsh> set RevocationState of Principal "my-agent" to revoked` is all
   it takes.

5. **Agent memory belongs to the user.** The agent's soup is owned by the
   user's cell, not the agent. The agent has write access via capability.
   The user retains full read/write/delete rights at all times.

6. **No all-or-nothing credential sharing.** An agent that needs to send
   email gets a capability scoped to the `SendMail` action on the mail
   service port. It does not get the user's master credential. This is
   the entire point of the capability model.

---

## 8. References

- `agents/plans/OBJECT_SCRIPTING_SPEC.md` — watch/subscribe protocol used for ambient context
- `agents/plans/CELL_CAPABILITY_MODEL_SPEC.md` — capability delegation model
- `agents/plans/KERNEL_OBJECT_MODEL_SPEC.md` — principal and audit_stream object types
- `agents/plans/STORAGE_MODEL_SPEC.md` — soup model used for agent memory
- `agents/Documentation/OBJECT_SCRIPTING_PROTOCOL.md` — scripting protocol details
