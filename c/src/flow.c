#include "internal.h"

static fm_status as_param_batches(const fm_value *prep_res, fm_value **out, fm_error *err)
{
    fm_value *items = NULL;
    fm_value *batches;
    size_t i;
    if (prep_res == NULL || fm_value_kind_of(prep_res) == FM_NULL) {
        *out = fm_value_list();
        if (*out == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating empty batch flow");
            return FM_ERR_NO_MEMORY;
        }
        return FM_OK;
    }
    if (fm_value_kind_of(prep_res) == FM_LIST) {
        items = fm_value_clone(prep_res);
        if (items == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory cloning batch params");
            return FM_ERR_NO_MEMORY;
        }
    } else {
        fm_value *clone;
        items = fm_value_list();
        clone = fm_value_clone(prep_res);
        if (items == NULL || clone == NULL || fm_value_list_append(items, clone, err) != FM_OK) {
            fm_value_destroy(items);
            fm_value_destroy(clone);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory wrapping batch params");
            return FM_ERR_NO_MEMORY;
        }
    }
    batches = fm_value_list();
    if (batches == NULL) {
        fm_value_destroy(items);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating batch params");
        return FM_ERR_NO_MEMORY;
    }
    for (i = 0; i < fm_value_list_len(items); i++) {
        const fm_value *item = fm_value_list_get(items, i);
        fm_value *map;
        if (item == NULL || fm_value_kind_of(item) == FM_NULL) {
            map = fm_value_map();
        } else if (fm_value_kind_of(item) == FM_MAP) {
            map = fm_value_clone(item);
        } else {
            fm_value_destroy(items);
            fm_value_destroy(batches);
            fm_error_set(err, FM_ERR_CONFIG, "BatchFlow prep must return a list of param maps");
            return FM_ERR_CONFIG;
        }
        if (map == NULL || fm_value_list_append(batches, map, err) != FM_OK) {
            fm_value_destroy(map);
            fm_value_destroy(items);
            fm_value_destroy(batches);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating batch params");
            return FM_ERR_NO_MEMORY;
        }
    }
    fm_value_destroy(items);
    *out = batches;
    return FM_OK;
}

static fm_status merge_params(const fm_store *base, const fm_value *batch, fm_store **out, fm_error *err)
{
    fm_store *merged;
    fm_status st;
    if (base != NULL) {
        st = fm_store_clone(base, &merged, err);
        if (st != FM_OK) {
            return st;
        }
    } else {
        merged = fm_store_create(err);
        if (merged == NULL) {
            return FM_ERR_NO_MEMORY;
        }
    }
    if (batch != NULL && fm_value_kind_of(batch) == FM_MAP) {
        st = fm_store_copy_from_value(merged, batch, err);
        if (st != FM_OK) {
            fm_store_destroy(merged);
            return st;
        }
    }
    *out = merged;
    return FM_OK;
}

fm_status fm_flow_orchestrate(
    fm_node *flow,
    fm_store *shared,
    const fm_store *params,
    char *action,
    size_t action_cap,
    fm_error *err
)
{
    fm_node *curr;
    const fm_store *merged;
    fm_run *run;
    fm_status st;
    char last[FM_ACTION_MAX];
    if (flow == NULL || shared == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "orchestrate requires flow and shared store");
        return FM_ERR_INVALID_ARG;
    }
    if (flow->start_node == NULL) {
        fm_error_set(err, FM_ERR_CONFIG, "Flow has no start node");
        return FM_ERR_CONFIG;
    }
    run = fm_tls_run();
    if (run == NULL) {
        fm_error_set(err, FM_ERR_INTERNAL, "No Flowmatic run is active; params and curRetry are only valid during run()");
        return FM_ERR_INTERNAL;
    }
    merged = params != NULL ? params : fm_node_params(flow);
    curr = flow->start_node;
    last[0] = '\0';
    while (curr != NULL) {
        st = fm_run_record_step(run, err);
        if (st != FM_OK) {
            return st;
        }
        st = fm_node_set_params(curr, merged, err);
        if (st != FM_OK) {
            return st;
        }
        last[0] = '\0';
        st = fm_node_run_internal(curr, shared, last, sizeof(last), err);
        if (st != FM_OK) {
            return st;
        }
        curr = fm_node_successor(curr, last);
    }
    if (action != NULL && action_cap > 0) {
        strncpy(action, last, action_cap - 1);
        action[action_cap - 1] = '\0';
    }
    fm_error_clear(err);
    return FM_OK;
}

typedef struct batch_flow_ctx {
    fm_node *flow;
    fm_store *shared;
    fm_value *batches;
    const fm_store *base_params;
} batch_flow_ctx;

