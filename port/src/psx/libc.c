/*
 * libc.c: the PsyQ C library functions the game calls. The game declares
 * some of them with its own types, so they are exported as psx_<name>
 * (port/include/game/nd_pc.h renames the calls).
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "psx_internal.h"

static unsigned int next = 0x24040001;

/* PsyQ's generator, so random sequences match the PS1. */
PSXAPI int psx_rand(void)
{
    next = next * 1103515245 + 12345;
    return (next >> 16) & 0x7FFF;
}

PSXAPI void psx_srand(unsigned int seed)
{
    next = seed;
}

/* Those of the PS1's BIOS look at the pointers first: games give them NULL. */
PSXAPI char *psx_strcpy(char *to, const char *from)
{
    return to != NULL && from != NULL ? strcpy(to, from) : NULL;
}

PSXAPI char *psx_strncpy(char *to, const char *from, size_t n)
{
    return to != NULL && from != NULL ? strncpy(to, from, n) : NULL;
}

PSXAPI char *psx_strcat(char *to, const char *from)
{
    return to != NULL && from != NULL ? strcat(to, from) : NULL;
}

PSXAPI int psx_strcmp(const char *a, const char *b)
{
    return a != NULL && b != NULL ? strcmp(a, b) : a == b ? 0 : a == NULL ? -1 : 1;
}

PSXAPI int psx_strncmp(const char *a, const char *b, size_t n)
{
    return a != NULL && b != NULL ? strncmp(a, b, n) : a == b ? 0 : a == NULL ? -1 : 1;
}

PSXAPI size_t psx_strlen(const char *s)
{
    return s != NULL ? strlen(s) : 0;
}

PSXAPI char *psx_strchr(const char *s, int c)
{
    return s != NULL ? strchr(s, c) : NULL;
}

PSXAPI char *psx_strstr(const char *s, const char *find)
{
    return s != NULL && find != NULL ? strstr(s, find) : NULL;
}

/* copies may overlap by accident, as a byte loop allows */
PSXAPI void *psx_memcpy(void *to, const void *from, size_t n)
{
    return memmove(to, from, n);
}

PSXAPI void *psx_memset(void *p, int c, size_t n)
{
    return memset(p, c, n);
}

PSXAPI void psx_free(void *p)
{
}

PSXAPI int psx_sprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsprintf(buf, fmt, ap);
    va_end(ap);
    return n;
}

PSXAPI int psx_printf(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    psx_log("%s", buf);
    return n;
}

/* Only for errors the game cannot go on from. */
PSXAPI void psx_exit(int code)
{
    psx_log_stack();
    psx_fatal("The game stopped (exit %d). nucleardawn.log may say why.", code);
}
