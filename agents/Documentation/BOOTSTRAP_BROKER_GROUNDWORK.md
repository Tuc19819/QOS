# Bootstrap Broker Groundwork

Updated: 2026-03-22

This slice begins moving bootstrap authority toward the model described in
`consolidated_first_review.md`.

## What Changed

The bootstrap manifest now carries a fifth capability slot:

- `QOS_BOOTSTRAP_CAP_BOOTSTRAP_PORT`

During `qos_kernel_main()`, the kernel now creates a bounded port and includes
that capability in the manifest before publishing the manifest page to the init
process.

## Why This Matters

Before this slice, bootstrap seeding was entirely object-cap based:

- process self
- root-cell observe
- boot audit
- boot store

That was enough for bring-up, but it still biased startup toward direct object
authority instead of brokered coordination.

With a bootstrap port now present, the first userspace process has a concrete
message endpoint that can evolve into one of:

- a bootstrap broker
- a service-manager control port
- a service-registry rendezvous path

## What This Does Not Claim Yet

This is not yet a full broker architecture.

It does not yet provide:

- a service registry implementation
- broker process policy
- delegated startup contracts for child services
- typed bootstrap messages

It is groundwork only: the first bootstrap capability that is port-shaped
rather than object-shaped.

## Follow-on Direction

The next natural step is to define a minimal bootstrap protocol over this port,
for example:

- `REGISTER_SERVICE`
- `GET_BOOTSTRAP_STORE`
- `GET_AUDIT_STREAM`
- `SPAWN_SERVICE_CELL`

That can still be done on this machine before the project needs to move into
heavy x86 boot-debug loops for real process-CR3 execution.
