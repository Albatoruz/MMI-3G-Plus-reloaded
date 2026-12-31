/* Names for our threads, so that the log can say which part of CarPlay uses the MMI's processor. Only cp-stack has the list. Own code. */
#ifndef CP_THREAD_H
#define CP_THREAD_H
#define CP_THREADS 32
#ifdef __QNXNTO__
#include <pthread.h>
extern const char *cp_thread_name[CP_THREADS] __attribute__((weak));
static __inline__ void cp_thread(const char *n) { int t = (int)pthread_self(); if (cp_thread_name && t > 0 && t < CP_THREADS) cp_thread_name[t] = n; }
#else
#define cp_thread(n) ((void)0)
#endif
#endif
