#ifndef FLOWMATIC_FLOWMATIC_H
#define FLOWMATIC_FLOWMATIC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(FLOWMATIC_SHARED)
#  if defined(FLOWMATIC_BUILD)
#    define FM_API __declspec(dllexport)
#  else
#    define FM_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && __GNUC__ >= 4
#  define FM_API __attribute__((visibility("default")))
#else
#  define FM_API
#endif

#define FM_NAME "Flowmatic"
#define FM_VERSION "0.1.0"
#define FM_ERRMSG_MAX 512
#define FM_ACTION_MAX 128

#define FM_DEFAULT_TIMEOUT_MS 30000
#define FM_DEFAULT_MAX_STEPS 1000
#define FM_DEFAULT_MAX_ALLOC_BYTES (64u * 1024u * 1024u)
#define FM_DEFAULT_MAX_JSON_BYTES (1024u * 1024u)
#define FM_DEFAULT_MAX_JSON_DEPTH 64
#define FM_DEFAULT_MAX_STORE_ENTRIES 4096
#define FM_DEFAULT_MAX_PARALLEL 8

#define FM_ACTION_DEFAULT 0
#define FM_ACTION_SUCCESS 1
#define FM_ACTION_FAIL 2
#define FM_ACTION_APPROVED 3
#define FM_ACTION_REJECTED 4
#define FM_ACTION_RETRY 5
#define FM_ACTION_WAIT 99
#define FM_EDGE_END 0

typedef enum fm_status {
    FM_OK = 0,
    FM_ERR_INVALID_ARG = 1,
    FM_ERR_NO_MEMORY = 2,
    FM_ERR_CONFIG = 3,
    FM_ERR_COMPILE = 4,
    FM_ERR_TIMEOUT = 5,
    FM_ERR_MAX_STEPS = 6,
    FM_ERR_EXEC = 7,
    FM_ERR_NOT_FOUND = 8,
    FM_ERR_TYPE = 9,
    FM_ERR_LIMIT = 10,
    FM_ERR_INTERNAL = 11,
    FM_ERR_UNSUPPORTED = 12
} fm_status;

typedef struct fm_error {
    fm_status code;
    char message[FM_ERRMSG_MAX];
} fm_error;

typedef void *(*fm_malloc_fn)(void *ctx, size_t size);
typedef void *(*fm_realloc_fn)(void *ctx, void *ptr, size_t size);
typedef void (*fm_free_fn)(void *ctx, void *ptr);

typedef struct fm_allocator {
    void *ctx;
    fm_malloc_fn malloc_fn;
    fm_realloc_fn realloc_fn;
    fm_free_fn free_fn;
} fm_allocator;

typedef struct fm_limits {
    int64_t timeout_ms;
    int32_t max_steps;
    size_t max_alloc_bytes;
    size_t max_json_bytes;
    int32_t max_json_depth;
    int32_t max_store_entries;
    int32_t max_parallel;
} fm_limits;

typedef enum fm_value_kind {
    FM_NULL = 0,
    FM_BOOL = 1,
    FM_INT = 2,
    FM_FLOAT = 3,
    FM_STRING = 4,
    FM_LIST = 5,
    FM_MAP = 6
} fm_value_kind;

typedef struct fm_value fm_value;
typedef struct fm_store fm_store;
typedef struct fm_node fm_node;
typedef struct fm_registry fm_registry;
typedef struct fm_compiled fm_compiled;

typedef fm_status (*fm_prep_fn)(
    fm_node *node,
    void *user,
    fm_store *shared,
    fm_value **prep_out,
    fm_error *err
);

typedef fm_status (*fm_exec_fn)(
    fm_node *node,
    void *user,
    const fm_value *prep_res,
    fm_value **exec_out,
    fm_error *err
);

typedef fm_status (*fm_post_fn)(
    fm_node *node,
    void *user,
    fm_store *shared,
    const fm_value *prep_res,
    const fm_value *exec_res,
    char *action,
    size_t action_cap,
    fm_error *err
);

typedef fm_status (*fm_fallback_fn)(
    fm_node *node,
    void *user,
    const fm_value *prep_res,
    const fm_error *exec_err,
    fm_value **exec_out,
    fm_error *err
);

typedef struct fm_node_ops {
    fm_prep_fn prep;
    fm_exec_fn exec;
    fm_post_fn post;
    fm_fallback_fn fallback;
} fm_node_ops;

typedef fm_node *(*fm_factory_fn)(
    void *user,
    const fm_value *spec,
    fm_error *err
);

typedef fm_status (*fm_http_fn)(
    void *user,
    const char *method,
    const char *url,
    const char *body,
    char *response,
    size_t response_cap,
    fm_error *err
);

FM_API const char *fm_name(void);
FM_API const char *fm_version(void);
FM_API int fm_threads_enabled(void);
FM_API int fm_action_code(const char *action);
FM_API const char *fm_action_name(int code);

FM_API fm_limits fm_limits_default(void);
FM_API fm_status fm_limits_validate(const fm_limits *limits, fm_error *err);

FM_API fm_status fm_runtime_init(const fm_allocator *allocator, fm_error *err);
FM_API void fm_runtime_shutdown(void);
FM_API size_t fm_runtime_bytes_allocated(void);

