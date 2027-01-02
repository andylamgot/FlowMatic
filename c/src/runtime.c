#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "internal.h"

#include <time.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

static fm_allocator g_alloc;
static int g_ready;
static size_t g_bytes;
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
static CRITICAL_SECTION g_alloc_lock;
static int g_alloc_lock_ready;
#  else
static pthread_mutex_t g_alloc_lock = PTHREAD_MUTEX_INITIALIZER;
#  endif
#endif

static void alloc_lock(void)
{
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
    if (!g_alloc_lock_ready) {
        InitializeCriticalSection(&g_alloc_lock);
        g_alloc_lock_ready = 1;
    }
    EnterCriticalSection(&g_alloc_lock);
#  else
    pthread_mutex_lock(&g_alloc_lock);
#  endif
#endif
}

static void alloc_unlock(void)
{
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
    LeaveCriticalSection(&g_alloc_lock);
#  else
    pthread_mutex_unlock(&g_alloc_lock);
#  endif
#endif
}

static void *default_malloc(void *ctx, size_t size)
{
    (void)ctx;
    return malloc(size);
}

static void *default_realloc(void *ctx, void *ptr, size_t size)
{
    (void)ctx;
    return realloc(ptr, size);
}

static void default_free(void *ctx, void *ptr)
{
    (void)ctx;
    free(ptr);
}

static void use_default_allocator(void)
{
    g_alloc.ctx = NULL;
    g_alloc.malloc_fn = default_malloc;
    g_alloc.realloc_fn = default_realloc;
    g_alloc.free_fn = default_free;
}

void fm_error_clear(fm_error *err)
{
    if (err == NULL) {
        return;
    }
    err->code = FM_OK;
    err->message[0] = '\0';
}

void fm_error_set(fm_error *err, fm_status code, const char *fmt, ...)
{
    va_list ap;
    if (err == NULL) {
        return;
    }
    err->code = code;
    va_start(ap, fmt);
    vsnprintf(err->message, FM_ERRMSG_MAX, fmt, ap);
    va_end(ap);
    err->message[FM_ERRMSG_MAX - 1] = '\0';
}

fm_status fm_runtime_ensure(fm_error *err)
{
    alloc_lock();
    if (!g_ready) {
        use_default_allocator();
        g_ready = 1;
        g_bytes = 0;
    }
    alloc_unlock();
    fm_error_clear(err);
    return FM_OK;
}

fm_status fm_runtime_init(const fm_allocator *allocator, fm_error *err)
{
    alloc_lock();
    if (g_ready && g_bytes != 0) {
        alloc_unlock();
        fm_error_set(err, FM_ERR_CONFIG, "allocator cannot change while allocations are live");
        return FM_ERR_CONFIG;
    }
    if (allocator == NULL) {
        use_default_allocator();
    } else {
        if (allocator->malloc_fn == NULL || allocator->realloc_fn == NULL || allocator->free_fn == NULL) {
            alloc_unlock();
            fm_error_set(err, FM_ERR_INVALID_ARG, "allocator hooks must all be set");
            return FM_ERR_INVALID_ARG;
        }
        g_alloc = *allocator;
    }
    g_ready = 1;
    g_bytes = 0;
    alloc_unlock();
    fm_error_clear(err);
    return FM_OK;
}

void fm_runtime_shutdown(void)
{
    alloc_lock();
    g_ready = 0;
    g_bytes = 0;
    use_default_allocator();
    alloc_unlock();
}

size_t fm_runtime_bytes_allocated(void)
{
    size_t bytes;
    alloc_lock();
    bytes = g_bytes;
    alloc_unlock();
    return bytes;
}

void *fm_malloc(size_t size)
{
    void *ptr;
    size_t total;
    fm_runtime_ensure(NULL);
    if (size == 0) {
        size = 1;
    }
    total = size + sizeof(size_t);
    alloc_lock();
    ptr = g_alloc.malloc_fn(g_alloc.ctx, total);
    if (ptr == NULL) {
        alloc_unlock();
        return NULL;
    }
    *(size_t *)ptr = size;
    g_bytes += size;
    alloc_unlock();
    return (char *)ptr + sizeof(size_t);
}

void *fm_realloc(void *ptr, size_t size)
{
    void *raw;
    void *next;
    size_t old;
    size_t total;
    if (ptr == NULL) {
        return fm_malloc(size);
    }
    if (size == 0) {
        fm_free(ptr);
        return NULL;
    }
    raw = (char *)ptr - sizeof(size_t);
    old = *(size_t *)raw;
    total = size + sizeof(size_t);
    alloc_lock();
    next = g_alloc.realloc_fn(g_alloc.ctx, raw, total);
    if (next == NULL) {
        alloc_unlock();
        return NULL;
    }
    *(size_t *)next = size;
    if (size >= old) {
        g_bytes += size - old;
    } else {
        g_bytes -= old - size;
    }
    alloc_unlock();
    return (char *)next + sizeof(size_t);
}