static fm_status batch_flow_item(int index, void *raw, fm_error *err)
{
    batch_flow_ctx *ctx = (batch_flow_ctx *)raw;
    const fm_value *batch = fm_value_list_get(ctx->batches, (size_t)index);
    fm_store *merged = NULL;
    fm_status st;
    char last[FM_ACTION_MAX];
    st = merge_params(ctx->base_params, batch, &merged, err);
    if (st != FM_OK) {
        return st;
    }
    last[0] = '\0';
#ifdef FLOWMATIC_WITH_THREADS
    if (ctx->flow->kind == FM_KIND_PARALLEL_BATCH_FLOW) {
        st = fm_tls_params_begin(err);
        if (st != FM_OK) {
            fm_store_destroy(merged);
            return st;
        }
        st = fm_flow_orchestrate(ctx->flow, ctx->shared, merged, last, sizeof(last), err);
        fm_tls_params_end();
        fm_store_destroy(merged);
        return st;
    }
#endif
    st = fm_flow_orchestrate(ctx->flow, ctx->shared, merged, last, sizeof(last), err);
    fm_store_destroy(merged);
    return st;
}

static fm_status flow_run_body(fm_node *flow, fm_store *shared, char *action, size_t action_cap, fm_error *err)
{
    fm_value *prep_res = NULL;
    fm_status st;
    char orch[FM_ACTION_MAX];
    st = flow->ops.prep(flow, flow->user, shared, &prep_res, err);
    if (st != FM_OK) {
        fm_value_destroy(prep_res);
        return st;
    }
    orch[0] = '\0';
    if (flow->kind == FM_KIND_FLOW) {
        st = fm_flow_orchestrate(flow, shared, NULL, orch, sizeof(orch), err);
    } else {
        fm_value *batches = NULL;
        batch_flow_ctx ctx;
        int parallel = flow->kind == FM_KIND_PARALLEL_BATCH_FLOW;
        fm_run *run = fm_tls_run();
        int max_parallel = 1;
        st = as_param_batches(prep_res, &batches, err);
        if (st != FM_OK) {
            fm_value_destroy(prep_res);
            return st;
        }
        ctx.flow = flow;
        ctx.shared = shared;
        ctx.batches = batches;
        ctx.base_params = fm_node_params(flow);
        if (parallel && run != NULL) {
            max_parallel = run->limits.max_parallel;
        }
        st = fm_parallel_for((int)fm_value_list_len(batches), max_parallel, batch_flow_item, &ctx, err);
        fm_value_destroy(batches);
        orch[0] = '\0';
    }
    if (st != FM_OK) {
        fm_value_destroy(prep_res);
        return st;
    }
    if (action != NULL && action_cap > 0) {
        action[0] = '\0';
    }
    {
        fm_value *orch_value = orch[0] != '\0' ? fm_value_string(orch) : fm_value_null();
        st = flow->ops.post(flow, flow->user, shared, prep_res, orch_value, action, action_cap, err);
        fm_value_destroy(orch_value);
    }
    fm_value_destroy(prep_res);
    return st;
}

fm_status fm_flow_run_limits(
    fm_node *flow,
    fm_store *shared,
    const fm_limits *limits,
    char *last_action,
    size_t last_action_cap,
    fm_error *err
)
{
    fm_run *run = NULL;
    fm_run *prev_run;
    int prev_retry;
    int owned = 0;
    fm_status st;
    fm_limits use;
    if (flow == NULL || !fm_node_is_flow(flow) || shared == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "flow run requires a flow and shared store");
        return FM_ERR_INVALID_ARG;
    }
    prev_run = fm_tls_run();
    prev_retry = fm_tls_retry();
    if (prev_run != NULL) {
        return flow_run_body(flow, shared, last_action, last_action_cap, err);
    }
    use = limits != NULL ? *limits : flow->limits;
    st = fm_run_begin(&use, &run, err);
    if (st != FM_OK) {
        return st;
    }
    fm_tls_set_run(run);
    fm_tls_set_retry(0);
    owned = 1;
    st = fm_run_set_params(run, flow, flow->local_params, err);
    if (st == FM_OK) {
        st = flow_run_body(flow, shared, last_action, last_action_cap, err);
    }
    if (owned) {
        fm_tls_set_run(prev_run);
        fm_tls_set_retry(prev_retry);
        fm_run_end(run);
    }
    return st;
}

fm_status fm_flow_run(fm_node *flow, fm_store *shared, char *last_action, size_t last_action_cap, fm_error *err)
{
    return fm_flow_run_limits(flow, shared, NULL, last_action, last_action_cap, err);
}
