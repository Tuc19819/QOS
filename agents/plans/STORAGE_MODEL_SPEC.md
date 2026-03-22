# Storage Model Specification v0

## Purpose

This document defines the storage architecture for the new operating system.

The design goal is to avoid two failures:

- treating files and directories as the only real data model,
- or replacing them with opaque storage that is hard to inspect, debug, export, or recover.

The storage model must support:

- object-native persistence,
- human-operable inspection,
- agent-friendly queryability,
- snapshots and rollback,
- replication to edge and remote systems,
- and filesystem projections for compatibility.

## Core Decision

The canonical persistence model is:

- **store**
- containing **soups**
- containing typed **objects**

Filesystems are **projections**, not the only truth.

## Design Goals

- Stable object identity.
- Typed schemas.
- Queryable collections.
- Explicit indexes.
- Append-only audit/change history.
- Snapshots and rollback.
- Exportable file views.
- Compatibility without architecture capture.

## Storage Layers

## 1. Physical storage layer

Provides durable bytes.

Backends:

- NVMe block devices
- SATA block devices
- removable media later
- memory-backed development stores
- replicated remote store backends later

Responsibilities:

- allocation units
- checksums
- wear or failure metadata
- encryption hooks
- flush ordering

## 2. Store layer

A **store** is the root durable storage object.

A store provides:

- allocation domains
- object persistence
- soup catalog
- snapshot catalog
- journal stream
- replication metadata

Suggested properties:

- copy-on-write metadata
- content checksuming
- append-friendly journal
- crash-consistent commits

## 3. Soup layer

A **soup** is a durable typed collection.

A soup contains:

- objects of a declared schema family
- indexes
- query metadata
- retention rules
- replication policy

Conceptually this is the Newton insight carried forward, but with better observability and stronger typing than classic application-owned databases.

## 4. Object layer

A **kobject** is the atomic semantic record unit.

Object requirements:

- object ID
- schema ID
- version
- payload
- metadata
- tombstone semantics
- change provenance

## 5. Projection layer

A **projection** is a derived view over canonical objects.

Projection classes:

- filesystem projection
- package projection
- source-tree projection
- archive export projection
- readonly forensic projection

## Canonical Data Model

### Object identity

Each object has:

- `object_id`
- `schema_id`
- `version`
- `created_at`
- `updated_at`
- `writer_principal_id`
- `writer_task_id` or `writer_process_id`

### Object payload

Payload should be one of:

- structured record
- typed blob
- content-addressed blob reference
- graph edge set

### Metadata

Metadata must include:

- capability policy binding
- retention policy
- replication class
- indexing hints
- tags/labels

## Schema System

Every soup must declare a schema.

Schema requirements:

- named fields
- field types
- required/optional markers
- indexable fields
- compatibility rules
- migration path

Field classes:

- scalar
- enum
- timestamp
- binary blob
- object reference
- collection
- embedded record

## Index Model

Indexes are first-class soup components.

Supported index types for MVP:

- primary object ID index
- exact-match field index
- ordered/range index
- tag index

Planned later:

- full-text index
- vector/embedding index for agent workflows
- graph traversal index

## Transactions And Consistency

The MVP should support atomic transactions scoped to:

- one soup minimum
- one store preferred

Transaction properties:

- atomic
- durable after commit
- isolated enough to prevent torn reads of committed objects

Recommended approach:

- append-only journal
- commit record
- object-version immutability
- metadata indirection for newest visible version

## Snapshots

Snapshots are first-class.

Each store must support:

- point-in-time snapshot creation
- named snapshots
- rollback to snapshot
- readonly mounting of snapshots through projections

Snapshots must be cheap enough to use frequently.

## Replication

Replication is not optional in the long term because the target system must support:

- edge nodes
- IoT coordination
- local-first operation
- intermittent connectivity

Replication model:

- store-level replication metadata
- soup-level inclusion/exclusion rules
- object version vectors or equivalent causal metadata
- conflict policy per schema/soup

MVP replication scope:

- exportable change stream
- snapshot send/receive

## Filesystem Projections

Filesystem projections are required.

Why:

- source trees need files
- existing compilers and build tools expect files
- archives and interoperability still need file semantics
- debugging is easier with file-like exports

Projection rules:

- projection is derived from canonical objects
- projection may be readonly or read/write
- writeback projections must define mapping rules
- projection failure must not corrupt canonical store state

Filesystem projection classes:

### 1. Source projection

For:

- code
- assets
- build graphs

### 2. Package projection

For:

- software bundles
- installable artifacts

### 3. User export projection

For:

- user-chosen file interchange
- removable media export
- network file sharing later

## Blob Handling

Large blobs should not be inlined by default.

Blob storage model:

- metadata object in soup
- blob content in blob segment store
- content hash
- optional deduplication

Blob classes:

- media
- VM/container image equivalent artifacts if needed later
- binaries
- model files
- logs

## Audit And History

Every mutation should produce:

- object change event
- principal attribution
- prior version reference
- transaction ID
- timestamp

This is required for:

- rollback
- agent accountability
- replication
- debugging

## Recovery Model

Recovery must support:

- journal replay
- snapshot rollback
- projection rebuild
- index rebuild
- object tombstone repair tools
- store integrity verification

Maintenance mode must expose low-level inspection of:

- store headers
- soup catalogs
- object versions
- journal stream
- snapshots

## Security Model

Storage rights should be object-oriented, not path-oriented.

Rights examples:

- inspect store
- create soup
- write object
- snapshot store
- mount projection
- replicate store
- export object set
- destroy soup

Encryption:

- store-level encryption profile
- later per-soup and per-object class encryption

## MVP Storage Scope

The MVP must implement:

- one local store backend
- one journal format
- one soup catalog
- object insert/update/delete
- schema declaration
- primary and exact-match indexes
- snapshots
- readonly filesystem projection

If time permits in MVP:

- read/write source projection
- export/import tooling

## Deferred Features

- transparent distributed object graph
- multi-master live replication
- vector-native indexes
- globally shared object namespace across devices
- end-user arbitrary query language

## Data Model Mandates

- **Canonical state lives in stores/soups/objects, not only in files.**
- **Every canonical object must remain inspectable and exportable.**
- **Snapshots are mandatory.**
- **Filesystem projections are mandatory.**
- **Every storage mutation must be attributable.**

## Suggested MVP On-Disk Layout

At a high level:

- store superblock
- journal region
- object metadata region
- soup catalog region
- index region
- blob region
- snapshot metadata region

This does not mandate a final binary format yet, only the architectural zones.

## Immediate Implementation Plan

1. Define store superblock format.
2. Define object header and version record.
3. Define journal transaction format.
4. Define soup catalog layout.
5. Implement readonly inspection tool.
6. Implement readonly filesystem projection over one soup class.