FM_API fm_value *fm_value_null(void);
FM_API fm_value *fm_value_bool(int value);
FM_API fm_value *fm_value_int(int64_t value);
FM_API fm_value *fm_value_float(double value);
FM_API fm_value *fm_value_string(const char *value);
FM_API fm_value *fm_value_list(void);
FM_API fm_value *fm_value_map(void);
FM_API fm_value *fm_value_clone(const fm_value *value);
FM_API void fm_value_destroy(fm_value *value);
FM_API fm_value_kind fm_value_kind_of(const fm_value *value);
FM_API int fm_value_as_bool(const fm_value *value, int *out);
FM_API int fm_value_as_int(const fm_value *value, int64_t *out);
FM_API int fm_value_as_float(const fm_value *value, double *out);
FM_API const char *fm_value_as_string(const fm_value *value);
FM_API size_t fm_value_list_len(const fm_value *value);
FM_API const fm_value *fm_value_list_get(const fm_value *value, size_t index);
FM_API fm_status fm_value_list_append(fm_value *list, fm_value *item, fm_error *err);
FM_API size_t fm_value_map_len(const fm_value *value);
FM_API const char *fm_value_map_key_at(const fm_value *value, size_t index);
FM_API const fm_value *fm_value_map_value_at(const fm_value *value, size_t index);
FM_API const fm_value *fm_value_map_get(const fm_value *value, const char *key);
FM_API fm_status fm_value_map_set(fm_value *map, const char *key, fm_value *item, fm_error *err);

FM_API fm_status fm_json_parse(const char *text, size_t len, const fm_limits *limits, fm_value **out, fm_error *err);
FM_API fm_status fm_json_stringify(const fm_value *value, char **out, fm_error *err);
FM_API void fm_dealloc(void *ptr);

FM_API fm_store *fm_store_create(fm_error *err);
FM_API void fm_store_destroy(fm_store *store);
FM_API fm_status fm_store_set(fm_store *store, const char *key, fm_value *value, fm_error *err);
FM_API const fm_value *fm_store_get(const fm_store *store, const char *key);
FM_API int fm_store_has(const fm_store *store, const char *key);
FM_API fm_status fm_store_remove(fm_store *store, const char *key, fm_error *err);
FM_API size_t fm_store_len(const fm_store *store);
FM_API const char *fm_store_key_at(const fm_store *store, size_t index);
FM_API fm_status fm_store_copy_from_value(fm_store *store, const fm_value *map, fm_error *err);
FM_API fm_status fm_store_to_value(const fm_store *store, fm_value **out, fm_error *err);
FM_API fm_status fm_store_lock(fm_store *store, fm_error *err);
FM_API fm_status fm_store_unlock(fm_store *store, fm_error *err);

FM_API fm_node *fm_node_create(
    const fm_node_ops *ops,
    void *user,
    int max_retries,
    int64_t wait_ms,
    fm_error *err
);
FM_API fm_node *fm_batch_node_create(
    const fm_node_ops *ops,
    void *user,
    int max_retries,
    int64_t wait_ms,
    fm_error *err
);
FM_API fm_node *fm_parallel_batch_node_create(
    const fm_node_ops *ops,
    void *user,
    int max_retries,
    int64_t wait_ms,
    fm_error *err
);
FM_API fm_node *fm_flow_create(fm_node *start, const fm_limits *limits, fm_error *err);
FM_API fm_node *fm_batch_flow_create(fm_node *start, const fm_limits *limits, fm_error *err);
FM_API fm_node *fm_parallel_batch_flow_create(fm_node *start, const fm_limits *limits, fm_error *err);
FM_API void fm_node_destroy(fm_node *node);

FM_API fm_status fm_node_set_ops(fm_node *node, const fm_node_ops *ops, void *user, fm_error *err);
FM_API fm_status fm_node_next(fm_node *src, fm_node *tgt, const char *action, fm_error *err);
FM_API fm_status fm_flow_start(fm_node *flow, fm_node *start, fm_error *err);
FM_API fm_status fm_node_set_params(fm_node *node, const fm_store *params, fm_error *err);
FM_API const fm_store *fm_node_params(fm_node *node);
FM_API int fm_cur_retry(void);
FM_API void *fm_node_user(fm_node *node);

FM_API fm_status fm_node_run(
    fm_node *node,
    fm_store *shared,
    char *last_action,
    size_t last_action_cap,
    fm_error *err
);
FM_API fm_status fm_flow_run(
    fm_node *flow,
    fm_store *shared,
    char *last_action,
    size_t last_action_cap,
    fm_error *err
);
FM_API fm_status fm_flow_run_limits(
    fm_node *flow,
    fm_store *shared,
    const fm_limits *limits,
    char *last_action,
    size_t last_action_cap,
    fm_error *err
);

FM_API fm_registry *fm_registry_create(fm_error *err);
FM_API void fm_registry_destroy(fm_registry *registry);
FM_API fm_status fm_registry_register(
    fm_registry *registry,
    const char *type,
    fm_factory_fn factory,
    void *user,
    fm_error *err
);
FM_API int fm_registry_contains(const fm_registry *registry, const char *type);

FM_API fm_compiled *fm_compile(
    fm_registry *registry,
    const char *json,
    const fm_limits *limits,
    fm_error *err
);
FM_API void fm_compiled_destroy(fm_compiled *compiled);
FM_API fm_node *fm_compiled_flow(fm_compiled *compiled);
FM_API fm_node *fm_compiled_node(fm_compiled *compiled, const char *id);
FM_API const char *fm_compiled_start_id(const fm_compiled *compiled);
FM_API fm_limits fm_compiled_limits(const fm_compiled *compiled);

#ifdef __cplusplus
}
#endif

#endif
