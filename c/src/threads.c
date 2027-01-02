#include "internal.h"

#ifdef FLOWMATIC_WITH_THREADS

typedef struct fm_job {
    int index;
    fm_status (*fn)(int index, void *ctx, fm_error *err);
    void *ctx;
    fm_status status;
    fm_error err;
    fm_run *run;
    int retry;
} fm_job;

#ifdef _WIN32
static DWORD WINAPI worker_win(LPVOID arg)
{
    fm_job *job = (fm_job *)arg;
    fm_run *prev_run = fm_tls_run();
    int prev_retry = fm_tls_retry();
    fm_tls_set_run(job->run);
    fm_tls_set_retry(job->retry);
    job->status = job->fn(job->index, job->ctx, &job->err);
    fm_tls_set_run(prev_run);
    fm_tls_set_retry(prev_retry);
    return 0;
}
#else
static void *worker_pthread(void *arg)
{
    fm_job *job = (fm_job *)arg;
    fm_run *prev_run = fm_tls_run();
    int prev_retry = fm_tls_retry();
    fm_tls_set_run(job->run);
    fm_tls_set_retry(job->retry);
    job->status = job->fn(job->index, job->ctx, &job->err);
    fm_tls_set_run(prev_run);
    fm_tls_set_retry(prev_retry);
    return NULL;
}
#endif

#endif

fm_status fm_parallel_for(
    int count,
    int max_parallel,
    fm_status (*fn)(int index, void *ctx, fm_error *err),
    void *ctx,
    fm_error *err
)
{
    int i;
    if (count < 0 || fn == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "parallel_for requires a non-negative count and function");
        return FM_ERR_INVALID_ARG;
    }
    if (count == 0) {
        fm_error_clear(err);
        return FM_OK;
    }
#ifndef FLOWMATIC_WITH_THREADS
    (void)max_parallel;
    for (i = 0; i < count; i++) {
        fm_status st = fn(i, ctx, err);
        if (st != FM_OK) {
            return st;
        }
    }
    fm_error_clear(err);
    return FM_OK;
#else
    {
        int wave;
        int parallel = max_parallel > 0 ? max_parallel : FM_DEFAULT_MAX_PARALLEL;
        if (!fm_threads_enabled() || count == 1 || parallel == 1) {
            for (i = 0; i < count; i++) {
                fm_status st = fn(i, ctx, err);
                if (st != FM_OK) {
                    return st;
                }
            }
            fm_error_clear(err);
            return FM_OK;
        }
        for (wave = 0; wave < count; wave += parallel) {
            int n = count - wave;
            fm_job *jobs;
            int j;
            fm_status first = FM_OK;
            if (n > parallel) {
                n = parallel;
            }
            jobs = (fm_job *)fm_malloc((size_t)n * sizeof(*jobs));
            if (jobs == NULL) {
                fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory starting parallel work");
                return FM_ERR_NO_MEMORY;
            }
            memset(jobs, 0, (size_t)n * sizeof(*jobs));
#ifdef _WIN32
            {
                HANDLE *handles = (HANDLE *)fm_malloc((size_t)n * sizeof(*handles));
                if (handles == NULL) {
                    fm_free(jobs);
                    fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory starting parallel work");
                    return FM_ERR_NO_MEMORY;
                }
                for (j = 0; j < n; j++) {
                    jobs[j].index = wave + j;
                    jobs[j].fn = fn;
                    jobs[j].ctx = ctx;
                    jobs[j].run = fm_tls_run();
                    jobs[j].retry = 0;
                    handles[j] = CreateThread(NULL, 0, worker_win, &jobs[j], 0, NULL);
                    if (handles[j] == NULL) {
                        jobs[j].status = jobs[j].fn(jobs[j].index, jobs[j].ctx, &jobs[j].err);
                    }
                }
                for (j = 0; j < n; j++) {
                    if (handles[j] != NULL) {
                        WaitForSingleObject(handles[j], INFINITE);
                        CloseHandle(handles[j]);
                    }
                    if (first == FM_OK && jobs[j].status != FM_OK) {
                        first = jobs[j].status;
                        if (err != NULL) {
                            *err = jobs[j].err;
                        }
                    }
                }
                fm_free(handles);
            }
#else
            {
                pthread_t *threads = (pthread_t *)fm_malloc((size_t)n * sizeof(*threads));
                int *started = (int *)fm_malloc((size_t)n * sizeof(*started));
                if (threads == NULL || started == NULL) {
                    fm_free(threads);
                    fm_free(started);
                    fm_free(jobs);
                    fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory starting parallel work");
                    return FM_ERR_NO_MEMORY;
                }
                for (j = 0; j < n; j++) {
                    jobs[j].index = wave + j;
                    jobs[j].fn = fn;
                    jobs[j].ctx = ctx;
                    jobs[j].run = fm_tls_run();
                    jobs[j].retry = 0;
                    started[j] = pthread_create(&threads[j], NULL, worker_pthread, &jobs[j]) == 0;
                    if (!started[j]) {
                        jobs[j].status = jobs[j].fn(jobs[j].index, jobs[j].ctx, &jobs[j].err);
                    }
                }
                for (j = 0; j < n; j++) {
                    if (started[j]) {
                        pthread_join(threads[j], NULL);
                    }
                    if (first == FM_OK && jobs[j].status != FM_OK) {
                        first = jobs[j].status;
                        if (err != NULL) {
                            *err = jobs[j].err;
                        }
                    }
                }
                fm_free(threads);
                fm_free(started);
            }
#endif
            fm_free(jobs);
            if (first != FM_OK) {
                return first;
            }
        }
        fm_error_clear(err);
        return FM_OK;
    }
#endif
}
