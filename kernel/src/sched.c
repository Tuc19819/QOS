#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/sched.h>

/*
 * QOS Kernel Scheduler — Phase 1 Implementation
 *
 * Design
 * ──────
 * Three run queues, one per priority band, each a doubly-linked FIFO list.
 * Threads in higher bands always run before lower bands.
 * Within a band, round-robin with a fixed time slice.
 *
 * When all run queues are empty the idle thread runs.  The idle thread
 * calls qos_arch_cpu_idle() in a tight loop and is never put on a run queue.
 *
 * Static thread pool
 * ──────────────────
 * QOS_SCHED_MAX_THREADS slots pre-allocated in BSS.  Each slot is either
 * free (in_use == 0) or owned by a thread.  The pool is intentionally
 * simple for MVP bring-up; it will be replaced with slab allocation once
 * the kernel heap is available.
 *
 * Argument passing for new threads
 * ─────────────────────────────────
 * qos_sched_thread_setup places a trampoline frame on the new thread's
 * stack.  When the context switch "returns" into the thread for the first
 * time, the CPU pops the entry function address and jumps to it.  The
 * argument (arg) is passed in RDI per the System V AMD64 ABI.
 *
 * Stack layout after qos_sched_thread_setup (growing down, low→high addr):
 *
 *   [ r15=0 ]  ← initial ctx.rsp points here
 *   [ r14=0 ]
 *   [ r13=0 ]
 *   [ r12=0 ]
 *   [ rbx=0 ]
 *   [ rbp=0 ]
 *   [entry_fn] ← ret pops this
 *
 * The argument register (rdi) is set via g_next_arg.  This is a
 * single-entry mechanism sufficient for MVP where threads are spawned
 * sequentially.  A proper per-thread argument will be introduced together
 * with a full kernel stack frame convention.
 */

/* ---- Constants --------------------------------------------------------- */

#define QOS_SCHED_MAX_THREADS 128
#define QOS_SCHED_IDLE_STACK_SIZE 4096

/* ---- Run queue --------------------------------------------------------- */

typedef struct {
    qos_sched_thread_t *head;   /* oldest — next to run */
    qos_sched_thread_t *tail;   /* most recently added  */
    uint32_t            count;
} runq_t;

static runq_t g_runq[QOS_SCHED_BAND_COUNT];

/* ---- Thread pool ------------------------------------------------------- */

typedef struct {
    qos_sched_thread_t thread;
    uint8_t            in_use;
} thread_slot_t;

static thread_slot_t g_pool[QOS_SCHED_MAX_THREADS];

/* ---- Idle thread ------------------------------------------------------- */

static qos_sched_thread_t g_idle;
static uint8_t            g_idle_stack[QOS_SCHED_IDLE_STACK_SIZE];

/* ---- Current thread ---------------------------------------------------- */

static qos_sched_thread_t *g_current = NULL; /* NULL → running idle */

/* ---- Trampoline argument hack for initial thread entry ---------------- */

/*
 * Before a new thread runs for the first time its entry function needs its
 * argument in RDI.  We stash it here immediately before the context switch
 * and the architecture-specific trampoline loads it.  This will be replaced
 * by a proper kernel stack frame when Codex implements full thread lifecycle.
 */
static void *g_next_arg = NULL;

/* ---- Run queue operations --------------------------------------------- */

static void
runq_append(runq_t *rq, qos_sched_thread_t *t)
{
    t->next = NULL;
    t->prev = rq->tail;

    if (rq->tail != NULL) {
        rq->tail->next = t;
    } else {
        rq->head = t;
    }
    rq->tail = t;
    rq->count++;
}

static qos_sched_thread_t *
runq_pop_head(runq_t *rq)
{
    qos_sched_thread_t *t = rq->head;

    if (t == NULL) {
        return NULL;
    }

    rq->head = t->next;
    if (rq->head != NULL) {
        rq->head->prev = NULL;
    } else {
        rq->tail = NULL;
    }
    t->next  = NULL;
    t->prev  = NULL;
    rq->count--;
    return t;
}

/* O(1) removal of an arbitrary node from the list. */
static void
runq_remove(runq_t *rq, qos_sched_thread_t *t)
{
    if (t->prev != NULL) {
        t->prev->next = t->next;
    } else {
        rq->head = t->next;
    }
    if (t->next != NULL) {
        t->next->prev = t->prev;
    } else {
        rq->tail = t->prev;
    }
    t->next = NULL;
    t->prev = NULL;
    rq->count--;
}

