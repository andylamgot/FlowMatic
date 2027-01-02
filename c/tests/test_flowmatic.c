#define _POSIX_C_SOURCE 200809L

#include "flowmatic/flowmatic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef FLOWMATIC_WITH_THREADS
#include <pthread.h>
#endif

#ifndef FLOWMATIC_C_DIR
#define FLOWMATIC_C_DIR "."
#endif

static int g_fails;
static int g_tests;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "  check failed %s:%d: %s\n", __FILE__, __LINE__, #cond);                                   \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)

static int run_test(const char *name, int (*fn)(void))
{
    int rc;
    g_tests += 1;
    rc = fn();
    if (rc == 0) {
        printf("ok %d - %s\n", g_tests, name);
    } else {
        printf("not ok %d - %s\n", g_tests, name);
        g_fails += 1;
    }
    return rc;
}

static void sleep_ms(int ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static fm_status set_int(fm_store *shared, const char *key, int64_t value, fm_error *err)
{
    fm_value *v = fm_value_int(value);
    fm_status st;
    if (v == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    st = fm_store_set(shared, key, v, err);
    if (st != FM_OK) {
        fm_value_destroy(v);
    }
    return st;
}

static fm_status set_str(fm_store *shared, const char *key, const char *value, fm_error *err)
{
    fm_value *v = fm_value_string(value);
    fm_status st;
    if (v == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    st = fm_store_set(shared, key, v, err);
    if (st != FM_OK) {
        fm_value_destroy(v);
    }
    return st;
}

static int64_t get_int(const fm_store *shared, const char *key)
{
    int64_t v = 0;
    fm_value_as_int(fm_store_get(shared, key), &v);
    return v;
}

static char *read_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    long n;
    char *buf;
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    n = ftell(fp);
    if (n < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    buf = (char *)malloc((size_t)n + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    if (fread(buf, 1, (size_t)n, fp) != (size_t)n) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[n] = '\0';
    fclose(fp);
    return buf;
}

typedef struct num_state {
    int number;
} num_state;

static fm_status number_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    num_state *st = (num_state *)user;
    (void)node;
    *prep_out = NULL;
    return set_int(shared, "current", st->number, err);
}

static fm_status add_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    num_state *st = (num_state *)user;
    (void)node;
    *prep_out = NULL;
    return set_int(shared, "current", get_int(shared, "current") + st->number, err);
}

static fm_status check_post(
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
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_res;
    (void)err;
    snprintf(action, action_cap, "%s", get_int(shared, "current") >= 0 ? "positive" : "negative");
    return FM_OK;
}

static int test_sequence_and_branching(void)
{
    fm_error err;
    num_state start_s = {5};
    num_state add_pos = {10};
    num_state add_neg = {-20};
    fm_node_ops start_ops = {number_prep, NULL, NULL, NULL};
    fm_node_ops add_ops = {add_prep, NULL, NULL, NULL};
    fm_node_ops check_ops = {NULL, NULL, check_post, NULL};
    fm_node *start = fm_node_create(&start_ops, &start_s, 1, 0, &err);
    fm_node *check = fm_node_create(&check_ops, NULL, 1, 0, &err);
    fm_node *pos = fm_node_create(&add_ops, &add_pos, 1, 0, &err);
    fm_node *neg = fm_node_create(&add_ops, &add_neg, 1, 0, &err);
    fm_node *flow = fm_flow_create(start, NULL, &err);
    fm_store *shared = fm_store_create(&err);
    CHECK(start && check && pos && neg && flow && shared);
    fm_node_next(start, check, "default", &err);
    fm_node_next(check, pos, "positive", &err);
    fm_node_next(check, neg, "negative", &err);
    CHECK(fm_flow_run(flow, shared, NULL, 0, &err) == FM_OK);
    CHECK(get_int(shared, "current") == 15);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(start);
    fm_node_destroy(check);
    fm_node_destroy(pos);
    fm_node_destroy(neg);
    return 0;
}

static fm_status signal_post(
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
    (void)node;
    (void)shared;
    (void)prep_res;
    (void)exec_res;
    (void)err;
    snprintf(action, action_cap, "%s", (const char *)user);
    return FM_OK;
}

static fm_status path_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    (void)node;
    *prep_out = NULL;
    return set_str(shared, "path", (const char *)user, err);
}

static int test_nested_flow(void)
{
    fm_error err;
    num_state inner_n = {100};
    fm_node_ops inner_start_ops = {number_prep, NULL, NULL, NULL};
    fm_node_ops signal_ops = {NULL, NULL, signal_post, NULL};
    fm_node_ops path_ops = {path_prep, NULL, NULL, NULL};
    fm_node *inner_start = fm_node_create(&inner_start_ops, &inner_n, 1, 0, &err);
    fm_node *inner_end = fm_node_create(&signal_ops, "inner_done", 1, 0, &err);
    fm_node *inner = fm_flow_create(inner_start, NULL, &err);
    fm_node *path_b = fm_node_create(&path_ops, "B", 1, 0, &err);
    fm_node *outer = fm_flow_create(inner, NULL, &err);
    fm_store *shared = fm_store_create(&err);
    CHECK(inner_start && inner_end && inner && path_b && outer && shared);
    fm_node_next(inner_start, inner_end, "default", &err);
    fm_node_next(inner, path_b, "inner_done", &err);
    CHECK(fm_flow_run(outer, shared, NULL, 0, &err) == FM_OK);
    CHECK(strcmp(fm_value_as_string(fm_store_get(shared, "path")), "B") == 0);
    fm_store_destroy(shared);
    fm_node_destroy(outer);
    fm_node_destroy(inner);
    fm_node_destroy(inner_start);
    fm_node_destroy(inner_end);
    fm_node_destroy(path_b);
    return 0;
}

typedef struct retry_state {
    int attempts;
    int fail;
    int seen[8];
} retry_state;

static fm_status retry_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    retry_state *st = (retry_state *)user;
    (void)node;
    (void)prep_res;
    if (st->attempts < 8) {
        st->seen[st->attempts] = fm_cur_retry();
    }
    st->attempts += 1;
    if (st->fail) {
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "Intentional failure");
        }
        *exec_out = NULL;
        return FM_ERR_EXEC;
    }
    *exec_out = fm_value_string("success");
    return FM_OK;
}

