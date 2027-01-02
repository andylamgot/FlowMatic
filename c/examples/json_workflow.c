#include "flowmatic/flowmatic.h"

#include <stdio.h>
#include <string.h>

static const char *SAMPLE =
    "{\"start_node_id\":\"primary_cloud_ai\",\"nodes\":["
    "{\"id\":\"primary_cloud_ai\",\"type\":\"CloudLLM\",\"model\":\"gpt-4o\"},"
    "{\"id\":\"local_backup_ai\",\"type\":\"LocalLLM\"}],"
    "\"edges\":["
    "{\"source\":\"primary_cloud_ai\",\"action\":\"SUCCESS\",\"target\":null},"
    "{\"source\":\"primary_cloud_ai\",\"action\":\"FAIL\",\"target\":\"local_backup_ai\"},"
    "{\"source\":\"local_backup_ai\",\"action\":\"SUCCESS\",\"target\":null}]}";

typedef struct llm_state {
    char model[64];
    int local;
    fm_http_fn http;
    void *http_user;
} llm_state;

static llm_state g_cloud;
static llm_state g_local;

static fm_status stub_http(
    void *user,
    const char *method,
    const char *url,
    const char *body,
    char *response,
    size_t response_cap,
    fm_error *err
)
{
    (void)user;
    (void)err;
    snprintf(response, response_cap, "%s %s body=%s", method, url, body != NULL ? body : "");
    return FM_OK;
}

static fm_status llm_prep(
    fm_node *node,
    void *user,
    fm_store *shared,
    fm_value **prep_out,
    fm_error *err
)
{
    (void)node;
    (void)user;
    return fm_store_to_value(shared, prep_out, err);
}

static fm_status llm_exec(
    fm_node *node,
    void *user,
    const fm_value *prep_res,
    fm_value **exec_out,
    fm_error *err
)
{
    llm_state *state = (llm_state *)user;
    const fm_value *force = fm_value_map_get(prep_res, "force_fail");
    const char *prompt = fm_value_as_string(fm_value_map_get(prep_res, "prompt"));
    char response[256];
    int fail = 0;
    char answer[256];
    (void)node;
    fm_value_as_bool(force, &fail);
    if (!state->local && fail) {
        *exec_out = fm_value_string("FAIL");
        return *exec_out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
    }
    if (state->http != NULL) {
        if (state->http(
                state->http_user,
                "POST",
                "https://example.invalid/v1/complete",
                prompt,
                response,
                sizeof(response),
                err
            ) != FM_OK) {
            return err != NULL ? err->code : FM_ERR_EXEC;
        }
    }
    if (state->local) {
        snprintf(answer, sizeof(answer), "local:%s", prompt != NULL ? prompt : "");
    } else {
        snprintf(answer, sizeof(answer), "cloud:%s:%s", state->model, prompt != NULL ? prompt : "");
    }
    *exec_out = fm_value_map();
    if (*exec_out == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    if (fm_value_map_set(*exec_out, "action", fm_value_string("SUCCESS"), err) != FM_OK ||
        fm_value_map_set(*exec_out, "answer", fm_value_string(answer), err) != FM_OK ||
        fm_value_map_set(*exec_out, "provider", fm_value_string(state->local ? "local" : "cloud"), err) != FM_OK) {
        fm_value_destroy(*exec_out);
        *exec_out = NULL;
        return err != NULL ? err->code : FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status llm_post(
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
    const char *kind;
    (void)node;
    (void)user;
    (void)prep_res;
    kind = fm_value_as_string(exec_res);
    if (kind != NULL) {
        snprintf(action, action_cap, "%s", kind);
        return FM_OK;
    }
    kind = fm_value_as_string(fm_value_map_get(exec_res, "action"));
    snprintf(action, action_cap, "%s", kind != NULL ? kind : "SUCCESS");
    if (fm_store_set(shared, "answer", fm_value_clone(fm_value_map_get(exec_res, "answer")), err) != FM_OK) {
        return err->code;
    }
    if (fm_store_set(shared, "provider", fm_value_clone(fm_value_map_get(exec_res, "provider")), err) != FM_OK) {
        return err->code;
    }
    return FM_OK;
}

static fm_node *make_llm(llm_state *state, fm_error *err)
{
    fm_node_ops ops;
    ops.prep = llm_prep;
    ops.exec = llm_exec;
    ops.post = llm_post;
    ops.fallback = NULL;
    return fm_node_create(&ops, state, 1, 0, err);
}

static fm_node *cloud_factory(void *user, const fm_value *spec, fm_error *err)
{
    const char *model = fm_value_as_string(fm_value_map_get(spec, "model"));
    (void)user;
    memset(&g_cloud, 0, sizeof(g_cloud));
    snprintf(g_cloud.model, sizeof(g_cloud.model), "%s", model != NULL ? model : "gpt-4o");
    g_cloud.local = 0;
    g_cloud.http = stub_http;
    return make_llm(&g_cloud, err);
}

static fm_node *local_factory(void *user, const fm_value *spec, fm_error *err)
{
    (void)user;
    (void)spec;
    memset(&g_local, 0, sizeof(g_local));
    snprintf(g_local.model, sizeof(g_local.model), "local");
    g_local.local = 1;
    g_local.http = stub_http;
    return make_llm(&g_local, err);
}

static int run_once(int force_fail)
{
    fm_error err;
    fm_registry *registry = fm_registry_create(&err);
    fm_compiled *compiled;
    fm_store *shared;
    const char *answer;
    const char *provider;

    fm_registry_register(registry, "CloudLLM", cloud_factory, NULL, &err);
    fm_registry_register(registry, "LocalLLM", local_factory, NULL, &err);
    compiled = fm_compile(registry, SAMPLE, NULL, &err);
    if (compiled == NULL) {
        fprintf(stderr, "compile failed: %s\n", err.message);
        fm_registry_destroy(registry);
        return 1;
    }
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("ping"), &err);
    fm_store_set(shared, "force_fail", fm_value_bool(force_fail), &err);
    if (fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err) != FM_OK) {
        fprintf(stderr, "run failed: %s\n", err.message);
        fm_store_destroy(shared);
        fm_compiled_destroy(compiled);
        fm_registry_destroy(registry);
        return 1;
    }
    answer = fm_value_as_string(fm_store_get(shared, "answer"));
    provider = fm_value_as_string(fm_store_get(shared, "provider"));
    printf("force_fail=%d provider=%s answer=%s\n", force_fail, provider, answer);
    fm_store_destroy(shared);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    return 0;
}

int main(void)
{
    if (run_once(0) != 0) {
        return 1;
    }
    if (run_once(1) != 0) {
        return 1;
    }
    return 0;
}
