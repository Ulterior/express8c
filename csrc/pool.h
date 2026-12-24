/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* pool.h -- run a set of independent tasks on the decoder's threads. */
#ifndef FT8_POOL_H
#define FT8_POOL_H
/* Calls fn(arg,0) .. fn(arg,ntasks-1), in any order and on any thread, and
 * returns when all are done. The calling thread takes part. */
void ft8_parallel(void (*fn)(void *arg, int task), void *arg, int ntasks);
int  ft8_threads(void);       /* threads used, including the caller */
void ft8_pool_stop(void);     /* end the worker threads; the next call restarts them */
#endif
