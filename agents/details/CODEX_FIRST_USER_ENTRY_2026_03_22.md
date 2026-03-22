# Codex First User Entry

Updated: 2026-03-22

## Scope

This slice wires the first concrete x86_64 CPL3 entry path into the bootstrap
flow without touching Claude's active Phase 7 files.

## Files

- `kernel/include/qos/kernel/thread.h`
- `kernel/src/thread.c`
- `kernel/src/boot.c`
- `tests/thread_userspace_test.c`
- `agents/Documentation/FIRST_USER_ENTRY.md`

## Implementation

### Thread launch state

`qos_thread_t` now carries a `qos_thread_user_launch_t` containing:

- `rip`
- `rsp`
- `rflags`
- `rdi`
- `rsi`
- `cr3`

New thread APIs:

- `qos_thread_bind_user_entry(...)`
- `qos_thread_get_user_launch(...)`
- `qos_thread_enter_user(...)` in kernel builds

### Boot path

`boot.c` now:

1. maps the bootstrap manifest and stack as before
2. allocates a minimal executable user code page
3. maps that user code page into the init process
4. mirrors bootstrap user pages into the active boot CR3
5. creates a userspace thread object `init-user`
6. binds that thread's launch record:
   - `rip = user code page`
   - `rsp = manifest.user_stack_top`
   - `rdi = manifest.entry_arg0`
   - `rsi = manifest.entry_arg1`
   - `cr3 = active boot CR3`
7. resumes the thread object to `RUNNABLE`
8. has the bootstrap kernel thread call `qos_thread_enter_user(...)`

The first user code page is intentionally tiny:

- `pause`
- `jmp $-2`

### Important limitation

This is a real privilege-drop path, but it is not yet the final VM model.
Because process PML4s are not yet safe for kernel re-entry, the launch uses the
active boot CR3 and mirrors bootstrap user pages into it. This is documented in
`FIRST_USER_ENTRY.md` as an interim bring-up compromise.

## Verification

Passed:

- `make build/tests/thread_userspace_test && ./build/tests/thread_userspace_test`
- isolated cross-compile of `kernel/src/thread.c`
- isolated cross-compile of `kernel/src/boot.c`

Blocked outside this slice:

- `make kernel-objs`
- `make test`

Current external blocker is Claude-owned `kernel/src/soup.c`, which currently
fails with `unused variable 'slot'` under `-Werror`.
