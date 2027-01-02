#include "internal.h"

static fm_status default_prep(
    fm_node *node,
    void *user,
    fm_store *shared,
    fm_value **prep_out,
    fm_error *err
)
{
    (void)node;
    (void)user;
    (void)shared;
    (void)err;
    *prep_out = NULL;
    return FM_OK;
}

static fm_status default_exec(
    fm_node *node,
    void *user,
    const fm_value *prep_res,
    fm_value **exec_out,
    fm_error *err
)
{
    (void)node;
    (void)user;
    (void)prep_res;
    (void)err;
    *exec_out = NULL;
    return FM_OK;
}

static fm_status default_post(
    fm_node *node,
    void *user,
    fm_store *shared,
    const fm_value *prep_res,
    const fm_value *exec_res,
    char *action,
    size_t action_cap,
    fm_error *err
)
{
    (void)user;
    (void)shared;
    (void)prep_res;
    (void)err;
    if (fm_node_is_flow(node) && exec_res != NULL && fm_value_kind_of(exec_res) == FM_STRING) {
        const char *s = fm_value_as_string(exec_res);
        if (s != NULL && action != NULL && action_cap > 0) {
            strncpy(action, s, action_cap - 1);
            action[action_cap - 1] = '\0';
        }
    } else if (action != NULL && action_cap > 0) {
        action[0] = '\0';
    }
    return FM_OK;
}

int fm_node_is_flow(const fm_node *node)
{
    return node != NULL && (node->kind == FM_KIND_FLOW || node->kind == FM_KIND_BATCH_FLOW || node->kind == FM_KIND_PARALLEL_BATCH_FLOW);
}

static fm_node *node_alloc(enum fm_node_kind kind, fm_error *err)
{
    fm_node *node;
    fm_runtime_ensure(err);
    node = (fm_node *)fm_malloc(sizeof(*node));
    if (node == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating node");
        return NULL;
    }
    memset(node, 0, sizeof(*node));
    node->kind = kind;
    node->max_retries = 1;
    node->local_params = fm_store_create(err);
    if (node->local_params == NULL) {
        fm_free(node);
        return NULL;
    }
    node->ops.prep = default_prep;
    node->ops.exec = default_exec;
    node->ops.post = default_post;
    node->limits = fm_limits_default();
    return node;
}

static fm_status apply_ops(fm_node *node, const fm_node_ops *ops, void *user, int max_retries, int64_t wait_ms, fm_error *err)
{
    if (max_retries < 1) {
        fm_error_set(err, FM_ERR_CONFIG, "maxRetries must be >= 1");
        return FM_ERR_CONFIG;
    }
    if (wait_ms < 0) {
        fm_error_set(err, FM_ERR_CONFIG, "wait_ms must be >= 0");
        return FM_ERR_CONFIG;
    }
    if (ops != NULL) {
        if (ops->prep != NULL) {
            node->ops.prep = ops->prep;
        }
        if (ops->exec != NULL) {
            node->ops.exec = ops->exec;
        }
        if (ops->post != NULL) {
            node->ops.post = ops->post;
        }
        node->ops.fallback = ops->fallback;
    }
    node->user = user;
    node->max_retries = max_retries;
    node->wait_ms = wait_ms;
    fm_error_clear(err);
    return FM_OK;
}

fm_node *fm_node_create(const fm_node_ops *ops, void *user, int max_retries, int64_t wait_ms, fm_error *err)
{
    fm_node *node = node_alloc(FM_KIND_NODE, err);
    if (node == NULL) {
        return NULL;
    }
    if (apply_ops(node, ops, user, max_retries <= 0 ? max_retries : max_retries, wait_ms, err) != FM_OK) {
        fm_node_destroy(node);
        return NULL;
    }
    return node;
}

fm_node *fm_batch_node_create(const fm_node_ops *ops, void *user, int max_retries, int64_t wait_ms, fm_error *err)
{
    fm_node *node = node_alloc(FM_KIND_BATCH_NODE, err);
    if (node == NULL) {
        return NULL;
    }
    if (apply_ops(node, ops, user, max_retries, wait_ms, err) != FM_OK) {
        fm_node_destroy(node);
        return NULL;
    }
    return node;
}

fm_node *fm_parallel_batch_node_create(const fm_node_ops *ops, void *user, int max_retries, int64_t wait_ms, fm_error *err)
{
    fm_node *node = node_alloc(FM_KIND_PARALLEL_BATCH_NODE, err);
    if (node == NULL) {
        return NULL;
    }
    if (apply_ops(node, ops, user, max_retries, wait_ms, err) != FM_OK) {
        fm_node_destroy(node);
        return NULL;
    }
    return node;
}

