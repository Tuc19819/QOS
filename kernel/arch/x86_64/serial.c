#include <qos/kernel/serial.h>

#define QOS_COM1_PORT 0x3F8

static inline void
qos_x86_out8(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t
qos_x86_in8(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

void
qos_serial_init(void)
{
    qos_x86_out8(QOS_COM1_PORT + 1, 0x00);
    qos_x86_out8(QOS_COM1_PORT + 3, 0x80);
    qos_x86_out8(QOS_COM1_PORT + 0, 0x03);
    qos_x86_out8(QOS_COM1_PORT + 1, 0x00);
    qos_x86_out8(QOS_COM1_PORT + 3, 0x03);
    qos_x86_out8(QOS_COM1_PORT + 2, 0xC7);
    qos_x86_out8(QOS_COM1_PORT + 4, 0x0B);
}

void
qos_serial_write_char(char ch)
{
    while ((qos_x86_in8(QOS_COM1_PORT + 5) & 0x20u) == 0) {
    }
    qos_x86_out8(QOS_COM1_PORT, (uint8_t)ch);
}

void
qos_serial_write_n(const char *str, size_t len)
{
    size_t i;

    if (str == NULL) {
        return;
    }
    for (i = 0; i < len; ++i) {
        if (str[i] == '\n') {
            qos_serial_write_char('\r');
        }
        qos_serial_write_char(str[i]);
    }
}

void
qos_serial_write(const char *str)
{
    const char *p;

    if (str == NULL) {
        return;
    }
    for (p = str; *p != '\0'; ++p) {
        if (*p == '\n') {
            qos_serial_write_char('\r');
        }
        qos_serial_write_char(*p);
    }
}
