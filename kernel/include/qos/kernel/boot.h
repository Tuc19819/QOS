#ifndef QOS_KERNEL_BOOT_H
#define QOS_KERNEL_BOOT_H

#include <qos/boot_info.h>

void qos_kernel_early_init(const qos_boot_info_t *boot_info);
void qos_kernel_main(const qos_boot_info_t *boot_info);

#endif