void fm_dealloc(void *ptr)
{
    fm_free(ptr);
}

void fm_free(void *ptr)
{
    void *raw;
    size_t old;
    if (ptr == NULL) {
        return;
    }
    raw = (char *)ptr - sizeof(size_t);
    old = *(size_t *)raw;
    alloc_lock();
    if (g_bytes >= old) {
        g_bytes -= old;
    } else {
        g_bytes = 0;
    }
    g_alloc.free_fn(g_alloc.ctx, raw);
    alloc_unlock();
}

char *fm_strdup(const char *s)
{
    size_t n;
    char *out;
    if (s == NULL) {
        return NULL;
    }
    n = strlen(s);
    out = (char *)fm_malloc(n + 1);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, s, n + 1);
    return out;
}

const char *fm_name(void)
{
    return FM_NAME;
}

const char *fm_version(void)
{
    return FM_VERSION;
}

int fm_threads_enabled(void)
{
#ifdef FLOWMATIC_WITH_THREADS
    return 1;
#else
    return 0;
#endif
}

int fm_action_code(const char *action)
{
    if (action == NULL || action[0] == '\0' || strcmp(action, "default") == 0) {
        return FM_ACTION_DEFAULT;
    }
    if (strcmp(action, "SUCCESS") == 0) {
        return FM_ACTION_SUCCESS;
    }
    if (strcmp(action, "FAIL") == 0) {
        return FM_ACTION_FAIL;
    }
    if (strcmp(action, "APPROVED") == 0) {
        return FM_ACTION_APPROVED;
    }
    if (strcmp(action, "REJECTED") == 0) {
        return FM_ACTION_REJECTED;
    }
    if (strcmp(action, "RETRY") == 0) {
        return FM_ACTION_RETRY;
    }
    if (strcmp(action, "WAIT") == 0) {
        return FM_ACTION_WAIT;
    }
    return -1;
}

const char *fm_action_name(int code)
{
    switch (code) {
    case FM_ACTION_DEFAULT:
        return "default";
    case FM_ACTION_SUCCESS:
        return "SUCCESS";
    case FM_ACTION_FAIL:
        return "FAIL";
    case FM_ACTION_APPROVED:
        return "APPROVED";
    case FM_ACTION_REJECTED:
        return "REJECTED";
    case FM_ACTION_RETRY:
        return "RETRY";
    case FM_ACTION_WAIT:
        return "WAIT";
    default:
        return NULL;
    }
}

fm_limits fm_limits_default(void)
{
    fm_limits limits;
    limits.timeout_ms = FM_DEFAULT_TIMEOUT_MS;
    limits.max_steps = FM_DEFAULT_MAX_STEPS;
    limits.max_alloc_bytes = FM_DEFAULT_MAX_ALLOC_BYTES;
    limits.max_json_bytes = FM_DEFAULT_MAX_JSON_BYTES;
    limits.max_json_depth = FM_DEFAULT_MAX_JSON_DEPTH;
    limits.max_store_entries = FM_DEFAULT_MAX_STORE_ENTRIES;
    limits.max_parallel = FM_DEFAULT_MAX_PARALLEL;
    return limits;
}

fm_status fm_limits_validate(const fm_limits *limits, fm_error *err)
{
    if (limits == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "limits is NULL");
        return FM_ERR_INVALID_ARG;
    }
    if (limits->timeout_ms <= 0) {
        fm_error_set(err, FM_ERR_CONFIG, "timeout must be positive");
        return FM_ERR_CONFIG;
    }
    if (limits->max_steps < 1) {
        fm_error_set(err, FM_ERR_CONFIG, "maxSteps must be >= 1");
        return FM_ERR_CONFIG;
    }
    if (limits->max_json_depth < 1) {
        fm_error_set(err, FM_ERR_CONFIG, "max_json_depth must be >= 1");
        return FM_ERR_CONFIG;
    }
    if (limits->max_store_entries < 1) {
        fm_error_set(err, FM_ERR_CONFIG, "max_store_entries must be >= 1");
        return FM_ERR_CONFIG;
    }
    if (limits->max_parallel < 1) {
        fm_error_set(err, FM_ERR_CONFIG, "max_parallel must be >= 1");
        return FM_ERR_CONFIG;
    }
    fm_error_clear(err);
    return FM_OK;
}

int64_t fm_now_ms(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&now);
    return (int64_t)((now.QuadPart * 1000) / freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
#endif
}

