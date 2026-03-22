#ifndef QOS_KERNEL_TIME_H
#define QOS_KERNEL_TIME_H

/*
 * time.h — Kernel monotonic timestamp.
 *
 * qos_time_monotonic_ns():
 *   Host-test builds (QOS_HOST_TEST=1): a static counter incremented by 1
 *   on each call, giving strictly-increasing values starting from 0.
 *   Kernel builds: returns 0 until a real TSC/LAPIC driver is wired.
 */

#include <stdint.h>

uint64_t qos_time_monotonic_ns(void);

#endif /* QOS_KERNEL_TIME_H */