static fm_status retry_fallback(
    fm_node *node,
    void *user,
    const fm_value *prep_res,
    const fm_error *exec_err,
    fm_value **exec_out,
    fm_error *err
)
{
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_err;
    (void)err;
    *exec_out = fm_value_string("fallback");
    return FM_OK;
}

static fm_status retry_post(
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
    fm_value *copy;
    (void)node;
    (void)user;
    (void)prep_res;
    (void)action;
    (void)action_cap;
    copy = fm_value_clone(exec_res);
    if (copy == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    if (fm_store_set(shared, "result", copy, err) != FM_OK) {
        fm_value_destroy(copy);
        return err->code;
    }
    return FM_OK;
}

static int test_retries_then_fallback(void)
{
    fm_error err;
    retry_state st;
    fm_node_ops ops = {NULL, retry_exec, retry_post, retry_fallback};
    fm_node *node;
    fm_store *shared;
    memset(&st, 0, sizeof(st));
    st.fail = 1;
    node = fm_node_create(&ops, &st, 3, 0, &err);
    shared = fm_store_create(&err);
    CHECK(node && shared);
    CHECK(fm_node_run(node, shared, NULL, 0, &err) == FM_OK);
    CHECK(st.attempts == 3);
    CHECK(st.seen[0] == 0 && st.seen[1] == 1 && st.seen[2] == 2);
    CHECK(strcmp(fm_value_as_string(fm_store_get(shared, "result")), "fallback") == 0);
    fm_store_destroy(shared);
    fm_node_destroy(node);
    return 0;
}

static int test_retry_wait(void)
{
    fm_error err;
    retry_state st;
    fm_node_ops ops = {NULL, retry_exec, retry_post, retry_fallback};
    fm_node *node;
    fm_store *shared;
    struct timespec t0;
    struct timespec t1;
    long elapsed_ms;
    memset(&st, 0, sizeof(st));
    st.fail = 1;
    node = fm_node_create(&ops, &st, 3, 20, &err);
    shared = fm_store_create(&err);
    CHECK(node && shared);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CHECK(fm_node_run(node, shared, NULL, 0, &err) == FM_OK);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    elapsed_ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
    CHECK(st.attempts == 3);
    CHECK(elapsed_ms >= 35);
    fm_store_destroy(shared);
    fm_node_destroy(node);
    return 0;
}

static int test_max_retries_rejected(void)
{
    fm_error err;
    fm_node *node = fm_node_create(NULL, NULL, 0, 0, &err);
    CHECK(node == NULL);
    CHECK(err.code == FM_ERR_CONFIG);
    CHECK(strstr(err.message, "maxRetries") != NULL);
    return 0;
}

static int test_missing_start(void)
{
    fm_error err;
    fm_node *flow = fm_flow_create(NULL, NULL, &err);
    fm_store *shared = fm_store_create(&err);
    CHECK(flow && shared);
    CHECK(fm_flow_run(flow, shared, NULL, 0, &err) == FM_ERR_CONFIG);
    CHECK(strstr(err.message, "no start node") != NULL);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    return 0;
}

static fm_status echo_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    (void)node;
    (void)user;
    (void)err;
    *exec_out = prep_res == NULL ? fm_value_null() : fm_value_clone(prep_res);
    return *exec_out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
}

