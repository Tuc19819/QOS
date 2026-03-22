#ifndef QOS_KERNEL_SCHED_H
#define QOS_KERNEL_SCHED_H

/*
 * QOS Kernel Scheduler — Phase 1
 *
 * Three-priority-band preemptive round-robin scheduler.
 *
 * Priority bands (highest to lowest):
 *   QOS_SCHED_BAND_RT          — hard real-time; never preempted by lower bands
 *   QOS_SCHED_BAND_INTERACTIVE — UI, audio, input; short time slices
 *   QOS_SCHED_BAND_TIMESHARE   — background work; longer time slices
 *
 * Within each band, threads are scheduled round-robin.
 * A higher-band thread always preempts lower-band threads on the next
 * scheduler tick.
 *
 * Data model
 * ──────────
 * qos_sched_thread_t — the minimal schedulable entity.  Embedded in (or
 *   pointed to by) the larger qos_thread_t once Codex builds thread.c.
 *
 * Context switch convention (implemented in kernel/arch/x86_64/context_switch.S
 * by Codex):
 *
 *   void qos_arch_context_switch(qos_sched_context_t *from_ctx,
 *                                qos_sched_context_t *to_ctx);
 *
 *   The function saves callee-saved registers and RSP of the calling thread
 *   into *from_ctx, then restores them from *to_ctx and returns into the
 *   restored thread.
 *
 *   Expected assembly (x86_64 System V ABI, rdi=from_ctx, rsi=to_ctx):
 *
 *     push rbp
 *     push rbx
 *     push r12
 *     push r13
 *     push r14
 *     push r15
 *     mov  [rdi], rsp          ; save RSP into from_ctx->rsp (first field)
 *     mov  rsp, [rsi]          ; load RSP from to_ctx->rsp
 *     pop  r15
 *     pop  r14
 *     pop  r13
 *     pop  r12
 *     pop  rbx
 *     pop  rbp
 *     ret                      ; pops return address / entry point
 *
 * Initial thread stack layout (set up by qos_sched_thread_setup):
 *   [entry_fn]  ← "return address" popped by ret
 *   [0]         ← rbp
 *   [0]         ← rbx
 *   [0]         ← r12
 *   [0]         ← r13
 *   [0]         ← r14
 *   [0]         ← r15  ← initial ctx.rsp points here
 *
 * Locking
 * ───────
 * MVP runs on a single CPU.  No spinlocks in this file.  SMP locking will
 * be added when Codex brings up AP bringup and per-CPU scheduler queues.
 */

#include <stdint.h>
#include <qos/types.h>

/* ---- Architecture-specific context ------------------------------------ */

/*
 * Saved callee-preserved register state for a context switch.
 * RSP is the first field so that assembly can use [rdi+0] directly.
 */
typedef struct qos_sched_context {
    uint64_t rsp;  /* stack pointer — must be first */
    uint64_t rbp;
    uint64_t rbx;
    uint64_t r12;
    uint64_t r13;
    uint64_t r14;
    uint64_t r15;
} qos_sched_context_t;

/* ---- Priority bands ---------------------------------------------------- */

#define QOS_SCHED_BAND_RT            0
#define QOS_SCHED_BAND_INTERACTIVE   1
#define QOS_SCHED_BAND_TIMESHARE     2
#define QOS_SCHED_BAND_COUNT         3

/* Default time slices (in scheduler ticks). */
#define QOS_SCHED_TICKS_RT            1
#define QOS_SCHED_TICKS_INTERACTIVE   4
#define QOS_SCHED_TICKS_TIMESHARE    10

/* ---- Thread state ------------------------------------------------------ */

#define QOS_SCHED_STATE_RUNNABLE   0u
#define QOS_SCHED_STATE_RUNNING    1u
#define QOS_SCHED_STATE_BLOCKED    2u
#define QOS_SCHED_STATE_SLEEPING   3u
#define QOS_SCHED_STATE_DEAD       4u

/* ---- Schedulable thread ----------------------------------------------- */

