/*
 * time.c — Kernel monotonic timestamp.
 *
 * Host-test builds: static counter incremented by 1 on each call.
 * Kernel builds: returns 0 stub until TSC/LAPIC is wired in Phase 8.
 */

#include <stdint.h>
#include <qos/kernel/time.h>

#ifdef QOS_HOST_TEST

static uint64_t g_mono_ns;

uint64_t
qos_time_monotonic_ns(void)
{
    return g_mono_ns++;
}

#else /* kernel build */

uint64_t
qos_time_monotonic_ns(void)
{
    return 0; /* TSC hook placeholder */
}

#endif