static fm_status save_results_post(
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
    fm_value *copy;
    (void)node;
    (void)user;
    (void)prep_res;
    (void)action;
    (void)action_cap;
    copy = fm_value_clone(exec_res);
    if (copy == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    if (fm_store_set(shared, "results", copy, err) != FM_OK) {
        fm_value_destroy(copy);
        return err->code;
    }
    return FM_OK;
}

static int test_batch_null_prep_empty(void)
{
    fm_error err;
    fm_node_ops ops = {NULL, echo_exec, save_results_post, NULL};
    fm_node *node = fm_batch_node_create(&ops, NULL, 1, 0, &err);
    fm_node *pnode = fm_parallel_batch_node_create(&ops, NULL, 1, 0, &err);
    fm_store *shared = fm_store_create(&err);
    fm_store *pshared = fm_store_create(&err);
    CHECK(node && pnode && shared && pshared);
    CHECK(fm_node_run(node, shared, NULL, 0, &err) == FM_OK);
    CHECK(fm_value_list_len(fm_store_get(shared, "results")) == 0);
    CHECK(fm_node_run(pnode, pshared, NULL, 0, &err) == FM_OK);
    CHECK(fm_value_list_len(fm_store_get(pshared, "results")) == 0);
    fm_store_destroy(shared);
    fm_store_destroy(pshared);
    fm_node_destroy(node);
    fm_node_destroy(pnode);
    return 0;
}

static fm_status list_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    fm_value *list = fm_value_list();
    (void)node;
    (void)user;
    (void)shared;
    fm_value_list_append(list, fm_value_int(1), err);
    fm_value_list_append(list, fm_value_int(2), err);
    fm_value_list_append(list, fm_value_int(3), err);
    *prep_out = list;
    return FM_OK;
}

static fm_status double_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    int64_t n = 0;
    (void)node;
    (void)user;
    (void)err;
    fm_value_as_int(prep_res, &n);
    *exec_out = fm_value_int(n * 2);
    return *exec_out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
}

static int test_batch_and_parallel_batch_nodes(void)
{
    fm_error err;
    fm_node_ops ops = {list_prep, double_exec, save_results_post, NULL};
    fm_node *seq = fm_batch_node_create(&ops, NULL, 1, 0, &err);
    fm_node *par = fm_parallel_batch_node_create(&ops, NULL, 1, 0, &err);
    fm_store *s1 = fm_store_create(&err);
    fm_store *s2 = fm_store_create(&err);
    const fm_value *r1;
    const fm_value *r2;
    int64_t v = 0;
    CHECK(seq && par && s1 && s2);
    CHECK(fm_node_run(seq, s1, NULL, 0, &err) == FM_OK);
    CHECK(fm_node_run(par, s2, NULL, 0, &err) == FM_OK);
    r1 = fm_store_get(s1, "results");
    r2 = fm_store_get(s2, "results");
    CHECK(fm_value_list_len(r1) == 3 && fm_value_list_len(r2) == 3);
    fm_value_as_int(fm_value_list_get(r1, 2), &v);
    CHECK(v == 6);
    fm_value_as_int(fm_value_list_get(r2, 1), &v);
    CHECK(v == 4);
    fm_store_destroy(s1);
    fm_store_destroy(s2);
    fm_node_destroy(seq);
    fm_node_destroy(par);
    return 0;
}

static int test_set_params_copies(void)
{
    fm_error err;
    fm_node *node = fm_node_create(NULL, NULL, 1, 0, &err);
    fm_store *params = fm_store_create(&err);
    CHECK(node && params);
    set_str(params, "k", "v", &err);
    CHECK(fm_node_set_params(node, params, &err) == FM_OK);
    set_str(params, "k", "mutated", &err);
    CHECK(strcmp(fm_value_as_string(fm_store_get(fm_node_params(node), "k")), "v") == 0);
    fm_store_destroy(params);
    fm_node_destroy(node);
    return 0;
}

