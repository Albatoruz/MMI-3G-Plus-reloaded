/* One line for the log with the time since the MMI started. For reasons of failures and steps only: never keys, names, serial
 * numbers or the content of messages. Header only, so every program and test can use it. */
#ifndef CP_NOTE_H
#define CP_NOTE_H
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
static void cp_note(const char *f, ...) __attribute__((unused));
static void cp_note(const char *f, ...)
{
    char b[400]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v);
#ifdef __QNXNTO__
    { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); printf("[%7.2f] %s\n", t.tv_sec + t.tv_nsec / 1e9, b); }
#else
    printf("  note: %s\n", b);
#endif
}
#endif
