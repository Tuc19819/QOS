#include <qos/kernel/kstring.h>

void *
qos_memset(void *dst, int c, size_t n)
{
    unsigned char *p = (unsigned char *)dst;
    unsigned char  v = (unsigned char)c;

    while (n--) {
        *p++ = v;
    }
    return dst;
}

void *
qos_memcpy(void *dst, const void *src, size_t n)
{
    unsigned char       *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

int
qos_memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;

    while (n--) {
        if (*pa != *pb) {
            return (int)*pa - (int)*pb;
        }
        pa++;
        pb++;
    }
    return 0;
}

size_t
qos_kstrlen(const char *s)
{
    size_t len = 0;
    while (s[len] != '\0') {
        len++;
    }
    return len;
}

/*
 * qos_kstrncpy — copy at most n-1 bytes from src to dst, always NUL-terminate.
 * If src is NULL, dst is set to the empty string.
 */
void
qos_kstrncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;

    if (n == 0) {
        return;
    }
    if (src != NULL) {
        while (i < n - 1 && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

int
qos_kstrncmp(const char *a, const char *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if ((unsigned char)a[i] != (unsigned char)b[i]) {
            return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
        }
        if (a[i] == '\0') {
            return 0;
        }
    }
    return 0;
}