static fm_node *flow_alloc(enum fm_node_kind kind, fm_node *start, const fm_limits *limits, fm_error *err)
{
    fm_node *node = node_alloc(kind, err);
    fm_limits use;
    if (node == NULL) {
        return NULL;
    }
    use = limits != NULL ? *limits : fm_limits_default();
    if (fm_limits_validate(&use, err) != FM_OK) {
        fm_node_destroy(node);
        return NULL;
    }
    node->start_node = start;
    node->limits = use;
    return node;
}

fm_node *fm_flow_create(fm_node *start, const fm_limits *limits, fm_error *err)
{
    return flow_alloc(FM_KIND_FLOW, start, limits, err);
}

fm_node *fm_batch_flow_create(fm_node *start, const fm_limits *limits, fm_error *err)
{
    return flow_alloc(FM_KIND_BATCH_FLOW, start, limits, err);
}

fm_node *fm_parallel_batch_flow_create(fm_node *start, const fm_limits *limits, fm_error *err)
{
    return flow_alloc(FM_KIND_PARALLEL_BATCH_FLOW, start, limits, err);
}

void fm_node_destroy(fm_node *node)
{
    fm_succ *succ;
    fm_succ *next;
    if (node == NULL) {
        return;
    }
    succ = node->successors;
    while (succ != NULL) {
        next = succ->next;
        fm_free(succ->action);
        fm_free(succ);
        succ = next;
    }
    fm_store_destroy(node->local_params);
    fm_free(node);
}

fm_status fm_node_set_ops(fm_node *node, const fm_node_ops *ops, void *user, fm_error *err)
{
    if (node == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "node is NULL");
        return FM_ERR_INVALID_ARG;
    }
    node->ops.prep = default_prep;
    node->ops.exec = default_exec;
    node->ops.post = default_post;
    node->ops.fallback = NULL;
    if (ops != NULL) {
        if (ops->prep != NULL) {
            node->ops.prep = ops->prep;
        }
        if (ops->exec != NULL) {
            node->ops.exec = ops->exec;
        }
        if (ops->post != NULL) {
            node->ops.post = ops->post;
        }
        node->ops.fallback = ops->fallback;
    }
    node->user = user;
    fm_error_clear(err);
    return FM_OK;
}

fm_status fm_node_next(fm_node *src, fm_node *tgt, const char *action, fm_error *err)
{
    fm_succ *succ;
    const char *key = (action == NULL || action[0] == '\0') ? "default" : action;
    if (src == NULL || tgt == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "next requires source and target nodes");
        return FM_ERR_INVALID_ARG;
    }
    succ = src->successors;
    while (succ != NULL) {
        if (strcmp(succ->action, key) == 0) {
            succ->target = tgt;
            fm_error_clear(err);
            return FM_OK;
        }
        succ = succ->next;
    }
    succ = (fm_succ *)fm_malloc(sizeof(*succ));
    if (succ == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory adding successor");
        return FM_ERR_NO_MEMORY;
    }
    succ->action = fm_strdup(key);
    if (succ->action == NULL) {
        fm_free(succ);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory adding successor");
        return FM_ERR_NO_MEMORY;
    }
    succ->target = tgt;
    succ->next = src->successors;
    src->successors = succ;
    fm_error_clear(err);
    return FM_OK;
}

fm_node *fm_node_successor(fm_node *node, const char *action)
{
    fm_succ *succ;
    const char *key = (action == NULL || action[0] == '\0') ? "default" : action;
    if (node == NULL) {
        return NULL;
    }
    succ = node->successors;
    while (succ != NULL) {
        if (strcmp(succ->action, key) == 0) {
            return succ->target;
        }
        succ = succ->next;
    }
    return NULL;
}

fm_status fm_flow_start(fm_node *flow, fm_node *start, fm_error *err)
{
    if (flow == NULL || !fm_node_is_flow(flow) || start == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "flow start requires a flow and a start node");
        return FM_ERR_INVALID_ARG;
    }
    flow->start_node = start;
    fm_error_clear(err);
    return FM_OK;
}

fm_status fm_node_set_params(fm_node *node, const fm_store *params, fm_error *err)
{
    return fm_run_set_params(fm_tls_run(), node, params, err);
}

