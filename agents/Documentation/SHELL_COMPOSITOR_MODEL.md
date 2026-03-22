# QOS Shell and Compositor Model

Updated: 2026-03-21.

---

## 1. The Core Principle

**The shell is policy, not kernel truth.**

The kernel provides: cells, ports, capabilities, audit streams, the object
scripting protocol.  It does not know what a window is, what a cursor is, or
what "the desktop" looks like.  Every shell model — tiling, floating,
document-centric, ZUI, voice, agent surface — is an application of the
kernel's primitives, not a kernel feature.

This is the correct separation.  A system that hard-codes one shell worldview
(Windows's MDI, X11's ICCCM, NeXTSTEP's workspace) becomes trapped in the
assumptions of the era it was built in.

---

## 2. Jeff Raskin's ZUI: What He Got Right and Wrong

### Background

Jeff Raskin's Zooming User Interface (ZUI), described in *The Humane Interface*
(2000) and partially implemented in Archy, proposed replacing the desktop
metaphor entirely with a single infinite pannable/zoomable canvas.  Everything
— documents, tools, history — lives at a position in this continuous 2D space.
Navigation is always pan and zoom; there are no separate "applications" or
"windows."

The lineage: Pad++ (Perlin/Fox, NYU 1993) → Raskin's Archy → commercial
descendants (Prezi, Miro, Figma, Obsidian Canvas).

### What Works

**Spatial memory is a real cognitive asset.**
People remember *where* things were spatially much better than they remember
hierarchical paths.  An infinite canvas exploits this.  Modern research
workspaces (Miro, FigJam) confirm this is not just theory.

**Semantic zooming is the most durable idea.**
The key insight is that content should change its *representation* at different
zoom levels, not merely its scale.  A city block at 1:10,000 is a polygon; at
1:500 it is a set of storefronts.  A document at thumbnail scale shows its
cover image; at reading scale shows text.  At summary scale an agent's work
log shows task names; at detail scale shows every syscall.  This is
fundamentally different from just making pixels bigger.

**No occlusion eliminates hidden state.**
Overlapping windows create hidden state: objects disappear behind other objects
and users lose track.  An infinite canvas forces everything to coexist.  For
certain categories of work — spatial planning, research synthesis, monitoring —
this is genuinely better.

**A continuous model suits agent work.**
When an AI agent is building a complex output, it creates and manipulates many
intermediate artifacts.  A canvas lets the human observe the agent's working
state spatially: what has been produced, what is in progress, what has been
discarded — without a linear transcript obscuring the structure.

### What Doesn't Work

**Pure universalism is wrong.**
Raskin's most radical claim — that one continuous space should replace all
applications — fails in practice.  Different tasks require different mental
contexts.  Writing code, composing email, watching video, and managing files
are cognitive modes that benefit from switching, not from coexisting in
one undifferentiated space.  The context switch between a terminal and a
browser is not a failure of design; it is useful.

**Text-heavy work fights it.**
Code editors, prose writers, and spreadsheet users all benefit from maximizing
vertical real estate and maintaining stable document positions.  A canvas that
the user constantly pans is at odds with line-by-line reading and editing.
The scrolling document model exists for good reasons and no amount of zoom
will replace it.

**Disorientation at scale.**
"Lost in zoom" is a real failure mode.  Without strong landmark navigation —
minimap, named anchors, spatial search — users lose their orientation as a
canvas grows.  Every real-world infinite canvas product (Miro, Figma) has had
to add exactly these affordances.  Raskin's "Leap" (incremental search as
navigation) was his intended solution; it requires that all content be
uniformly indexable, which is a strong and often incorrect assumption.

**Discovery is broken without Browse.**
In a file tree you can browse.  On an infinite canvas you cannot browse —
you can only navigate to things you already know about or search for.  For
exploratory discovery this is a significant regression.

**Performance is genuinely hard.**
Semantic zooming at arbitrary zoom levels requires re-compositing from
different data representations, not just scaling pixels.  This is tractable on
modern hardware but remains a non-trivial engineering problem for a general OS.

---

## 3. The Right Synthesis for QOS

The answer is not "ZUI everywhere" and not "ZUI never."  It is: **zooming
within contexts, not a single zooming space for everything.**