static fm_status mutate_params_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    (void)user;
    (void)shared;
    *prep_out = NULL;
    return set_str((fm_store *)fm_node_params(node), "seen", "mutator", err);
}

static fm_status capture_params_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    fm_value *copy = NULL;
    (void)user;
    *prep_out = NULL;
    if (fm_store_to_value(fm_node_params(node), &copy, err) != FM_OK) {
        return err->code;
    }
    return fm_store_set(shared, "later", copy, err);
}

static int test_params_isolation_across_runs(void)
{
    fm_error err;
    fm_node_ops mut_ops = {mutate_params_prep, NULL, NULL, NULL};
    fm_node_ops cap_ops = {capture_params_prep, NULL, NULL, NULL};
    fm_node *mut = fm_node_create(&mut_ops, NULL, 1, 0, &err);
    fm_node *reader = fm_node_create(&cap_ops, NULL, 1, 0, &err);
    fm_node *flow = fm_flow_create(mut, NULL, &err);
    fm_store *params = fm_store_create(&err);
    fm_store *shared = fm_store_create(&err);
    const fm_value *later;
    CHECK(mut && reader && flow && params && shared);
    fm_node_next(mut, reader, "default", &err);
    set_int(params, "id", 1, &err);
    fm_node_set_params(flow, params, &err);
    CHECK(fm_flow_run(flow, shared, NULL, 0, &err) == FM_OK);
    later = fm_store_get(shared, "later");
    CHECK(fm_value_map_get(later, "id") != NULL);
    CHECK(fm_value_map_get(later, "seen") == NULL);
    CHECK(fm_store_len(fm_node_params(reader)) == 0);
    fm_store_destroy(params);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(mut);
    fm_node_destroy(reader);
    return 0;
}

static fm_status nope_post(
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
    (void)node;
    (void)user;
    (void)shared;
    (void)prep_res;
    (void)exec_res;
    (void)err;
    snprintf(action, action_cap, "nope");
    return FM_OK;
}

static fm_status mark_after_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    fm_value *flag = fm_value_bool(1);
    (void)node;
    (void)user;
    *prep_out = NULL;
    if (flag == NULL || fm_store_set(shared, "after", flag, err) != FM_OK) {
        fm_value_destroy(flag);
        return FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static int test_unknown_action_does_not_follow_default(void)
{
    fm_error err;
    fm_node_ops start_ops = {NULL, NULL, nope_post, NULL};
    fm_node_ops after_ops = {mark_after_prep, NULL, NULL, NULL};
    fm_node *start = fm_node_create(&start_ops, NULL, 1, 0, &err);
    fm_node *after = fm_node_create(&after_ops, NULL, 1, 0, &err);
    fm_node *flow = fm_flow_create(start, NULL, &err);
    fm_store *shared = fm_store_create(&err);
    char last[32];
    CHECK(start && after && flow && shared);
    fm_node_next(start, after, "default", &err);
    CHECK(fm_flow_run(flow, shared, last, sizeof(last), &err) == FM_OK);
    CHECK(strcmp(last, "nope") == 0);
    CHECK(!fm_store_has(shared, "after"));
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(start);
    fm_node_destroy(after);
    return 0;
}

static fm_status mark_ran_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    (void)node;
    (void)user;
    *prep_out = NULL;
    return set_int(shared, "ran", 1, err);
}

static int test_node_run_does_not_follow_successors(void)
{
    fm_error err;
    fm_node_ops a_ops = {mark_ran_prep, NULL, NULL, NULL};
    fm_node_ops b_ops = {mark_after_prep, NULL, NULL, NULL};
    fm_node *a = fm_node_create(&a_ops, NULL, 1, 0, &err);
    fm_node *b = fm_node_create(&b_ops, NULL, 1, 0, &err);
    fm_store *shared = fm_store_create(&err);
    CHECK(a && b && shared);
    fm_node_next(a, b, "default", &err);
    CHECK(fm_node_run(a, shared, NULL, 0, &err) == FM_OK);
    CHECK(get_int(shared, "ran") == 1);
    CHECK(!fm_store_has(shared, "after"));
    fm_store_destroy(shared);
    fm_node_destroy(a);
    fm_node_destroy(b);
    return 0;
}

static fm_node *echo_factory(void *user, const fm_value *spec, fm_error *err)
{
    (void)user;
    (void)spec;
    return fm_node_create(NULL, NULL, 1, 0, err);
}

static fm_status cloud_post(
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
    int fail = 0;
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_res;
    fm_value_as_bool(fm_store_get(shared, "force_fail"), &fail);
    if (fail) {
        snprintf(action, action_cap, "FAIL");
        return FM_OK;
    }
    set_str(shared, "provider", "cloud", err);
    snprintf(action, action_cap, "SUCCESS");
    return FM_OK;
}

