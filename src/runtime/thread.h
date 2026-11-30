/*
 * A small thread pool for the work of one render.
 *
 * cc_pool_run() hands out jobs 0 .. n - 1 to the pool's threads and to the
 * calling thread, and returns when all are done. Jobs write only their own
 * outputs, which the caller then combines in job order, so results do not
 * depend on the number of threads or on scheduling. A pool belongs to one
 * render (no global pool); it starts its threads on first use. A run from
 * inside a job (nested parallelism) runs inline.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_RUNTIME_THREAD_H
#define CC_RUNTIME_THREAD_H

typedef struct cc_pool cc_pool;

/* Logical processors available to the process (at least 1). */
int cc_cpu_count(void);

/* The thread count a setting means: n >= 1 as given (at most
 * CC_POOL_MAX_THREADS), 0 or less: one per processor. */
#define CC_POOL_MAX_THREADS 64
int cc_pool_resolve(int n);

/*
 * A pool of `threads` threads in all, counting the caller (see
 * cc_pool_resolve). NULL when threads is 1, or when out of memory: a NULL
 * pool runs every job inline, in order.
 */
cc_pool *cc_pool_new(int threads);
void cc_pool_free(cc_pool *p);

/* Threads that run jobs (1 for NULL). */
int cc_pool_threads(const cc_pool *p);

/* Runs fn(ctx, job) for job = 0 .. njobs - 1 and waits for all. */
void cc_pool_run(cc_pool *p, int njobs, void (*fn)(void *ctx, int job), void *ctx);

#endif /* CC_RUNTIME_THREAD_H */
