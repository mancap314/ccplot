/*
 * Threads, locks and condition variables on Win32 or POSIX threads, and
 * the pool of runtime/thread.h.
 * SPDX-License-Identifier: MIT
 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE /* _SC_NPROCESSORS_ONLN */
#endif
#include "runtime/thread.h"

#include <stdlib.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <process.h>
#include <windows.h>
typedef SRWLOCK cy_lock;
typedef CONDITION_VARIABLE cy_cond;
typedef HANDLE cy_thread;
static void lock_init(cy_lock *l) { InitializeSRWLock(l); }
static void lock_free(cy_lock *l) { (void)l; }
static void lock(cy_lock *l) { AcquireSRWLockExclusive(l); }
static void unlock(cy_lock *l) { ReleaseSRWLockExclusive(l); }
static void cond_init(cy_cond *c) { InitializeConditionVariable(c); }
static void cond_free(cy_cond *c) { (void)c; }
static void cond_wait(cy_cond *c, cy_lock *l) { SleepConditionVariableSRW(c, l, INFINITE, 0); }
static void cond_broadcast(cy_cond *c) { WakeAllConditionVariable(c); }
static void cond_signal(cy_cond *c) { WakeConditionVariable(c); }
#else
#include <pthread.h>
#include <unistd.h>
typedef pthread_mutex_t cy_lock;
typedef pthread_cond_t cy_cond;
typedef pthread_t cy_thread;
static void lock_init(cy_lock *l) { pthread_mutex_init(l, NULL); }
static void lock_free(cy_lock *l) { pthread_mutex_destroy(l); }
static void lock(cy_lock *l) { pthread_mutex_lock(l); }
static void unlock(cy_lock *l) { pthread_mutex_unlock(l); }
static void cond_init(cy_cond *c) { pthread_cond_init(c, NULL); }
static void cond_free(cy_cond *c) { pthread_cond_destroy(c); }
static void cond_wait(cy_cond *c, cy_lock *l) { pthread_cond_wait(c, l); }
static void cond_broadcast(cy_cond *c) { pthread_cond_broadcast(c); }
static void cond_signal(cy_cond *c) { pthread_cond_signal(c); }
#endif

int cy_cpu_count(void)
{
#if defined(_WIN32)
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwNumberOfProcessors >= 1 ? (int)si.dwNumberOfProcessors : 1;
#else
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n >= 1 ? (int)n : 1;
#endif
}

int cy_pool_resolve(int n)
{
    if (n <= 0) n = cy_cpu_count();
    return n > CY_POOL_MAX_THREADS ? CY_POOL_MAX_THREADS : n;
}

struct cy_pool {
    int threads;            /* in all, counting the caller */
    int started;            /* workers running */
    cy_thread th[CY_POOL_MAX_THREADS];
    cy_lock mu;
    cy_cond work, done_cv;  /* a run is ready; the last job of a run ended */
    /* the current run, guarded by mu */
    void (*fn)(void *, int);
    void *ctx;
    int njobs, next, done;
    unsigned gen;           /* run number: workers wait for a new one */
    int active;             /* a run is in progress (nested runs go inline) */
    int stop;
};

/* Takes jobs of the current run until none are left; mu held on entry and
 * exit. */
static void take_jobs(cy_pool *p)
{
    while (p->next < p->njobs) {
        int j = p->next++;
        void (*fn)(void *, int) = p->fn;
        void *ctx = p->ctx;
        unlock(&p->mu);
        fn(ctx, j);
        lock(&p->mu);
        if (++p->done == p->njobs) cond_signal(&p->done_cv);
    }
}

#if defined(_WIN32)
static unsigned __stdcall worker(void *arg)
#else
static void *worker(void *arg)
#endif
{
    cy_pool *p = arg;
    unsigned seen = 0;
    lock(&p->mu);
    for (;;) {
        while (!p->stop && p->gen == seen) cond_wait(&p->work, &p->mu);
        if (p->stop) break;
        seen = p->gen;
        take_jobs(p);
    }
    unlock(&p->mu);
    return 0;
}

cy_pool *cy_pool_new(int threads)
{
    threads = cy_pool_resolve(threads);
    if (threads <= 1) return NULL;
    cy_pool *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->threads = threads;
    lock_init(&p->mu);
    cond_init(&p->work);
    cond_init(&p->done_cv);
    return p;
}

/* Starts the workers (threads - 1 of them); mu held. Returns how many run. */
static int start(cy_pool *p)
{
    while (p->started < p->threads - 1) {
        cy_thread *t = &p->th[p->started];
#if defined(_WIN32)
        uintptr_t h = _beginthreadex(NULL, 0, worker, p, 0, NULL);
        if (!h) break;
        *t = (HANDLE)h;
#else
        if (pthread_create(t, NULL, worker, p) != 0) break;
#endif
        p->started++;
    }
    return p->started;
}

void cy_pool_free(cy_pool *p)
{
    if (!p) return;
    lock(&p->mu);
    p->stop = 1;
    cond_broadcast(&p->work);
    unlock(&p->mu);
    for (int i = 0; i < p->started; i++) {
#if defined(_WIN32)
        WaitForSingleObject(p->th[i], INFINITE);
        CloseHandle(p->th[i]);
#else
        pthread_join(p->th[i], NULL);
#endif
    }
    cond_free(&p->work);
    cond_free(&p->done_cv);
    lock_free(&p->mu);
    free(p);
}

int cy_pool_threads(const cy_pool *p) { return p ? p->threads : 1; }

void cy_pool_run(cy_pool *p, int njobs, void (*fn)(void *ctx, int job), void *ctx)
{
    if (njobs <= 0) return;
    if (p) {
        lock(&p->mu);
        if (!p->active && njobs > 1 && start(p) > 0) {
            p->active = 1;
            p->fn = fn, p->ctx = ctx;
            p->njobs = njobs, p->next = 0, p->done = 0;
            p->gen++;
            cond_broadcast(&p->work);
            take_jobs(p); /* the caller works too */
            while (p->done < p->njobs) cond_wait(&p->done_cv, &p->mu);
            p->active = 0;
            unlock(&p->mu);
            return;
        }
        unlock(&p->mu);
    }
    for (int j = 0; j < njobs; j++) fn(ctx, j);
}