static fm_status local_post(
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
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_res;
    set_str(shared, "provider", "local", err);
    snprintf(action, action_cap, "SUCCESS");
    return FM_OK;
}

static fm_node *cloud_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops = {NULL, NULL, cloud_post, NULL};
    (void)user;
    (void)spec;
    return fm_node_create(&ops, NULL, 1, 0, err);
}

static fm_node *local_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops = {NULL, NULL, local_post, NULL};
    (void)user;
    (void)spec;
    return fm_node_create(&ops, NULL, 1, 0, err);
}

static fm_registry *make_llm_registry(fm_error *err)
{
    fm_registry *registry = fm_registry_create(err);
    fm_registry_register(registry, "Echo", echo_factory, NULL, err);
    fm_registry_register(registry, "CloudLLM", cloud_factory, NULL, err);
    fm_registry_register(registry, "LocalLLM", local_factory, NULL, err);
    return registry;
}

static int test_json_compiler_null_target_ends(void)
{
    fm_error err;
    fm_registry *registry = make_llm_registry(&err);
    char path[512];
    char *json;
    fm_compiled *compiled;
    fm_store *shared;
    char last[32];
    snprintf(path, sizeof(path), "%s/examples/llm_workflow.json", FLOWMATIC_C_DIR);
    json = read_file(path);
    CHECK(json != NULL);
    compiled = fm_compile(registry, json, NULL, &err);
    shared = fm_store_create(&err);
    CHECK(compiled && shared);
    fm_store_set(shared, "force_fail", fm_value_bool(1), &err);
    CHECK(fm_flow_run(fm_compiled_flow(compiled), shared, last, sizeof(last), &err) == FM_OK);
    CHECK(strcmp(last, "SUCCESS") == 0);
    CHECK(strcmp(fm_value_as_string(fm_store_get(shared, "provider")), "local") == 0);
    CHECK(fm_action_code("SUCCESS") == FM_ACTION_SUCCESS);
    CHECK(fm_action_code("FAIL") == FM_ACTION_FAIL);
    CHECK(fm_action_code("APPROVED") == FM_ACTION_APPROVED);
    CHECK(fm_action_code("REJECTED") == FM_ACTION_REJECTED);
    CHECK(fm_action_code("RETRY") == FM_ACTION_RETRY);
    CHECK(FM_EDGE_END == 0);
    free(json);
    fm_store_destroy(shared);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    return 0;
}

static int test_compiler_errors(void)
{
    fm_error err;
    fm_registry *registry = make_llm_registry(&err);
    CHECK(fm_compile(registry, "{\"nodes\":[{\"id\":\"a\",\"type\":\"Echo\"}],\"edges\":[]}", NULL, &err) == NULL);
    CHECK(strstr(err.message, "start_node_id") != NULL);
    CHECK(fm_compile(registry, "{\"start_node_id\":\"missing\",\"nodes\":[{\"id\":\"a\",\"type\":\"Echo\"}],\"edges\":[]}", NULL, &err) == NULL);
    CHECK(strstr(err.message, "does not match any node") != NULL);
    CHECK(fm_compile(
              registry,
              "{\"start_node_id\":\"a\",\"nodes\":[{\"id\":\"a\",\"type\":\"Echo\"}],\"edges\":[{\"source\":\"a\",\"action\":\"SUCCESS\",\"target\":\"ghost\"}]}",
              NULL,
              &err
          ) == NULL);
    CHECK(strstr(err.message, "Dangling edge") != NULL);
    CHECK(fm_compile(registry, "{\"start_node_id\":\"a\",\"nodes\":[{\"id\":\"a\",\"type\":\"Nope\"}],\"edges\":[]}", NULL, &err) == NULL);
    CHECK(strstr(err.message, "Unknown node type") != NULL);
    CHECK(fm_compile(registry, "{", NULL, &err) == NULL);
    CHECK(err.code == FM_ERR_COMPILE);
    fm_registry_destroy(registry);
    return 0;
}

static fm_status again_post(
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
    (void)node;
    (void)user;
    (void)shared;
    (void)prep_res;
    (void)exec_res;
    (void)err;
    snprintf(action, action_cap, "again");
    return FM_OK;
}

