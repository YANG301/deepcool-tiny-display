/* SPDX-License-Identifier: MIT */
/* Freestanding x64 build. These are the only C library primitives we use. */
#include <stddef.h>

void *memset(void *dest, int value, size_t size)
{
    unsigned char *p = dest;
    while (size--)
        *p++ = (unsigned char)value;
    return dest;
}

void *memcpy(void *dest, const void *src, size_t size)
{
    unsigned char *d = dest;
    const unsigned char *s = src;
    while (size--)
        *d++ = *s++;
    return dest;
}

int strncmp(const char *a, const char *b, size_t size)
{
    while (size--) {
        int diff = (unsigned char)*a - (unsigned char)*b;
        if (diff || !*a)
            return diff;
        ++a;
        ++b;
    }
    return 0;
}

int strcmp(const char *a, const char *b)
{
    return strncmp(a, b, (size_t)-1);
}
