#ifndef QOS_KERNEL_SERIAL_H
#define QOS_KERNEL_SERIAL_H

#include <stddef.h>
#include <stdint.h>

void qos_serial_init(void);
void qos_serial_write_char(char ch);
void qos_serial_write(const char *str);
void qos_serial_write_n(const char *str, size_t len);

#endif
