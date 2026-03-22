# Early Framebuffer Logging

Updated: 2026-03-22

This slice adds a minimal early framebuffer logger directly inside
`kernel/src/boot.c`.

## Purpose

The first real machine boots should not depend entirely on serial.
If GOP framebuffer information is present in `qos_boot_info_t`, early boot now
mirrors key log lines to the screen as simple text.

## Current Behavior

The logger:

- initializes from `boot_info->framebuffer`
- clears the screen to a dark background
- renders uppercase 5x7 glyphs for the small character set needed by early boot
- mirrors the same key boot messages already written to serial

This includes:

- `qos: early init`
- kernel image base/size
- memory map base/size
- framebuffer base/size
- `qos: x86_64 early bring-up complete`
- `qos: entering scheduler`
- bootstrap-thread status

## Why It Is Implemented In `boot.c`

`Makefile` is currently claimed by Claude for the process/syscall slice, so this
work was intentionally kept isolated from new build plumbing. The framebuffer
logger is therefore local to early boot for now rather than split into a new
subsystem file.

## Limits

- not a full console subsystem
- no scrolling buffer, only simple clear-on-overflow behavior
- no rich font, only a compact 5x7 glyph set
- currently tuned for common GOP 32-bit RGB/BGR formats

## Next Evolution

If framebuffer-first machine testing becomes the main path before serial is
reliable, the next step is to promote this into a real `framebuffer_console`
module with:

- reusable text API
- better font coverage
- panic banner support
- optional pixel primitives for a minimal compositor/bootstrap UI
