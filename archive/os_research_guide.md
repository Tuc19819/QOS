# Operating Systems Source & Documentation Guide

This document provides source code links, documentation, and setup guidance for several operating systems and interface paradigms.

---

# 1. Debian Linux

## Source Code
- https://sources.debian.org/
- https://salsa.debian.org

## Setup
```bash
apt-get source <package>
```

## Description
Debian is a meta-distribution built from thousands of packages (Linux kernel + GNU + others). It emphasizes reproducibility, packaging standards, and large-scale collaboration.

---

# 2. FreeBSD

## Source Code
- https://git.freebsd.org/src.git
- https://github.com/freebsd/freebsd-src

## Setup
```bash
git clone https://git.freebsd.org/src.git
```

## Documentation
- https://docs.freebsd.org/

## Description
FreeBSD is a complete OS with kernel and userland developed together. It emphasizes system coherence and stability.

---

# 3. Haiku (BeOS-inspired)

## Source Code
- https://github.com/haiku/haiku
- https://review.haiku-os.org/haiku.git

## Build Tools
- https://review.haiku-os.org/buildtools.git

## Setup
Follow:
https://www.haiku-os.org/guides/building/

## Description
Haiku is an open-source reimplementation of BeOS with a focus on desktop performance and simplicity.

---

# 4. Newton OS (Soups + System)

## Reverse Engineered Code
- https://github.com/newtonresearch/newton-framework

## Tools & Docs
- https://newtonscript.org/
- https://mirrors.unna.org/www.geocities.com/SiliconValley/Code/5100/newton/npg_2_1.pdf

## Description
Newton OS used “soups,” object-based databases replacing traditional filesystems. No full source exists; reverse engineering and documentation are primary resources.

---

# 5. Jeff Raskin Humane Environment (Archy)

## Source Code
- https://github.com/davelab6/archy

## Description
A radical interface model removing files and applications, replacing them with a continuous text-based information space.

---

# 6. Window Managers

## Tiling
- https://github.com/i3/i3
- https://github.com/baskerville/bspwm
- https://git.suckless.org/dwm/

## Floating
- https://github.com/danakj/openbox
- https://github.com/fluxbox/fluxbox
- https://github.com/fvwmorg/fvwm

## Scrolling / Spatial
- https://github.com/paperwm/PaperWM
- https://github.com/xmonad/xmonad

## Description
Window managers define interaction paradigms:
- Tiling: deterministic layouts
- Floating: free placement
- Spatial: continuous or scrolling workspaces

---

# 7. Darwin (macOS Core)

## Official Sources
- https://opensource.apple.com/releases
- https://opensource.apple.com/tarballs/

## Kernel
- https://github.com/apple-oss-distributions/xnu
- https://github.com/apple/darwin-xnu

## Community Reconstruction
- https://www.puredarwin.org/

## Description
Darwin is Apple’s open-source OS core combining Mach and BSD. It excludes macOS GUI frameworks and is not a complete standalone OS.

---

# 8. TempleOS

## Source Code
- https://github.com/cia-foundation/TempleOS
- https://github.com/TempleOS/TempleOS

## Documentation / Community Resources
- https://templeos.org/
- https://wiki.osdev.org/TempleOS

## Setup
- Runs best in a VM (QEMU / VirtualBox)
- x86_64 only
- No networking stack (by design)

## Description
TempleOS is a single-developer operating system by Terry A. Davis. It is a complete OS written largely in a custom language (HolyC), combining kernel, compiler, and shell into one environment.

Key characteristics:
- No user/kernel separation
- No multitasking in modern sense
- No networking
- Direct hardware access
- Built-in compiler and graphics

## Academic / Conceptual Insights

TempleOS is *extremely valuable* for research despite (or because of) its constraints:

### 1. Radical Simplicity
- Entire system understandable by one person
- Minimal abstraction layers
- Forces clarity of system design

### 2. Unified Language + OS
- HolyC acts as:
  - scripting language
  - systems language
  - shell
- Comparable to:
  - Lisp machines
  - Smalltalk environments

### 3. No Security Model
- Everything runs in ring 0
- Demonstrates:
  - what complexity security layers introduce
  - tradeoffs between safety vs simplicity

### 4. Deterministic Environment
- No concurrency chaos
- No network nondeterminism
- Extremely predictable execution

### 5. Rejection of Modern Complexity
TempleOS is almost a controlled experiment asking:
> “What if we removed 90% of OS complexity and just made something understandable?”

---

# Developer Setup Strategy

1. Clone all repositories listed above
2. Prioritize buildable systems:
   - FreeBSD
   - Haiku
   - TempleOS (via VM)
3. Study architecture-only systems:
   - Darwin (partial)
   - Newton (documentation + reverse engineering)
4. Experiment with:
   - Window managers inside Linux or BSD
5. Compare:
   - Filesystem vs object store (Newton)
   - Process model vs unified environment (Raskin vs TempleOS)

---

# Key Research Themes

- Modularity vs cohesion
- Developer ecosystem scaling
- UI paradigms vs adoption
- Data model differences (files vs objects vs unified memory)
- Security vs simplicity tradeoffs (TempleOS vs modern OSes)