void fm_sleep_ms(int64_t ms)
{
    if (ms <= 0) {
        return;
    }
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    {
        struct timespec ts;
        ts.tv_sec = (time_t)(ms / 1000);
        ts.tv_nsec = (long)((ms % 1000) * 1000000L);
        nanosleep(&ts, NULL);
    }
#endif
}

#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
static __declspec(thread) fm_run *tls_run;
static __declspec(thread) int tls_retry;
static __declspec(thread) fm_param_slot *tls_params;
static __declspec(thread) int tls_params_active;
#  else
static __thread fm_run *tls_run;
static __thread int tls_retry;
static __thread fm_param_slot *tls_params;
static __thread int tls_params_active;
#  endif
#else
static fm_run *tls_run;
static int tls_retry;
static fm_param_slot *tls_params;
static int tls_params_active;
#endif

fm_run *fm_tls_run(void)
{
    return tls_run;
}

void fm_tls_set_run(fm_run *run)
{
    tls_run = run;
}

int fm_tls_retry(void)
{
    return tls_retry;
}

void fm_tls_set_retry(int value)
{
    tls_retry = value;
}

static void params_list_destroy(fm_param_slot *slot)
{
    fm_param_slot *next;
    while (slot != NULL) {
        next = slot->next;
        fm_store_destroy(slot->params);
        fm_free(slot);
        slot = next;
    }
}

fm_status fm_tls_params_begin(fm_error *err)
{
    if (tls_params_active) {
        fm_error_set(err, FM_ERR_INTERNAL, "parallel params overlay is already active");
        return FM_ERR_INTERNAL;
    }
    tls_params = NULL;
    tls_params_active = 1;
    fm_error_clear(err);
    return FM_OK;
}

void fm_tls_params_end(void)
{
    params_list_destroy(tls_params);
    tls_params = NULL;
    tls_params_active = 0;
}

static void run_lock(fm_run *run)
{
#ifdef FLOWMATIC_WITH_THREADS
    if (run != NULL && run->lock_ready) {
#  ifdef _WIN32
        EnterCriticalSection(&run->lock);
#  else
        pthread_mutex_lock(&run->lock);
#  endif
    }
#else
    (void)run;
#endif
}

static void run_unlock(fm_run *run)
{
#ifdef FLOWMATIC_WITH_THREADS
    if (run != NULL && run->lock_ready) {
#  ifdef _WIN32
        LeaveCriticalSection(&run->lock);
#  else
        pthread_mutex_unlock(&run->lock);
#  endif
    }
#else
    (void)run;
#endif
}

fm_status fm_run_begin(const fm_limits *limits, fm_run **out, fm_error *err)
{
    fm_run *run;
    fm_limits use;
    fm_status st;
    if (out == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "run output is NULL");
        return FM_ERR_INVALID_ARG;
    }
    use = limits != NULL ? *limits : fm_limits_default();
    st = fm_limits_validate(&use, err);
    if (st != FM_OK) {
        return st;
    }
    run = (fm_run *)fm_malloc(sizeof(*run));
    if (run == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating run");
        return FM_ERR_NO_MEMORY;
    }
    memset(run, 0, sizeof(*run));
    run->limits = use;
    run->started_ms = fm_now_ms();
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
    InitializeCriticalSection(&run->lock);
#  else
    {
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&run->lock, &attr);
        pthread_mutexattr_destroy(&attr);
    }
#  endif
    run->lock_ready = 1;
#endif
    *out = run;
    fm_error_clear(err);
    return FM_OK;
}

void fm_run_end(fm_run *run)
{
    fm_param_slot *slot;
    fm_param_slot *next;
    if (run == NULL) {
        return;
    }
    slot = run->params;
    while (slot != NULL) {
        next = slot->next;
        fm_store_destroy(slot->params);
        fm_free(slot);
        slot = next;
    }
#ifdef FLOWMATIC_WITH_THREADS
    if (run->lock_ready) {
#  ifdef _WIN32
        DeleteCriticalSection(&run->lock);
#  else
        pthread_mutex_destroy(&run->lock);
#  endif
    }
#endif
    fm_free(run);
}

fm_status fm_run_check_timeout(fm_run *run, fm_error *err)
{
    int64_t elapsed;
    if (run == NULL) {
        return FM_OK;
    }
    elapsed = fm_now_ms() - run->started_ms;
    if (elapsed > run->limits.timeout_ms) {
        fm_error_set(
            err,
            FM_ERR_TIMEOUT,
            "Flow exceeded timeout of %lldms after %lldms",
            (long long)run->limits.timeout_ms,
            (long long)elapsed
        );
        return FM_ERR_TIMEOUT;
    }
    if (run->limits.max_alloc_bytes > 0 && fm_runtime_bytes_allocated() > run->limits.max_alloc_bytes) {
        fm_error_set(err, FM_ERR_LIMIT, "Flow exceeded max_alloc_bytes=%lu", (unsigned long)run->limits.max_alloc_bytes);
        return FM_ERR_LIMIT;
    }
    return FM_OK;
}

