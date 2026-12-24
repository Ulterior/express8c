/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* pool.c -- a persistent thread pool.
 *
 * FT8_THREADS (build time) is the default and the largest number of threads;
 * FT8_NTHREADS in the environment selects fewer. The workers sleep between
 * jobs. Tasks are handed out one at a time from an atomic counter, so uneven
 * tasks balance themselves.
 *
 * One job runs at a time. A call made while the pool is busy -- from inside a
 * task, or from another decoder in the same program -- runs its tasks on the
 * calling thread, so nothing can deadlock. */
#include <stdlib.h>
#include "pool.h"
#include "../ft8_constants.h"
#ifndef FT8_THREADS
#define FT8_THREADS 1
#endif

#if FT8_THREADS > 1
#include <pthread.h>
#include <stdatomic.h>

static struct {
    void (*fn)(void *, int);
    void *arg;
    int ntasks;
    atomic_int next;
} job;
static pthread_mutex_t owner = PTHREAD_MUTEX_INITIALIZER;   /* held for a whole job */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  wake = PTHREAD_COND_INITIALIZER, idle = PTHREAD_COND_INITIALIZER;
static unsigned long serial;            /* job number, under mu */
static int open_, inside, stopping;     /* under mu: job accepts workers; workers in it */
static pthread_t th[FT8_THREADS];
static int nworkers;

static void work(void) {
    int t;
    while ((t = atomic_fetch_add_explicit(&job.next, 1, memory_order_relaxed)) < job.ntasks)
        job.fn(job.arg, t);
}
static void *worker(void *unused) {
    (void)unused;
    unsigned long seen = 0;
    pthread_mutex_lock(&mu);
    for (;;) {
        while (!stopping && !(open_ && serial != seen)) pthread_cond_wait(&wake, &mu);
        if (stopping) break;
        seen = serial; inside++;
        pthread_mutex_unlock(&mu);
        work();
        pthread_mutex_lock(&mu);
        if (--inside == 0) pthread_cond_signal(&idle);
    }
    pthread_mutex_unlock(&mu);
    return NULL;
}
int ft8_threads(void) {
    static atomic_int cached = 0;
    int n = atomic_load(&cached);
    if (!n) {
        n = FT8_THREADS;
        const char *e = getenv(ENV_THREADS);
        if (e) { int v = atoi(e); if (v >= 1 && v <= FT8_THREADS) n = v; }
        atomic_store(&cached, n);
    }
    return n;
}
void ft8_parallel(void (*fn)(void *, int), void *arg, int ntasks) {
    int want = ft8_threads() - 1;
    if (want < 1 || ntasks < 2 || pthread_mutex_trylock(&owner) != 0) {
        for (int t = 0; t < ntasks; t++) fn(arg, t);
        return;
    }
    while (nworkers < want && pthread_create(&th[nworkers], NULL, worker, NULL) == 0) nworkers++;
    pthread_mutex_lock(&mu);
    job.fn = fn; job.arg = arg; job.ntasks = ntasks; atomic_store(&job.next, 0);
    serial++; open_ = 1;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&mu);
    work();
    pthread_mutex_lock(&mu);
    open_ = 0;                                       /* every task is taken: no more joining */
    while (inside > 0) pthread_cond_wait(&idle, &mu);
    pthread_mutex_unlock(&mu);
    pthread_mutex_unlock(&owner);
}
void ft8_pool_stop(void) {
    pthread_mutex_lock(&owner);
    pthread_mutex_lock(&mu); stopping = 1; pthread_cond_broadcast(&wake); pthread_mutex_unlock(&mu);
    for (int t = 0; t < nworkers; t++) pthread_join(th[t], NULL);
    nworkers = 0; stopping = 0;
    pthread_mutex_unlock(&owner);
}
#else
int  ft8_threads(void) { return 1; }
void ft8_parallel(void (*fn)(void *, int), void *arg, int ntasks) { for (int t = 0; t < ntasks; t++) fn(arg, t); }
void ft8_pool_stop(void) {}
#endif