static int test_max_steps(void)
{
    fm_error err;
    fm_limits limits = fm_limits_default();
    fm_node_ops ops = {NULL, NULL, again_post, NULL};
    fm_node *loop = fm_node_create(&ops, NULL, 1, 0, &err);
    fm_node *flow;
    fm_store *shared = fm_store_create(&err);
    limits.timeout_ms = 5000;
    limits.max_steps = 8;
    flow = fm_flow_create(loop, &limits, &err);
    CHECK(loop && flow && shared);
    fm_node_next(loop, loop, "again", &err);
    CHECK(fm_flow_run(flow, shared, NULL, 0, &err) == FM_ERR_MAX_STEPS);
    CHECK(strstr(err.message, "maxSteps=8") != NULL);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(loop);
    return 0;
}

static fm_status slow_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    (void)node;
    (void)user;
    (void)prep_res;
    (void)err;
    sleep_ms(30);
    *exec_out = fm_value_string("ok");
    return FM_OK;
}

static int test_timeout(void)
{
    fm_error err;
    fm_limits limits = fm_limits_default();
    fm_node_ops ops = {NULL, slow_exec, again_post, NULL};
    fm_node *slow = fm_node_create(&ops, NULL, 1, 0, &err);
    fm_node *flow;
    fm_store *shared = fm_store_create(&err);
    limits.timeout_ms = 50;
    limits.max_steps = 100;
    flow = fm_flow_create(slow, &limits, &err);
    CHECK(slow && flow && shared);
    fm_node_next(slow, slow, "again", &err);
    CHECK(fm_flow_run(flow, shared, NULL, 0, &err) == FM_ERR_TIMEOUT);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(slow);
    return 0;
}

static fm_status batch_flow_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    fm_value *list = fm_value_list();
    fm_value *a = fm_value_map();
    fm_value *b = fm_value_map();
    (void)node;
    (void)user;
    (void)shared;
    fm_value_map_set(a, "key", fm_value_string("a"), err);
    fm_value_map_set(a, "n", fm_value_int(1), err);
    fm_value_map_set(b, "key", fm_value_string("b"), err);
    fm_value_map_set(b, "n", fm_value_int(2), err);
    fm_value_list_append(list, a, err);
    fm_value_list_append(list, b, err);
    *prep_out = list;
    return FM_OK;
}

static fm_status process_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    const char *key = fm_value_as_string(fm_store_get(fm_node_params(node), "key"));
    int64_t n = 0;
    char slot[32];
    (void)user;
    *prep_out = NULL;
    fm_value_as_int(fm_store_get(fm_node_params(node), "n"), &n);
    snprintf(slot, sizeof(slot), "r_%s", key != NULL ? key : "");
    return set_int(shared, slot, n * 2, err);
}

static int test_batch_flow(void)
{
    fm_error err;
    fm_node_ops process_ops = {process_prep, NULL, NULL, NULL};
    fm_node_ops batch_ops = {batch_flow_prep, NULL, NULL, NULL};
    fm_node *process = fm_node_create(&process_ops, NULL, 1, 0, &err);
    fm_node *batch = fm_batch_flow_create(process, NULL, &err);
    fm_node *parallel = fm_parallel_batch_flow_create(process, NULL, &err);
    fm_store *shared = fm_store_create(&err);
    fm_store *pshared = fm_store_create(&err);
    CHECK(process && batch && parallel && shared && pshared);
    CHECK(fm_node_set_ops(batch, &batch_ops, NULL, &err) == FM_OK);
    CHECK(fm_node_set_ops(parallel, &batch_ops, NULL, &err) == FM_OK);
    CHECK(fm_flow_run(batch, shared, NULL, 0, &err) == FM_OK);
    CHECK(get_int(shared, "r_a") == 2);
    CHECK(get_int(shared, "r_b") == 4);
    CHECK(fm_flow_run(parallel, pshared, NULL, 0, &err) == FM_OK);
    CHECK(get_int(pshared, "r_a") == 2);
    CHECK(get_int(pshared, "r_b") == 4);
    fm_store_destroy(shared);
    fm_store_destroy(pshared);
    fm_node_destroy(batch);
    fm_node_destroy(parallel);
    fm_node_destroy(process);
    return 0;
}

typedef struct iso_state {
    int attempts[2];
    int seen[2][3];
} iso_state;

static fm_status iso_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    fm_value *list = fm_value_list();
    (void)node;
    (void)user;
    (void)shared;
    fm_value_list_append(list, fm_value_int(0), err);
    fm_value_list_append(list, fm_value_int(1), err);
    *prep_out = list;
    return FM_OK;
}