fm_status fm_run_record_step(fm_run *run, fm_error *err)
{
    fm_status st;
    if (run == NULL) {
        fm_error_set(err, FM_ERR_INTERNAL, "No Flowmatic run is active");
        return FM_ERR_INTERNAL;
    }
    run_lock(run);
    run->steps += 1;
    if (run->steps > run->limits.max_steps) {
        run_unlock(run);
        fm_error_set(
            err,
            FM_ERR_MAX_STEPS,
            "Flow exceeded maxSteps=%d; a cyclic or runaway graph was stopped",
            (int)run->limits.max_steps
        );
        return FM_ERR_MAX_STEPS;
    }
    run_unlock(run);
    st = fm_run_check_timeout(run, err);
    return st;
}

fm_store *fm_run_params_of(fm_run *run, fm_node *node, fm_error *err)
{
    fm_param_slot *slot;
    fm_store *created;
    if (node == NULL) {
        return NULL;
    }
    if (tls_params_active) {
        slot = tls_params;
        while (slot != NULL) {
            if (slot->node == node) {
                return slot->params;
            }
            slot = slot->next;
        }
        created = fm_store_create_limit(run != NULL ? run->limits.max_store_entries : FM_DEFAULT_MAX_STORE_ENTRIES, err);
        if (created == NULL) {
            return NULL;
        }
        slot = (fm_param_slot *)fm_malloc(sizeof(*slot));
        if (slot == NULL) {
            fm_store_destroy(created);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory storing params");
            return NULL;
        }
        slot->node = node;
        slot->params = created;
        slot->next = tls_params;
        tls_params = slot;
        return created;
    }
    if (run == NULL) {
        return node->local_params;
    }
    run_lock(run);
    slot = run->params;
    while (slot != NULL) {
        if (slot->node == node) {
            fm_store *found = slot->params;
            run_unlock(run);
            return found;
        }
        slot = slot->next;
    }
    run_unlock(run);
    created = fm_store_create_limit(run->limits.max_store_entries, err);
    if (created == NULL) {
        return NULL;
    }
    slot = (fm_param_slot *)fm_malloc(sizeof(*slot));
    if (slot == NULL) {
        fm_store_destroy(created);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory storing params");
        return NULL;
    }
    slot->node = node;
    slot->params = created;
    run_lock(run);
    slot->next = run->params;
    run->params = slot;
    run_unlock(run);
    return created;
}

fm_status fm_run_set_params(fm_run *run, fm_node *node, const fm_store *params, fm_error *err)
{
    fm_store *dst;
    fm_store *clone;
    fm_status st;
    size_t i;
    if (node == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "node is NULL");
        return FM_ERR_INVALID_ARG;
    }
    if (run == NULL) {
        fm_store_destroy(node->local_params);
        if (params == NULL) {
            node->local_params = fm_store_create(err);
            return node->local_params != NULL ? FM_OK : FM_ERR_NO_MEMORY;
        }
        st = fm_store_clone(params, &node->local_params, err);
        return st;
    }
    dst = fm_run_params_of(run, node, err);
    if (dst == NULL) {
        return err != NULL && err->code != FM_OK ? err->code : FM_ERR_NO_MEMORY;
    }
    if (params == NULL) {
        while (fm_store_len(dst) > 0) {
            const char *key = fm_store_key_at(dst, 0);
            fm_store_remove(dst, key, err);
        }
        fm_error_clear(err);
        return FM_OK;
    }
    st = fm_store_clone(params, &clone, err);
    if (st != FM_OK) {
        return st;
    }
    while (fm_store_len(dst) > 0) {
        const char *key = fm_store_key_at(dst, 0);
        fm_store_remove(dst, key, err);
    }
    for (i = 0; i < fm_store_len(clone); i++) {
        const char *key = fm_store_key_at(clone, i);
        fm_value *copy = fm_value_clone(fm_store_get(clone, key));
        if (copy == NULL) {
            fm_store_destroy(clone);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory copying params");
            return FM_ERR_NO_MEMORY;
        }
        st = fm_store_set(dst, key, copy, err);
        if (st != FM_OK) {
            fm_value_destroy(copy);
            fm_store_destroy(clone);
            return st;
        }
    }
    fm_store_destroy(clone);
    fm_error_clear(err);
    return FM_OK;
}
