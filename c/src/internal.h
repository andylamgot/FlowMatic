#ifndef FLOWMATIC_INTERNAL_H
#define FLOWMATIC_INTERNAL_H

#include "flowmatic/flowmatic.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
#    ifndef WIN32_LEAN_AND_MEAN
#      define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h>
#  else
#    include <pthread.h>
#  endif
#endif

enum fm_node_kind {
    FM_KIND_NODE = 0,
    FM_KIND_BATCH_NODE = 1,
    FM_KIND_PARALLEL_BATCH_NODE = 2,
    FM_KIND_FLOW = 3,
    FM_KIND_BATCH_FLOW = 4,
    FM_KIND_PARALLEL_BATCH_FLOW = 5
};

typedef struct fm_map_entry {
    char *key;
    fm_value *value;
} fm_map_entry;

typedef struct fm_map {
    fm_map_entry *entries;
    size_t len;
    size_t cap;
} fm_map;

struct fm_value {
    fm_value_kind kind;
    int boolean;
    int64_t integer;
    double floating;
    char *string;
    fm_value **items;
    size_t item_len;
    size_t item_cap;
    fm_map map;
};

struct fm_store {
    fm_map map;
    int32_t max_entries;
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
    CRITICAL_SECTION lock;
#  else
    pthread_mutex_t lock;
#  endif
    int lock_ready;
#endif
};

typedef struct fm_succ {
    char *action;
    fm_node *target;
    struct fm_succ *next;
} fm_succ;

struct fm_node {
    enum fm_node_kind kind;
    fm_node_ops ops;
    void *user;
    int max_retries;
    int64_t wait_ms;
    fm_store *local_params;
    fm_succ *successors;
    fm_node *start_node;
    fm_limits limits;
    int compiled_owned;
};

typedef struct fm_param_slot {
    fm_node *node;
    fm_store *params;
    struct fm_param_slot *next;
} fm_param_slot;

typedef struct fm_run {
    fm_limits limits;
    int64_t started_ms;
    int32_t steps;
    fm_param_slot *params;
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
    CRITICAL_SECTION lock;
#  else
    pthread_mutex_t lock;
#  endif
    int lock_ready;
#endif
} fm_run;

typedef struct fm_reg_entry {
    char *type;
    fm_factory_fn factory;
    void *user;
    struct fm_reg_entry *next;
} fm_reg_entry;

struct fm_registry {
    fm_reg_entry *head;
};

typedef struct fm_compiled_entry {
    char *id;
    fm_node *node;
    struct fm_compiled_entry *next;
} fm_compiled_entry;

struct fm_compiled {
    fm_node *flow;
    fm_compiled_entry *nodes;
    char *start_id;
    fm_limits limits;
};

void *fm_malloc(size_t size);
void *fm_realloc(void *ptr, size_t size);
void fm_free(void *ptr);
char *fm_strdup(const char *s);
void fm_error_clear(fm_error *err);
void fm_error_set(fm_error *err, fm_status code, const char *fmt, ...);
fm_status fm_runtime_ensure(fm_error *err);

int64_t fm_now_ms(void);
void fm_sleep_ms(int64_t ms);

fm_run *fm_tls_run(void);
void fm_tls_set_run(fm_run *run);
int fm_tls_retry(void);
void fm_tls_set_retry(int value);
fm_status fm_tls_params_begin(fm_error *err);
void fm_tls_params_end(void);

fm_status fm_map_init(fm_map *map);
void fm_map_clear(fm_map *map);
fm_status fm_map_set(fm_map *map, const char *key, fm_value *value, int32_t max_entries, fm_error *err);
fm_value *fm_map_get(const fm_map *map, const char *key);
int fm_map_has(const fm_map *map, const char *key);
fm_status fm_map_remove(fm_map *map, const char *key);
fm_status fm_map_clone_into(fm_map *dst, const fm_map *src, fm_error *err);

fm_store *fm_store_create_limit(int32_t max_entries, fm_error *err);
fm_status fm_store_clone(const fm_store *src, fm_store **out, fm_error *err);

fm_status fm_run_begin(const fm_limits *limits, fm_run **out, fm_error *err);
void fm_run_end(fm_run *run);
fm_status fm_run_record_step(fm_run *run, fm_error *err);
fm_status fm_run_check_timeout(fm_run *run, fm_error *err);
fm_store *fm_run_params_of(fm_run *run, fm_node *node, fm_error *err);
fm_status fm_run_set_params(fm_run *run, fm_node *node, const fm_store *params, fm_error *err);

fm_status fm_node_run_internal(fm_node *node, fm_store *shared, char *action, size_t action_cap, fm_error *err);
fm_status fm_flow_orchestrate(fm_node *flow, fm_store *shared, const fm_store *params, char *action, size_t action_cap, fm_error *err);
fm_node *fm_node_successor(fm_node *node, const char *action);
int fm_node_is_flow(const fm_node *node);

fm_status fm_parallel_for(
    int count,
    int max_parallel,
    fm_status (*fn)(int index, void *ctx, fm_error *err),
    void *ctx,
    fm_error *err
);

#endif