static fm_status iso_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    iso_state *st = (iso_state *)user;
    int64_t idx = 0;
    int retry = fm_cur_retry();
    (void)node;
    fm_value_as_int(prep_res, &idx);
    if (idx >= 0 && idx < 2 && st->attempts[idx] < 3) {
        st->seen[idx][st->attempts[idx]] = retry;
    }
    st->attempts[idx] += 1;
    if (idx == 1) {
        sleep_ms(5);
        *exec_out = fm_value_int(1);
        return FM_OK;
    }
    if (err != NULL) {
        err->code = FM_ERR_EXEC;
        snprintf(err->message, FM_ERRMSG_MAX, "bad");
    }
    *exec_out = NULL;
    return FM_ERR_EXEC;
}

static int test_parallel_retries_are_isolated(void)
{
    fm_error err;
    iso_state st;
    fm_node_ops ops = {iso_prep, iso_exec, NULL, NULL};
    fm_node *node;
    fm_store *shared = fm_store_create(&err);
    memset(&st, 0, sizeof(st));
    node = fm_parallel_batch_node_create(&ops, &st, 3, 0, &err);
    CHECK(node && shared);
    CHECK(fm_node_run(node, shared, NULL, 0, &err) == FM_ERR_EXEC);
    CHECK(st.attempts[0] == 3);
    CHECK(st.seen[0][0] == 0 && st.seen[0][1] == 1 && st.seen[0][2] == 2);
    fm_store_destroy(shared);
    fm_node_destroy(node);
    return 0;
}

static fm_status echo_value_post(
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
    fm_value *copy;
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_res;
    snprintf(action, action_cap, "SUCCESS");
    copy = fm_value_clone(fm_store_get(shared, "value"));
    if (copy == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    if (fm_store_set(shared, "echo", copy, err) != FM_OK) {
        fm_value_destroy(copy);
        return err->code;
    }
    return FM_OK;
}

static fm_node *echo_value_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops = {NULL, NULL, echo_value_post, NULL};
    (void)user;
    (void)spec;
    return fm_node_create(&ops, NULL, 1, 0, err);
}

#ifdef FLOWMATIC_WITH_THREADS
typedef struct tenant_arg {
    fm_node *flow;
    int index;
    int64_t echo;
    int ok;
} tenant_arg;

static void *tenant_main(void *raw)
{
    tenant_arg *arg = (tenant_arg *)raw;
    fm_error err;
    fm_store *shared = fm_store_create(&err);
    set_int(shared, "value", arg->index, &err);
    arg->ok = fm_flow_run(arg->flow, shared, NULL, 0, &err) == FM_OK;
    arg->echo = get_int(shared, "echo");
    fm_store_destroy(shared);
    return NULL;
}
#endif

static int test_concurrent_tenants(void)
{
    fm_error err;
    fm_registry *registry = fm_registry_create(&err);
    fm_compiled *compiled;
    const char *json =
        "{\"start_node_id\":\"echo\",\"nodes\":[{\"id\":\"echo\",\"type\":\"EchoValue\"}],\"edges\":[{\"source\":\"echo\",\"action\":\"SUCCESS\",\"target\":null}]}";
    fm_registry_register(registry, "EchoValue", echo_value_factory, NULL, &err);
    compiled = fm_compile(registry, json, NULL, &err);
    CHECK(compiled != NULL);
#ifdef FLOWMATIC_WITH_THREADS
    {
        pthread_t threads[16];
        tenant_arg args[16];
        int i;
        for (i = 0; i < 16; i++) {
            args[i].flow = fm_compiled_flow(compiled);
            args[i].index = i + 1;
            args[i].ok = 0;
            args[i].echo = 0;
            CHECK(pthread_create(&threads[i], NULL, tenant_main, &args[i]) == 0);
        }
        for (i = 0; i < 16; i++) {
            pthread_join(threads[i], NULL);
            CHECK(args[i].ok);
            CHECK(args[i].echo == i + 1);
        }
    }
#else
    {
        int i;
        for (i = 1; i <= 16; i++) {
            fm_store *shared = fm_store_create(&err);
            set_int(shared, "value", i, &err);
            CHECK(fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err) == FM_OK);
            CHECK(get_int(shared, "echo") == i);
            fm_store_destroy(shared);
        }
    }
#endif
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    return 0;
}

