#ifndef QOS_KERNEL_SYSCALL_DISPATCH_H
#define QOS_KERNEL_SYSCALL_DISPATCH_H

#include <stdint.h>

#include <qos/types.h>

qos_status_t qos_syscall_dispatch(uint64_t nr, uint64_t arg0, uint64_t arg1,
    uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);

#endif
