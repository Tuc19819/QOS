#ifndef QOS_KERNEL_KSTRING_H
#define QOS_KERNEL_KSTRING_H

/*
 * Minimal kernel string utilities.
 *
 * The kernel is compiled with -fno-builtin, so we cannot rely on compiler
 * substitution of memset/memcpy.  These functions serve as the canonical
 * implementations for freestanding kernel code.
 */

#include <stddef.h>

void  *qos_memset(void *dst, int c, size_t n);
void  *qos_memcpy(void *dst, const void *src, size_t n);
int    qos_memcmp(const void *a, const void *b, size_t n);

/* String helpers (NUL-terminated). */
size_t qos_kstrlen(const char *s);
void   qos_kstrncpy(char *dst, const char *src, size_t n);
int    qos_kstrncmp(const char *a, const char *b, size_t n);

#endif /* QOS_KERNEL_KSTRING_H */