static int test_json_roundtrip(void)
{
    fm_error err;
    fm_value *parsed = NULL;
    char *text = NULL;
    const char *src = "{\"n\":2,\"ok\":true,\"msg\":\"hi\",\"items\":[1,null]}";
    CHECK(fm_json_parse(src, strlen(src), NULL, &parsed, &err) == FM_OK);
    CHECK(fm_value_kind_of(parsed) == FM_MAP);
    CHECK(fm_json_stringify(parsed, &text, &err) == FM_OK);
    CHECK(strstr(text, "\"msg\":\"hi\"") != NULL);
    fm_value_destroy(parsed);
    fm_dealloc(text);
    return 0;
}

typedef struct count_alloc {
    int mallocs;
    int frees;
} count_alloc;

static void *count_malloc(void *ctx, size_t size)
{
    count_alloc *st = (count_alloc *)ctx;
    st->mallocs += 1;
    return malloc(size);
}

static void *count_realloc(void *ctx, void *ptr, size_t size)
{
    (void)ctx;
    return realloc(ptr, size);
}

static void count_free(void *ctx, void *ptr)
{
    count_alloc *st = (count_alloc *)ctx;
    if (ptr != NULL) {
        st->frees += 1;
    }
    free(ptr);
}

static int test_memory_allocator_and_limits(void)
{
    fm_error err;
    count_alloc st = {0, 0};
    fm_allocator alloc;
    fm_store *shared;
    fm_limits limits = fm_limits_default();
    fm_value *parsed = NULL;
    alloc.ctx = &st;
    alloc.malloc_fn = count_malloc;
    alloc.realloc_fn = count_realloc;
    alloc.free_fn = count_free;
    CHECK(fm_runtime_init(&alloc, &err) == FM_OK);
    shared = fm_store_create(&err);
    CHECK(shared != NULL);
    CHECK(set_int(shared, "n", 1, &err) == FM_OK);
    CHECK(st.mallocs > 0);
    fm_store_destroy(shared);
    CHECK(st.frees > 0);
    CHECK(fm_runtime_bytes_allocated() == 0);
    limits.max_json_bytes = 8;
    CHECK(fm_json_parse("{\"too\":\"long\"}", 14, &limits, &parsed, &err) == FM_ERR_LIMIT);
    fm_runtime_shutdown();
    CHECK(fm_runtime_init(NULL, &err) == FM_OK);
    return 0;
}

static int test_store_entry_limit(void)
{
    fm_error err;
    fm_limits limits = fm_limits_default();
    fm_node *flow;
    fm_store *shared;
    fm_node *node = fm_node_create(NULL, NULL, 1, 0, &err);
    limits.max_store_entries = 1;
    limits.max_steps = 4;
    flow = fm_flow_create(node, &limits, &err);
    shared = fm_store_create(&err);
    CHECK(node && flow && shared);
    CHECK(set_int((fm_store *)fm_node_params(node), "a", 1, &err) == FM_OK);
    CHECK(set_int((fm_store *)fm_node_params(node), "b", 2, &err) == FM_OK);
    CHECK(fm_flow_run(flow, shared, NULL, 0, &err) == FM_OK);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(node);
    return 0;
}

int main(void)
{
    printf("1..22\n");
    run_test("sequence and branching", test_sequence_and_branching);
    run_test("nested flow propagates action", test_nested_flow);
    run_test("retries then fallback", test_retries_then_fallback);
    run_test("retry wait", test_retry_wait);
    run_test("maxRetries below one rejected", test_max_retries_rejected);
    run_test("missing start node rejected", test_missing_start);
    run_test("batch null prep is empty", test_batch_null_prep_empty);
    run_test("batch and parallel batch nodes", test_batch_and_parallel_batch_nodes);
    run_test("setParams copies input", test_set_params_copies);
    run_test("params isolation across nodes and runs", test_params_isolation_across_runs);
    run_test("unknown action does not follow default", test_unknown_action_does_not_follow_default);
    run_test("node run does not follow successors", test_node_run_does_not_follow_successors);
    run_test("json compiler null target ends run", test_json_compiler_null_target_ends);
    run_test("compiler errors", test_compiler_errors);
    run_test("max steps stops cyclic flow", test_max_steps);
    run_test("timeout stops slow flow", test_timeout);
    run_test("batch flow and parallel batch flow", test_batch_flow);
    run_test("parallel retries isolated per item", test_parallel_retries_are_isolated);
    run_test("concurrent tenants isolated", test_concurrent_tenants);
    run_test("json parse and stringify", test_json_roundtrip);
    run_test("custom allocator and json size limit", test_memory_allocator_and_limits);
    run_test("flow run copies params without leaking", test_store_entry_limit);
    printf("%d tests, %d failed, threads=%d\n", g_tests, g_fails, fm_threads_enabled());
    return g_fails == 0 ? 0 : 1;
}
