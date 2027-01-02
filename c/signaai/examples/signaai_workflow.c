#include "flowmatic/signaai.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FLOWMATIC_SIGNAAI_DIR
#define FLOWMATIC_SIGNAAI_DIR "."
#endif

typedef struct mock_signum {
    int calls;
    int broadcasts;
} mock_signum;

static const char *find_param(const char *src, const char *key, char *out, size_t cap)
{
    char pattern[80];
    const char *p;
    size_t n = 0;
    snprintf(pattern, sizeof(pattern), "%s=", key);
    p = strstr(src, pattern);
    if (p == NULL) {
        out[0] = '\0';
        return NULL;
    }
    p += strlen(pattern);
    while (*p != '\0' && *p != '&' && n + 1 < cap) {
        out[n++] = *p;
        p += 1;
    }
    out[n] = '\0';
    return out;
}

static fm_status mock_http(
    void *user,
    const char *method,
    const char *url,
    const char *body,
    char *response,
    size_t response_cap,
    fm_error *err
)
{
    mock_signum *mock = (mock_signum *)user;
    const char *src = body != NULL && body[0] != '\0' ? body : url;
    char request[64];
    (void)method;
    (void)err;
    mock->calls += 1;
    find_param(src, "requestType", request, sizeof(request));
    if (strcmp(request, "getBlockchainStatus") == 0) {
        snprintf(response, response_cap, "{\"numberOfBlocks\":1000}");
    } else if (strcmp(request, "getAccount") == 0) {
        snprintf(response, response_cap, "{\"account\":\"42\",\"accountRS\":\"S-WORKER\"}");
    } else if (strcmp(request, "getAccountATs") == 0) {
        snprintf(response, response_cap, "{\"ats\":[{\"name\":\"SignaAIEscrow\",\"atRS\":\"S-AT-ESCROW\"}]}");
    } else if (strcmp(request, "broadcastTransaction") == 0) {
        mock->broadcasts += 1;
        snprintf(response, response_cap, "{\"transaction\":\"tx-%d\"}", mock->broadcasts);
    } else {
        snprintf(response, response_cap, "{\"unsignedTransactionBytes\":\"aa\",\"transaction\":\"pending-%d\"}", mock->calls);
    }
    return FM_OK;
}

static fm_status mock_sign(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
)
{
    (void)user;
    (void)err;
    snprintf(signed_tx_hex, signed_tx_cap, "signed-%s", unsigned_tx_hex != NULL ? unsigned_tx_hex : "");
    return FM_OK;
}

static fm_status work_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    (void)node;
    (void)user;
    return fm_store_to_value(shared, prep_out, err);
}

static fm_status work_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    int fail = 0;
    (void)node;
    (void)user;
    (void)err;
    fm_value_as_bool(fm_value_map_get(prep_res, "force_fail"), &fail);
    *exec_out = fm_value_string(fail ? "FAIL" : "SUCCESS");
    return FM_OK;
}

static fm_status work_post(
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
    const char *kind = fm_value_as_string(exec_res);
    (void)node;
    (void)user;
    (void)prep_res;
    snprintf(action, action_cap, "%s", kind != NULL ? kind : "SUCCESS");
    if (strcmp(action, "SUCCESS") == 0) {
        return fm_store_set(shared, "answer", fm_value_string("agent output"), err);
    }
    return FM_OK;
}

static fm_node *work_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops;
    (void)user;
    (void)spec;
    ops.prep = work_prep;
    ops.exec = work_exec;
    ops.post = work_post;
    ops.fallback = NULL;
    return fm_node_create(&ops, NULL, 1, 0, err);
}

static fm_status review_post(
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
    int reject = 0;
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_res;
    (void)err;
    fm_value_as_bool(fm_store_get(shared, "reject"), &reject);
    snprintf(action, action_cap, "%s", reject ? "REJECTED" : "APPROVED");
    return FM_OK;
}

static fm_node *review_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops;
    (void)user;
    (void)spec;
    ops.prep = work_prep;
    ops.exec = NULL;
    ops.post = review_post;
    ops.fallback = NULL;
    return fm_node_create(&ops, NULL, 1, 0, err);
}

static char *read_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    long n;
    char *buf;
    if (fp == NULL) {
        return NULL;
    }
    fseek(fp, 0, SEEK_END);
    n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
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

static int run_once(const char *json, int force_fail, int reject)
{
    fm_error err;
    mock_signum mock;
    fm_signaai_config cfg;
    fm_signaai *client;
    fm_registry *registry;
    fm_compiled *compiled;
    fm_store *shared;
    const char *stamp;
    const char *hash;
    const char *release;
    const char *refund;
    memset(&mock, 0, sizeof(mock));
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.worker_sign = mock_sign;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    cfg.worker_account_rs = "S-WORKER";
    cfg.worker_public_key_hex = "bb";
    cfg.preimage_hex = "0000000000000000000000000000000000000000000000000000000000000000";
    client = fm_signaai_create(&cfg, &err);
    registry = fm_registry_create(&err);
    fm_registry_register(registry, "AgentWork", work_factory, NULL, &err);
    fm_registry_register(registry, "Review", review_factory, NULL, &err);
    fm_signaai_register(registry, client, &err);
    compiled = fm_compile(registry, json, NULL, &err);
    if (compiled == NULL) {
        fprintf(stderr, "compile failed: %s\n", err.message);
        return 1;
    }
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("summarize this"), &err);
    fm_store_set(shared, "force_fail", fm_value_bool(force_fail), &err);
    fm_store_set(shared, "reject", fm_value_bool(reject), &err);
    if (fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err) != FM_OK) {
        fprintf(stderr, "run failed: %s\n", err.message);
        return 1;
    }
    stamp = fm_value_as_string(fm_store_get(shared, "signaai_stamp_tx"));
    hash = fm_value_as_string(fm_store_get(shared, "signaai_content_hash"));
    release = fm_value_as_string(fm_store_get(shared, "signaai_release_tx"));
    refund = fm_value_as_string(fm_store_get(shared, "signaai_refund_tx"));
    printf(
        "force_fail=%d reject=%d stamp=%s hash=%s release=%s refund=%s\n",
        force_fail,
        reject,
        stamp != NULL ? stamp : "-",
        hash != NULL ? hash : "-",
        release != NULL ? release : "-",
        refund != NULL ? refund : "-"
    );
    fm_store_destroy(shared);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    fm_signaai_destroy(client);
    return 0;
}

int main(void)
{
    char path[512];
    char *json;
    snprintf(path, sizeof(path), "%s/examples/signaai_workflow.json", FLOWMATIC_SIGNAAI_DIR);
    json = read_file(path);
    if (json == NULL) {
        fprintf(stderr, "could not read %s\n", path);
        return 1;
    }
    if (run_once(json, 0, 0) != 0 || run_once(json, 0, 1) != 0 || run_once(json, 1, 0) != 0) {
        free(json);
        return 1;
    }
    free(json);
    return 0;
}