const fm_store *fm_node_params(fm_node *node)
{
    fm_run *run = fm_tls_run();
    fm_error err;
    if (node == NULL) {
        return NULL;
    }
    if (run != NULL) {
        return fm_run_params_of(run, node, &err);
    }
    return node->local_params;
}

int fm_cur_retry(void)
{
    return fm_tls_retry();
}

void *fm_node_user(fm_node *node)
{
    return node == NULL ? NULL : node->user;
}

static fm_status exec_once_with_retries(fm_node *node, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    int attempt;
    fm_error last;
    fm_status st = FM_ERR_EXEC;
    fm_error_clear(&last);
    for (attempt = 0; attempt < node->max_retries; attempt++) {
        fm_run *run = fm_tls_run();
        fm_tls_set_retry(attempt);
        if (run != NULL) {
            st = fm_run_check_timeout(run, err);
            if (st != FM_OK) {
                return st;
            }
        }
        *exec_out = NULL;
        st = node->ops.exec(node, node->user, prep_res, exec_out, err);
        if (st == FM_OK) {
            return FM_OK;
        }
        if (err != NULL) {
            last = *err;
        } else {
            fm_error_set(&last, st, "exec failed");
        }
        fm_value_destroy(*exec_out);
        *exec_out = NULL;
        if (attempt == node->max_retries - 1) {
            if (node->ops.fallback != NULL) {
                st = node->ops.fallback(node, node->user, prep_res, &last, exec_out, err);
                return st;
            }
            if (err != NULL) {
                *err = last;
            }
            return last.code != FM_OK ? last.code : FM_ERR_EXEC;
        }
        if (node->wait_ms > 0) {
            fm_sleep_ms(node->wait_ms);
        }
    }
    fm_error_set(err, FM_ERR_EXEC, "exec failed without an exception");
    return FM_ERR_EXEC;
}

typedef struct batch_item_ctx {
    fm_node *node;
    fm_value *items;
    fm_value *results;
    fm_error *errors;
    fm_status *statuses;
} batch_item_ctx;

static fm_status batch_item_fn(int index, void *raw, fm_error *err)
{
    batch_item_ctx *ctx = (batch_item_ctx *)raw;
    const fm_value *item = fm_value_list_get(ctx->items, (size_t)index);
    fm_value *exec_out = NULL;
    int prev = fm_tls_retry();
    fm_status st;
    fm_tls_set_retry(0);
    st = exec_once_with_retries(ctx->node, item, &exec_out, err);
    fm_tls_set_retry(prev);
    ctx->statuses[index] = st;
    if (st != FM_OK) {
        if (err != NULL) {
            ctx->errors[index] = *err;
        }
        fm_value_destroy(exec_out);
        return st;
    }
    if (exec_out == NULL) {
        exec_out = fm_value_null();
    }
    fm_value_destroy(ctx->results->items[index]);
    ctx->results->items[index] = exec_out;
    return FM_OK;
}

static fm_status as_item_list(const fm_value *prep_res, fm_value **out, fm_error *err)
{
    fm_value *list;
    fm_value *clone;
    if (prep_res == NULL || fm_value_kind_of(prep_res) == FM_NULL) {
        *out = fm_value_list();
        if (*out == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating empty batch");
            return FM_ERR_NO_MEMORY;
        }
        return FM_OK;
    }
    if (fm_value_kind_of(prep_res) == FM_LIST) {
        *out = fm_value_clone(prep_res);
        if (*out == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory cloning batch");
            return FM_ERR_NO_MEMORY;
        }
        return FM_OK;
    }
    list = fm_value_list();
    clone = fm_value_clone(prep_res);
    if (list == NULL || clone == NULL || fm_value_list_append(list, clone, err) != FM_OK) {
        fm_value_destroy(list);
        fm_value_destroy(clone);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory wrapping batch item");
        return FM_ERR_NO_MEMORY;
    }
    *out = list;
    return FM_OK;
}