```mermaid
graph TD
    SHELL["Shell Layer\n(pluggable)"]

    SHELL --> TW["Tiling / Floating Windows\nconventional; code, terminal, browser"]
    SHELL --> DOC["Document Shell\nscrolling document; prose, spreadsheets"]
    SHELL --> CANVAS["Canvas Shell\ninfinite pan/zoom; research, agent workspace, monitoring"]
    SHELL --> AGENT["Agent Surface\nattention, confirmation, inspection"]
    SHELL --> VOICE["Voice / Command Overlay\nmodeless command entry"]

    CANVAS --> SZ["Semantic Zoom\nobject representation adapts at each scale"]
    CANVAS --> SYSVIEW["System View\ncell/process/capability hierarchy"]
    CANVAS --> AGENTVIEW["Agent Workspace View\nagent artifacts + audit spatial navigation"]
    CANVAS --> RESEARCH["Research / Synthesis View\ndocuments + notes + links"]
```

### When to use each context

| Context | Shell model | Why |
|---------|-------------|-----|
| Writing code | Tiling / floating windows | Line-oriented; stable position matters |
| Terminal / shell | Document shell | Sequential output; scrolling is correct |
| Email / prose | Document shell | Reading requires stable position |
| Research / synthesis | Canvas shell | Spatial relationships between documents |
| System monitoring | Canvas shell (semantic zoom) | Cell hierarchy navigated spatially |
| Agent work inspection | Canvas shell | Observe agent artifacts without a transcript |
| Multi-step agent confirmation | Agent surface | Attention + approval UI |
| Quick command / search | Voice / command overlay | Modeless, low friction |

The user moves between these contexts deliberately.  A context is analogous to
a focused workspace or virtual desktop — but the model inside each context
is appropriate to the task.

---

## 4. Semantic Zooming and the Object Scripting Protocol

The most original idea in QOS's ZUI variant is that **semantic zoom levels
are declared in the object scripting protocol**, not hard-coded per application.

Every kernel object type already exposes a property suite via the scripting
protocol.  Adding a `ZoomRepresentation` suite means each object can declare
how it should be represented at different zoom scales:

```
ZoomRepresentation suite {
    property "icon"       — tiny representation (thumbnail, icon glyph)
    property "summary"    — compact representation (one-line card)
    property "medium"     — key properties visible (expandable card)
    property "full"       — complete representation (all properties)
}
```

A canvas shell queries this suite for any object in view at the current zoom
level.  The compositor does the zoom/pan mechanics.  No per-application custom
zoom logic is required.  Every QOS object — cells, processes, soups, audit
streams, ports — becomes navigable and inspectable in the canvas shell without
any application having to know about the canvas.

```mermaid
sequenceDiagram
    participant Canvas as Canvas Shell
    participant ScriptingDispatcher
    participant Cell as Cell Object

    Canvas->>ScriptingDispatcher: GET ZoomRepresentation.summary of Cell 7
    ScriptingDispatcher->>Cell: dispatch GET
    Cell-->>ScriptingDispatcher: "worker-cell [3 processes, 2 ports, ALIVE]"
    ScriptingDispatcher-->>Canvas: typed string response

    Note over Canvas: user zooms in
    Canvas->>ScriptingDispatcher: GET ZoomRepresentation.full of Cell 7
    Cell-->>ScriptingDispatcher: full property card
    ScriptingDispatcher-->>Canvas: structured property set
    Canvas->>Canvas: renders full property card at new scale
```

This means the canonical system inspection tool is the canvas shell with
semantic zoom — not a special debugger application.  `qsh` remains the
keyboard-first tool for the same objects; the canvas shell is the spatial-first
tool for the same objects.

---

## 5. System Inspection as Spatial Navigation

The QOS cell hierarchy maps directly to a zoomable spatial layout:

```mermaid
graph TD
    ROOTCELL["Root Cell\n[zoom: system overview]"]
    ROOTCELL --> USERCELL["User Cell\n[zoom: user session]"]
    ROOTCELL --> SVCCELL["Service Cell\n[zoom: background services]"]
    USERCELL --> APPCELL["App Cell A\n[zoom: app processes + ports]"]
    USERCELL --> AGENTCELL["Agent Cell B\n[zoom: agent artifacts + audit]"]
    APPCELL --> PROC["Process [zoom: open caps, recent syscalls]"]
    AGENTCELL --> AUDIT["Audit Stream\n[zoom: event timeline]"]
    AGENTCELL --> SOUP["Memory Soup\n[zoom: entry cards]"]
```

At system overview scale: cells are labeled regions.
Zoom into a cell: processes and ports appear.
Zoom into a process: open capabilities, memory areas, recent syscalls.
Zoom into an audit stream: time-axis navigation; zoom to a time window to see finer events.

This is the same data the `qsh` shell exposes through the scripting protocol —
but navigated spatially rather than textually.  Both are valid; neither
replaces the other.

---

## 6. Agent Workspace View

An AI agent working on a complex task creates and manipulates many artifacts.
A canvas workspace makes this visible to the human in a way a transcript does
not:

```
[Plan card]       [Source document 1]   [Source document 2]
     |                   |                      |
     v                   v                      v
[Draft outline]   [Extracted quotes]     [Fact check notes]
     |
     v
[Final output]    [Audit trail card]    [Tool calls summary]
```

The human can:
- Pan to any artifact and zoom in to read it
- Inspect the audit trail card to see what the agent did and in what order
- Pause, redirect, or roll back from the agent surface overlay
- See the spatial relationship between sources and outputs

This is not a transcript.  It is a navigable record of what happened, laid out
spatially so the human can follow the agent's reasoning.

The agent workspace canvas is also the natural location for the
**human-in-the-loop interrupt protocol**: when an agent sends a
`RequestAttention` message, an attention card appears in the canvas near the
in-progress work.  The human zooms to it, reads the context (already visible
spatially), and approves or redirects without needing a separate dialog.

---

## 7. What Not to Do

**Do not make the canvas the only shell.**
This is Raskin's mistake.  Text editing, terminal work, and code belong in
appropriate document/tiling environments.

**Do not invent a new window manager protocol.**
Use ports and the scripting protocol as the compositor protocol.  Applications
send port messages to a well-known compositor port.  The compositor's scripting
suite is introspectable the same way any other object is.

**Do not hard-code canvas positions.**
Spatial layout in a canvas should be user-adjustable and saveable in a soup
(the layout soup: entries mapping object IDs to canvas positions and zoom
anchors).  This makes layouts persistent and sharable.

**Do not require the canvas for system administration.**
`qsh` remains the canonical text tool.  The canvas is the spatial tool for the
same data.  Power users who prefer keyboard-driven administration should not
be forced through a spatial interface.

---

## 8. Implementation Order

This is Phase 5+ work (after core kernel, storage substrate, and policy layer
are complete).  When the compositor is built, the recommended order:

1. **Framebuffer compositor** — basic window/surface protocol over ports.
   No canvas yet.  MVP shell: tiling or simple floating windows.

2. **Object scripting ZoomRepresentation suite** — add the zoom representation
   contract to the scripting protocol spec.  No rendering yet.  Applications
   and kernel objects implement their suites.

3. **Canvas shell** — pan/zoom compositor surface.  Query ZoomRepresentation
   per object.  Start with system inspection (cells + processes only).

4. **Agent workspace canvas** — agent cells get a dedicated canvas context
   that the human can inspect during and after agent tasks.

5. **Research/synthesis canvas** — user-facing infinite canvas for
   document-oriented work.

---

## 9. References

- `agents/plans/MASTER_PLAN.md` §9 — Shell model: shell is policy
- `agents/plans/OBJECT_SCRIPTING_SPEC.md` — scripting protocol; add ZoomRepresentation suite here in Phase 5
- `agents/Documentation/OBJECT_SCRIPTING_PROTOCOL.md` — watch/subscribe and introspection protocol
- `agents/Documentation/AI_AGENT_INTEGRATION.md` — agent workspace and human-in-the-loop interrupt protocol
- Raskin, J. *The Humane Interface* (2000)
- Perlin, K. and Fox, D. *Pad: An Alternative Approach to the Computer Interface*, SIGGRAPH 1993
