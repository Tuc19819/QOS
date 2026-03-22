#ifndef QOS_KERNEL_X86_64_TIMER_H
#define QOS_KERNEL_X86_64_TIMER_H

#include <stdint.h>

void qos_x86_64_timer_init(void);
void qos_x86_64_timer_tick(void);
uint64_t qos_x86_64_timer_ticks(void);
void qos_x86_64_timer_enable_scheduler_tick(uint8_t enabled);
void qos_x86_64_timer_handle_interrupt(void);

#endif
