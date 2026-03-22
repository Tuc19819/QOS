# Cell And Capability Model Specification v0

## Purpose

This document defines:

- the native isolation model (`cell`)
- the authority model (`capability`)

This is the answer to the questions:

- jails vs containers
- Unix permissions vs more explicit authority
- how to support humans, services, agents, and remote edge control safely

## Core Decision

The system will use:

- **cells** as the primary administrative and isolation boundary
- **capabilities** as the primary authority and delegation mechanism

This rejects:

- container-image formats as kernel ontology
- path-only authorization
- process ambient authority as the default

## Cell Model

## What a cell is

A cell is a kernel-recognized domain that groups:

- processes and services
- local namespaces
- ports exposed internally or externally
- attached stores and projections
- resource quotas
- network scope
- device grants
- policy bundles
- audit streams
- agent execution rules

It is conceptually closer to a FreeBSD jail than to a Linux container stack.

## What a cell is not

A cell is not:

- just a process group
- just a cgroup/namespace bundle
- just an image runtime
- just a VM

Cells may later host compatibility runtimes, but the cell primitive is more fundamental.

## Cell classes

The MVP should define these cell classes:

### 1. `system`

- bootstrap services
- device manager
- storage manager
- policy manager

### 2. `service`

- long-running daemon set
- network services
- replication services

### 3. `user`

- interactive applications
- shell instances
- local agents

### 4. `maintenance`

- recovery
- repair
- deep inspection
- emergency override

## Cell resources

A cell may own or scope:

- CPU shares and caps
- memory ceiling
- store quota
- network endpoints
- mounted projections
- device access list
- service registry

## Cell namespaces

Each cell should have:

- service namespace
- object name registry
- projection mount namespace
- configuration namespace

The namespace is not the security model. It is a discovery and convenience layer.

## Cell lifecycle

States:

- `creating`
- `alive`
- `frozen`
- `stopping`
- `destroyed`

Operations:

- create
- start
- stop
- freeze
- thaw
- snapshot
- destroy

## Cell networking

The architecture must allow:

- host-shared networking for MVP
- cell-scoped virtual networking later
- selective port/service export
- explicit ingress policy
- explicit egress policy

MVP recommendation:

- start with host-managed networking plus per-cell policy hooks
- avoid building full virtual networking before the rest of the system exists

## Device grants

Devices are not ambiently visible to every process.

Grants should be:

- per-cell
- typed
- revocable
- auditable

Grant classes:

- readonly
- readwrite
- configure
- exclusive attach

## Capability Model

## What a capability is

A capability is a delegable authority-bearing handle to a target object.

A capability binds:

- target object
- allowed rights
- holder
- delegation policy
- optional expiry/revocation state

## Why capabilities

Capabilities are the correct model for this OS because:

- agents need explicit delegated authority
- remote operations need least privilege
- object stores need object-level authorization
- path names are insufficient
- Unix user/group/mode is too coarse

## Capability fields

Minimum fields:

- `capability_id`
- `target_object_id`
- `target_type`
- `rights_mask`
- `holder_principal_id` or `holder_process_id`
- `delegable`
- `attenuation_rules`
- `expiry_policy`
- `revocation_state`

## Rights taxonomy

Baseline rights:

- `discover`
- `inspect`
- `read`
- `write`
- `configure`
- `signal`
- `suspend`
- `resume`
- `attach`
- `destroy`
- `delegate`
- `own`

Additional target-specific rights:

- `send` / `recv` for ports
- `snapshot` / `replicate` / `project` for stores
- `mount` for projections
- `grant` for devices
- `spawn` for cells/processes

## Capability attenuation

Delegation should support attenuation.

Example:

- a maintenance principal has `inspect + write + snapshot + destroy` on a store
- it delegates to an agent only `inspect + snapshot`

Delegation must never silently increase rights.

## Capability propagation

Capabilities can be propagated by:

- process spawn
- port message transfer
- cell bootstrap configuration
- remote control-plane delegation

Every propagation must produce an audit event.

## Revocation

Revocation is mandatory.

Revocation classes:

- immediate revoke
- revoke on expiry
- revoke on cell stop
- revoke on policy change
- revoke on network disconnect for remote delegated agents

## Principals

Capabilities attach to principals as well as processes.

Principal classes:

- human user
- system service
- local autonomous agent
- remote delegated agent
- maintenance authority

This matters because a process may execute on behalf of a principal that needs independent audit identity.

## Policy Model

Policies shape what capabilities may be created or used.

Policy examples:

- no remote delegation of maintenance capabilities
- no device grants to untrusted agents
- no store write access outside assigned soups
- no cross-cell attach without explicit broker approval

## Brokers

The system should use broker services for high-risk capabilities.

Examples:

- device broker
- projection mount broker
- network export broker
- remote control broker

Brokers can:

- validate policy
- issue attenuated capabilities
- log issuance
- revoke later

## Relationship Between Cells And Capabilities

Cells define the isolation context.
Capabilities define authority within and across those contexts.

Rules:

- A process cannot escape its cell because it holds a capability to an object in another cell unless policy allows cross-cell operations.
- Cross-cell operations should usually go through ports and brokered capabilities.
- Maintenance cells may hold broader rights, but these must be explicit and auditable.

## Human, Agent, And Remote Control

The architecture must support:

- local user control
- local autonomous agents
- remote delegated agents
- edge fleet control
- IoT command execution

Required properties:

- every remote command is attributable
- every delegated capability is revocable
- every side effect is logged
- dangerous actions are policy-gated

## Maintenance Mode

Maintenance mode is a distinct cell class with elevated capabilities.

Properties:

- explicit entry
- physical or cryptographic authorization
- mandatory audit logging
- strong visual/system indication
- time-limited or task-limited elevated sessions when possible

This is how the design keeps TempleOS-like direct control available without making the full system unsafe by default.

## MVP Scope

The MVP must implement:

- cell creation/destruction
- per-cell process scoping
- resource quotas
- capability issuance
- capability delegation with attenuation
- capability revocation
- audit events for use and delegation
- maintenance cell class

MVP may defer:

- virtual network stacks
- live migration
- distributed revocation propagation beyond one node

## Mandates

- **Cells are the native isolation boundary.**
- **Capabilities are the native authority model.**
- **No ambient global authority by default.**
- **Every delegated authority must be revocable.**
- **Every cross-cell privileged action must be auditable.**
- **Maintenance power must be explicit, not ambient.**

## Immediate Implementation Plan

1. Define cell kernel structures and lifecycle state machine.
2. Define capability binary representation and rights masks.
3. Implement capability table lookup in kernel.
4. Implement basic cell-scoped process spawning.
5. Implement port transfer of attenuated capabilities.
6. Implement audit events for issue, use, and revoke.