static fm_status exec_batch(fm_node *node, const fm_value *prep_res, int parallel, fm_value **exec_out, fm_error *err)
{
    fm_value *items = NULL;
    fm_value *results;
    batch_item_ctx ctx;
    fm_status st;
    size_t n;
    size_t i;
    int max_parallel;
    fm_run *run = fm_tls_run();
    st = as_item_list(prep_res, &items, err);
    if (st != FM_OK) {
        return st;
    }
    n = fm_value_list_len(items);
    results = fm_value_list();
    if (results == NULL) {
        fm_value_destroy(items);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating batch results");
        return FM_ERR_NO_MEMORY;
    }
    for (i = 0; i < n; i++) {
        fm_value *slot = fm_value_null();
        if (slot == NULL || fm_value_list_append(results, slot, err) != FM_OK) {
            fm_value_destroy(slot);
            fm_value_destroy(items);
            fm_value_destroy(results);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating batch results");
            return FM_ERR_NO_MEMORY;
        }
    }
    ctx.node = node;
    ctx.items = items;
    ctx.results = results;
    ctx.errors = NULL;
    ctx.statuses = NULL;
    if (n > 0) {
        ctx.errors = (fm_error *)fm_malloc(n * sizeof(fm_error));
        ctx.statuses = (fm_status *)fm_malloc(n * sizeof(fm_status));
        if (ctx.errors == NULL || ctx.statuses == NULL) {
            fm_free(ctx.errors);
            fm_free(ctx.statuses);
            fm_value_destroy(items);
            fm_value_destroy(results);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating batch results");
            return FM_ERR_NO_MEMORY;
        }
        memset(ctx.errors, 0, n * sizeof(fm_error));
        memset(ctx.statuses, 0, n * sizeof(fm_status));
    }
    max_parallel = 1;
    if (parallel) {
        max_parallel = run != NULL ? run->limits.max_parallel : node->limits.max_parallel;
    }
    st = fm_parallel_for((int)n, max_parallel, batch_item_fn, &ctx, err);
    fm_free(ctx.errors);
    fm_free(ctx.statuses);
    fm_value_destroy(items);
    if (st != FM_OK) {
        fm_value_destroy(results);
        return st;
    }
    *exec_out = results;
    return FM_OK;
}

fm_status fm_node_run_internal(fm_node *node, fm_store *shared, char *action, size_t action_cap, fm_error *err)
{
    fm_value *prep_res = NULL;
    fm_value *exec_res = NULL;
    fm_value *orch_value = NULL;
    fm_status st;
    char local_action[FM_ACTION_MAX];
    if (node == NULL || shared == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "node run requires node and shared store");
        return FM_ERR_INVALID_ARG;
    }
    if (action == NULL || action_cap == 0) {
        action = local_action;
        action_cap = sizeof(local_action);
    }
    action[0] = '\0';
    st = node->ops.prep(node, node->user, shared, &prep_res, err);
    if (st != FM_OK) {
        fm_value_destroy(prep_res);
        return st;
    }
    if (fm_node_is_flow(node)) {
        st = fm_flow_orchestrate(node, shared, NULL, action, action_cap, err);
        if (st != FM_OK) {
            fm_value_destroy(prep_res);
            return st;
        }
        if (action[0] != '\0') {
            orch_value = fm_value_string(action);
        } else {
            orch_value = fm_value_null();
        }
        action[0] = '\0';
        st = node->ops.post(node, node->user, shared, prep_res, orch_value, action, action_cap, err);
        fm_value_destroy(prep_res);
        fm_value_destroy(orch_value);
        return st;
    }
    if (node->kind == FM_KIND_BATCH_NODE) {
        st = exec_batch(node, prep_res, 0, &exec_res, err);
    } else if (node->kind == FM_KIND_PARALLEL_BATCH_NODE) {
        st = exec_batch(node, prep_res, 1, &exec_res, err);
    } else {
        st = exec_once_with_retries(node, prep_res, &exec_res, err);
    }
    if (st != FM_OK) {
        fm_value_destroy(prep_res);
        fm_value_destroy(exec_res);
        return st;
    }
    st = node->ops.post(node, node->user, shared, prep_res, exec_res, action, action_cap, err);
    fm_value_destroy(prep_res);
    fm_value_destroy(exec_res);
    return st;
}

fm_status fm_node_run(fm_node *node, fm_store *shared, char *last_action, size_t last_action_cap, fm_error *err)
{
    int prev_retry;
    fm_status st;
    if (node == NULL || shared == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "node run requires node and shared store");
        return FM_ERR_INVALID_ARG;
    }
    if (fm_node_is_flow(node)) {
        return fm_flow_run(node, shared, last_action, last_action_cap, err);
    }
    prev_retry = fm_tls_retry();
    if (fm_tls_run() == NULL) {
        fm_tls_set_retry(0);
    }
    st = fm_node_run_internal(node, shared, last_action, last_action_cap, err);
    if (fm_tls_run() == NULL) {
        fm_tls_set_retry(prev_retry);
    }
    return st;
}