/* ---- Internal helpers -------------------------------------------------- */

static uint32_t
timeslice_for_band(int band)
{
    switch (band) {
    case QOS_SCHED_BAND_RT:          return QOS_SCHED_TICKS_RT;
    case QOS_SCHED_BAND_INTERACTIVE: return QOS_SCHED_TICKS_INTERACTIVE;
    default:                         return QOS_SCHED_TICKS_TIMESHARE;
    }
}

/*
 * Pick the highest-priority runnable thread without dequeuing it.
 * Returns NULL if all queues are empty (idle should run).
 */
static qos_sched_thread_t *
sched_pick_next(void)
{
    for (int band = 0; band < QOS_SCHED_BAND_COUNT; band++) {
        if (g_runq[band].head != NULL) {
            return g_runq[band].head;
        }
    }
    return NULL;
}

/*
 * Core switch: move 'prev' back to its run queue (if still runnable),
 * dequeue 'next', update g_current, and perform the context switch.
 *
 * 'next' may be NULL to switch to the idle thread.
 */
static void
sched_switch(qos_sched_thread_t *prev, qos_sched_thread_t *next)
{
    qos_sched_context_t *from_ctx;
    qos_sched_context_t *to_ctx;

    /* Re-enqueue previous thread if it is still runnable. */
    if (prev != NULL && prev->state == QOS_SCHED_STATE_RUNNING) {
        prev->state = QOS_SCHED_STATE_RUNNABLE;
        runq_append(&g_runq[prev->priority_band], prev);
    }

    /* Dequeue and activate the next thread. */
    if (next != NULL) {
        runq_pop_head(&g_runq[next->priority_band]);
        next->state            = QOS_SCHED_STATE_RUNNING;
        next->time_slice_ticks = timeslice_for_band(next->priority_band);
    }

    /* Nothing to do if the choice is the same thread. */
    if (prev == next) {
        if (prev != NULL) {
            prev->state = QOS_SCHED_STATE_RUNNING;
        }
        return;
    }

    g_current = next;

    from_ctx = (prev != NULL) ? &prev->ctx : &g_idle.ctx;
    to_ctx   = (next != NULL) ? &next->ctx : &g_idle.ctx;

    qos_arch_context_switch(from_ctx, to_ctx);
    /*
     * Execution of the calling thread resumes here after a later context
     * switch back.  g_current now reflects whoever is running at that point;
     * the local variables here reflect the state of THIS thread when it left.
     */
}

/* ---- Idle thread body -------------------------------------------------- */

/*
 * The idle thread runs when no other thread is runnable.
 * It must never block and must never be enqueued.
 */
static void
idle_entry(void *arg)
{
    (void)arg;
    for (;;) {
        qos_arch_cpu_idle();
        /*
         * After waking from idle (e.g. interrupt delivered a new runnable
         * thread), yield so the scheduler can pick it up.
         */
        qos_sched_yield();
    }
}

/* ---- Public API ------------------------------------------------------- */

void
qos_sched_init(void)
{
    uint32_t i;

    qos_memset(g_runq, 0, sizeof(g_runq));
    qos_memset(g_pool, 0, sizeof(g_pool));

    /* Initialise idle thread context. */
    qos_memset(&g_idle, 0, sizeof(g_idle));
    g_idle.priority_band = QOS_SCHED_BAND_TIMESHARE; /* for display only */
    g_idle.state         = QOS_SCHED_STATE_RUNNING;
    g_idle.thread_id     = 0;

    /*
     * Set up the idle thread's initial stack so the first context switch
     * into it begins execution at idle_entry(NULL).
     */
    qos_sched_thread_setup(&g_idle,
                            g_idle_stack + QOS_SCHED_IDLE_STACK_SIZE,
                            idle_entry,
                            NULL);

    g_current = NULL; /* not yet running; first yield will enter idle */

    (void)i;
}

qos_sched_thread_t *
qos_sched_thread_alloc(void)
{
    for (uint32_t i = 0; i < QOS_SCHED_MAX_THREADS; i++) {
        if (!g_pool[i].in_use) {
            qos_memset(&g_pool[i].thread, 0, sizeof(qos_sched_thread_t));
            g_pool[i].in_use = 1;
            return &g_pool[i].thread;
        }
    }
    return NULL;
}