typedef struct qos_sched_thread qos_sched_thread_t;

struct qos_sched_thread {
    /*
     * ctx must be first in the struct.
     * qos_sched_thread_setup writes directly to the stack below ctx.rsp,
     * and assembly references ctx.rsp at offset 0.
     */
    qos_sched_context_t ctx;

    int      priority_band;
    uint32_t state;             /* QOS_SCHED_STATE_* */
    uint32_t time_slice_ticks;  /* remaining ticks in current slice */
    uint64_t thread_id;         /* opaque back-reference to thread object */

    /* Intrusive doubly-linked list within a run queue. */
    qos_sched_thread_t *next;
    qos_sched_thread_t *prev;
};

/* ---- Scheduler API ---------------------------------------------------- */

/*
 * qos_sched_init
 *
 * Initialise run queues and set up the idle thread.  Must be called once
 * before any other scheduler function.
 */
void qos_sched_init(void);

/*
 * qos_sched_thread_alloc / qos_sched_thread_free
 *
 * Allocate / release a thread slot from the static pool.
 */
qos_sched_thread_t *qos_sched_thread_alloc(void);
void                qos_sched_thread_free(qos_sched_thread_t *t);

/*
 * qos_sched_thread_setup
 *
 * Initialise the saved context of a freshly-allocated thread so that the
 * first context switch into it begins execution at entry(arg).
 *
 * stack_top must point ONE PAST the last byte of the thread's stack (i.e.
 * the highest address; stacks grow downward on x86_64).
 *
 * The caller is responsible for setting t->priority_band and t->thread_id
 * before calling qos_sched_thread_ready.
 */
void qos_sched_thread_setup(qos_sched_thread_t *t,
                             void               *stack_top,
                             void              (*entry)(void *),
                             void               *arg);

/*
 * qos_sched_thread_ready
 *
 * Mark a thread as RUNNABLE and add it to the appropriate run queue.
 * The thread must already have been set up with qos_sched_thread_setup.
 */
void qos_sched_thread_ready(qos_sched_thread_t *t);

/*
 * qos_sched_thread_block
 *
 * Remove t from its run queue and mark it BLOCKED.
 * If t is the currently running thread, yields to the next runnable thread.
 * The caller is responsible for waking t via qos_sched_thread_unblock when
 * the blocking condition clears.
 */
void qos_sched_thread_block(qos_sched_thread_t *t);

/*
 * qos_sched_thread_unblock
 *
 * Move a BLOCKED thread back to RUNNABLE and enqueue it.
 */
void qos_sched_thread_unblock(qos_sched_thread_t *t);

/*
 * qos_sched_yield
 *
 * Voluntarily surrender the rest of the current time slice.  The current
 * thread is re-enqueued at the tail of its band (round-robin), and the
 * highest-priority runnable thread is switched in.
 *
 * Safe to call from interrupt context (e.g. timer ISR via qos_sched_tick).
 */
void qos_sched_yield(void);

/*
 * qos_sched_tick
 *
 * Called by the timer interrupt handler on every scheduler tick.
 * Decrements the current thread's time slice; calls qos_sched_yield when
 * the slice expires.
 */
void qos_sched_tick(void);

/*
 * qos_sched_current
 *
 * Return the currently running thread, or NULL if the scheduler is in the
 * idle loop.
 */
qos_sched_thread_t *qos_sched_current(void);

/* ---- Architecture hooks (implemented in kernel/arch/x86_64/) ---------- */

/*
 * Perform a context switch.  See header comment for the required assembly
 * convention.  Codex must implement this in context_switch.S.
 */
extern void qos_arch_context_switch(qos_sched_context_t *from_ctx,
                                    qos_sched_context_t *to_ctx);

/*
 * Enter CPU low-power idle (e.g. HLT on x86_64).
 * Codex must implement this in context_switch.S or a dedicated idle.S.
 */
extern void qos_arch_cpu_idle(void);

#endif /* QOS_KERNEL_SCHED_H */
