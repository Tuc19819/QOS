# Source Intake Manifest

This directory is the local intake area for operating-system research sources referenced by [`os_research_guide.md`](/Volumes/ThunderBlade/QOS/os_research_guide.md).

## Status

As of March 21, 2026, the initial source intake completed successfully with:

- `bash research/fetch_sources.sh`

Downloaded trees and captured revisions:

- FreeBSD: `research/freebsd/freebsd-src` at `118699732` (`2.1G`)
- Haiku: `research/haiku/haiku` at `d3c2dd6c` (`291M`)
- Newton framework: `research/newton/newton-framework` at `6227675` (`96M`)
- Archy: `research/archy/archy` at `6220a30` (`39M`)
- i3: `research/window-managers/i3` at `12fe799` (`14M`)
- bspwm: `research/window-managers/bspwm` at `c5cf7d3` (`1.0M`)
- openbox: `research/window-managers/openbox` at `9e8813e` (`4.3M`)
- fluxbox: `research/window-managers/fluxbox` at `36f99b9` (`6.3M`)
- fvwm: `research/window-managers/fvwm` at `02f28e2` (`19M`)
- PaperWM: `research/window-managers/PaperWM` at `8e038d0` (`2.6M`)
- xmonad: `research/window-managers/xmonad` at `f87bfb2` (`788K`)
- Darwin XNU: `research/darwin/xnu` at `f6217f8` (`109M`)
- TempleOS: `research/templeos/TempleOS` at `c26482b` (`53M`)
- Newton Programmer's Guide PDF: `research/newton/npg_2_1.pdf` (`1.6M`)

Observed caveat:

- The Haiku checkout emitted case-collision warnings on this case-insensitive macOS volume. The repository cloned, but some colliding paths are not simultaneously present in the working tree. If Haiku source fidelity becomes important, move that checkout to a case-sensitive filesystem or disk image before deeper analysis.

## Direct Fetch Targets

### FreeBSD
- Repo: `https://github.com/freebsd/freebsd-src`
- Local path: `research/freebsd/freebsd-src`

### Haiku
- Repo: `https://github.com/haiku/haiku`
- Local path: `research/haiku/haiku`

### Newton OS Research
- Repo: `https://github.com/newtonresearch/newton-framework`
- PDF: `https://mirrors.unna.org/www.geocities.com/SiliconValley/Code/5100/newton/npg_2_1.pdf`
- Local path: `research/newton/`

### Archy
- Repo: `https://github.com/davelab6/archy`
- Local path: `research/archy/archy`

### Window Managers
- `https://github.com/i3/i3` -> `research/window-managers/i3`
- `https://github.com/baskerville/bspwm` -> `research/window-managers/bspwm`
- `https://github.com/danakj/openbox` -> `research/window-managers/openbox`
- `https://github.com/fluxbox/fluxbox` -> `research/window-managers/fluxbox`
- `https://github.com/fvwmorg/fvwm` -> `research/window-managers/fvwm`
- `https://github.com/paperwm/PaperWM` -> `research/window-managers/PaperWM`
- `https://github.com/xmonad/xmonad` -> `research/window-managers/xmonad`

### Darwin
- Repo: `https://github.com/apple-oss-distributions/xnu`
- Local path: `research/darwin/xnu`

### TempleOS
- Repo: `https://github.com/cia-foundation/TempleOS`
- Local path: `research/templeos/TempleOS`

## Debian

Debian does not map cleanly to one repository. Source intake needs package selection first.

Examples:
- `apt-get source systemd`
- `apt-get source linux`
- `git clone https://salsa.debian.org/kernel-team/linux.git`

## Re-run

When network access is available, run:

```bash
bash research/fetch_sources.sh
```