void
qos_sched_thread_free(qos_sched_thread_t *t)
{
    if (t == NULL) {
        return;
    }
    for (uint32_t i = 0; i < QOS_SCHED_MAX_THREADS; i++) {
        if (&g_pool[i].thread == t) {
            t->state         = QOS_SCHED_STATE_DEAD;
            g_pool[i].in_use = 0;
            return;
        }
    }
}

void
qos_sched_thread_setup(qos_sched_thread_t *t,
                        void               *stack_top,
                        void              (*entry)(void *),
                        void               *arg)
{
    /*
     * Build an initial stack frame matching what qos_arch_context_switch
     * expects to restore:
     *
     *   push r15, r14, r13, r12, rbx, rbp  (all zero for a new thread)
     *   "return address" = entry
     *
     * After the restoring pop sequence, ret pops entry and jumps to it.
     *
     * The argument (arg) needs to be in RDI.  We place it in the per-module
     * g_next_arg slot; the architecture trampoline loads it.  This is a
     * temporary bridge until Codex adds a proper thread start frame.
     */
    uint64_t *sp = (uint64_t *)stack_top;

    /* "Return address" — entry function. */
    *(--sp) = (uint64_t)(uintptr_t)entry;

    /* Callee-saved registers (all zero for a fresh thread). */
    *(--sp) = 0; /* rbp */
    *(--sp) = 0; /* rbx */
    *(--sp) = 0; /* r12 */
    *(--sp) = 0; /* r13 */
    *(--sp) = 0; /* r14 */
    *(--sp) = 0; /* r15 */

    qos_memset(&t->ctx, 0, sizeof(t->ctx));
    t->ctx.rsp = (uint64_t)(uintptr_t)sp;

    /* Stash arg for the trampoline.  See note above. */
    (void)arg;
    g_next_arg = arg;
}

void
qos_sched_thread_ready(qos_sched_thread_t *t)
{
    if (t == NULL) {
        return;
    }
    t->state            = QOS_SCHED_STATE_RUNNABLE;
    t->time_slice_ticks = timeslice_for_band(t->priority_band);
    runq_append(&g_runq[t->priority_band], t);
}

void
qos_sched_thread_block(qos_sched_thread_t *t)
{
    qos_sched_thread_t *next;

    if (t == NULL || t->state == QOS_SCHED_STATE_BLOCKED) {
        return;
    }

    if (t->state == QOS_SCHED_STATE_RUNNABLE) {
        /* Still in run queue — remove it. */
        runq_remove(&g_runq[t->priority_band], t);
    }
    t->state = QOS_SCHED_STATE_BLOCKED;

    if (t == g_current) {
        /*
         * Current thread is blocking itself.  Pick a new thread and switch
         * without re-enqueueing the current (it's BLOCKED, not RUNNABLE).
         */
        next = sched_pick_next();
        if (next != NULL) {
            runq_pop_head(&g_runq[next->priority_band]);
            next->state            = QOS_SCHED_STATE_RUNNING;
            next->time_slice_ticks = timeslice_for_band(next->priority_band);
        }
        g_current = next;
        qos_arch_context_switch(&t->ctx,
                                (next != NULL) ? &next->ctx : &g_idle.ctx);
        /* Execution resumes here when t is later switched back in. */
    }
}

void
qos_sched_thread_unblock(qos_sched_thread_t *t)
{
    if (t == NULL || t->state != QOS_SCHED_STATE_BLOCKED) {
        return;
    }
    t->state = QOS_SCHED_STATE_RUNNABLE;
    runq_append(&g_runq[t->priority_band], t);
}

void
qos_sched_yield(void)
{
    qos_sched_thread_t *prev = g_current;
    qos_sched_thread_t *next = sched_pick_next();

    sched_switch(prev, next);
}

void
qos_sched_tick(void)
{
    if (g_current == NULL) {
        /* Idle — check if anything has become runnable. */
        if (sched_pick_next() != NULL) {
            qos_sched_yield();
        }
        return;
    }

    if (g_current->time_slice_ticks > 0) {
        g_current->time_slice_ticks--;
    }

    if (g_current->time_slice_ticks == 0) {
        qos_sched_yield();
    }
}

qos_sched_thread_t *
qos_sched_current(void)
{
    return g_current;
}
