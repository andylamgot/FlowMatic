#include "flowmatic/signaai.h"
#include "mock_signum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static int test_sha256_and_signaai_hashes(void)
{
    fm_error err;
    fm_signaai_hashes hashes;
    char digest[FM_SIGNAAI_HASH_HEX];
    fm_signaai_sha256_hex("hello", 5, digest);
    CHECK(strcmp(digest, "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824") == 0);
    CHECK(fm_signaai_hash_content("hello", NULL, &hashes, &err) == FM_OK);
    CHECK(strcmp(hashes.content_hash, "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824") == 0);
    CHECK(strcmp(hashes.sources_hash, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);
    CHECK(fm_signaai_hash_content("answer", "https://b, https://a", &hashes, &err) == FM_OK);
    CHECK(strcmp(hashes.sources_hash, "d83bbc17c4c1f5e5f6bb7e0bf1e157da95928a950838ee6900a8945875486a98") == 0);
    CHECK(strcmp(hashes.combined_hash, "932703c42cb38f987c63d0855721973540d09baf25a4ad024cbb3946595d939c") == 0);
    CHECK(fm_signaai_hash_content("unicode café", "src:2,src:1", &hashes, &err) == FM_OK);
    CHECK(strcmp(hashes.content_hash, "8d1d01c605bd740d8c433ea842f1b31684e77ad105ac4ef5c66bea3aae47acc2") == 0);
    return 0;
}

static int test_protocol_messages(void)
{
    fm_error err;
    char msg[FM_SIGNAAI_MSG_MAX];
    char label[41];
    CHECK(fm_signaai_build_sigproof(
              "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824",
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
              "task:one",
              msg,
              sizeof(msg),
              &err
          ) == FM_OK);
    CHECK(strcmp(msg, "SIGPROOF:v1:2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855:task-one") == 0);
    CHECK(fm_signaai_sanitize_label("label:with:colons-and-more-than-forty-characters-xxxx", label, sizeof(label), &err) == FM_OK);
    CHECK(strcmp(label, "label-with-colons-and-more-than-forty-ch") == 0);
    CHECK(fm_signaai_build_escrow_create("abcd1234efgh5678", "S-WORKER", 100000000, "taskhash", 1234, "S-OPERATOR", NULL, msg, sizeof(msg), &err) == FM_OK);
    CHECK(strcmp(msg, "ESCROW:CREATE:abcd1234efgh5678:S-WORKER:100000000:taskhash:1234:S-OPERATOR") == 0);
    CHECK(fm_signaai_build_escrow_fund("abcd1234efgh5678", msg, sizeof(msg), &err) == FM_OK);
    CHECK(strcmp(msg, "ESCROW:FUND:abcd1234efgh5678") == 0);
    CHECK(fm_signaai_build_escrow_submit("abcd1234efgh5678", "resulthash", "txid", msg, sizeof(msg), &err) == FM_OK);
    CHECK(strcmp(msg, "ESCROW:SUBMIT:abcd1234efgh5678:resulthash:txid") == 0);
    CHECK(fm_signaai_build_escrow_release("abcd1234efgh5678", "S-WORKER", msg, sizeof(msg), &err) == FM_OK);
    CHECK(strcmp(msg, "ESCROW:RELEASE:abcd1234efgh5678:S-WORKER") == 0);
    CHECK(fm_signaai_build_escrow_refund("abcd1234efgh5678", "S-PAYER", msg, sizeof(msg), &err) == FM_OK);
    CHECK(strcmp(msg, "ESCROW:REFUND:abcd1234efgh5678:S-PAYER") == 0);
    CHECK(fm_signaai_build_arbit_open("abcd1234efgh5678", "S-PAYER", "reasonhash", msg, sizeof(msg), &err) == FM_OK);
    CHECK(strcmp(msg, "ARBIT_OPEN:abcd1234efgh5678:S-PAYER:reasonhash") == 0);
    return 0;
}

static int test_nqt_and_at_layout(void)
{
    fm_error err;
    int64_t nqt = 0;
    char encoded[17];
    char data[FM_SIGNAAI_AT_DATA_HEX];
    CHECK(fm_signaai_nqt_from_signa("1", &nqt, &err) == FM_OK);
    CHECK(nqt == 100000000);
    CHECK(fm_signaai_nqt_from_signa("12.5", &nqt, &err) == FM_OK);
    CHECK(nqt == 1250000000);
    CHECK(fm_signaai_nqt_from_signa("0.00000001", &nqt, &err) == FM_OK);
    CHECK(nqt == 1);
    CHECK(fm_signaai_nqt_from_signa("1.123456789", &nqt, &err) == FM_OK);
    CHECK(nqt == 112345678);
    CHECK(fm_signaai_nqt_from_signa("-1", &nqt, &err) == FM_ERR_INVALID_ARG);
    CHECK(fm_signaai_encode_long_le(42, encoded, &err) == FM_OK);
    CHECK(strcmp(encoded, "2a00000000000000") == 0);
    CHECK(fm_signaai_at_data_field("0000000000000000000000000000000000000000000000000000000000000000", 42, 1000, data, &err) == FM_OK);
    CHECK(strcmp(data, "2a00000000000000e80300000000000066687aadf862bd776c8fc18b8e9f8e20089714856ee233b3902a591d0d5f2925") == 0);
    CHECK(strlen(fm_signaai_at_code_hex()) == 588);
    CHECK(fm_signaai_fee_message("") == 5000000);
    return 0;
}

static int test_mainnet_requires_explicit_flag(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.network = "mainnet";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client == NULL);
    CHECK(err.code == FM_ERR_CONFIG);
    cfg.allow_mainnet = 1;
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    CHECK(strcmp(fm_signaai_network(client), "mainnet") == 0);
    fm_signaai_destroy(client);
    cfg.network = NULL;
    cfg.allow_mainnet = 0;
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    CHECK(strcmp(fm_signaai_network(client), "testnet") == 0);
    fm_signaai_destroy(client);
    return 0;
}

static int test_node_failover(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    fm_registry *registry;
    fm_compiled *compiled;
    fm_store *shared;
    const char *nodes[2] = {"https://node-a.example", "https://node-b.example"};
    mock_signum_init(&mock);
    mock.fail_first = 1;
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.nodes = nodes;
    cfg.node_count = 2;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    registry = fm_registry_create(&err);
    CHECK(fm_signaai_register(registry, client, &err) == FM_OK);
    compiled = fm_compile(
        registry,
        "{\"start_node_id\":\"stamp\",\"nodes\":[{\"id\":\"stamp\",\"type\":\"SignaAIStamp\",\"label\":\"t\"}],\"edges\":[{\"source\":\"stamp\",\"action\":\"SUCCESS\",\"target\":null}]}",
        NULL,
        &err
    );
    CHECK(compiled != NULL);
    shared = fm_store_create(&err);
    fm_store_set(shared, "answer", fm_value_string("hello"), &err);
    CHECK(fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err) == FM_OK);
    CHECK(mock.calls >= 2);
    CHECK(fm_store_get(shared, "signaai_stamp_tx") != NULL);
    fm_store_destroy(shared);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    fm_signaai_destroy(client);
    return 0;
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

static fm_status work_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    (void)node;
    (void)user;
    return fm_store_to_value(shared, prep_out, err);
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

static const char *WORKFLOW =
    "{\"start_node_id\":\"work\",\"nodes\":["
    "{\"id\":\"work\",\"type\":\"AgentWork\"},"
    "{\"id\":\"stamp\",\"type\":\"SignaAIStamp\",\"label\":\"task-1\"},"
    "{\"id\":\"escrow\",\"type\":\"SignaAIEscrowCreate\",\"worker\":\"S-WORKER\",\"amount\":\"1.0\",\"deadline_minutes\":60},"
    "{\"id\":\"review\",\"type\":\"Review\"},"
    "{\"id\":\"release\",\"type\":\"SignaAIEscrowRelease\"},"
    "{\"id\":\"refund\",\"type\":\"SignaAIEscrowRefund\",\"reason\":\"rejected\"}],"
    "\"edges\":["
    "{\"source\":\"work\",\"action\":\"SUCCESS\",\"target\":\"stamp\"},"
    "{\"source\":\"work\",\"action\":\"FAIL\",\"target\":\"refund\"},"
    "{\"source\":\"stamp\",\"action\":\"SUCCESS\",\"target\":\"escrow\"},"
    "{\"source\":\"stamp\",\"action\":\"FAIL\",\"target\":\"refund\"},"
    "{\"source\":\"escrow\",\"action\":\"SUCCESS\",\"target\":\"review\"},"
    "{\"source\":\"escrow\",\"action\":\"FAIL\",\"target\":\"refund\"},"
    "{\"source\":\"review\",\"action\":\"APPROVED\",\"target\":\"release\"},"
    "{\"source\":\"review\",\"action\":\"REJECTED\",\"target\":\"refund\"},"
    "{\"source\":\"release\",\"action\":\"SUCCESS\",\"target\":null},"
    "{\"source\":\"refund\",\"action\":\"SUCCESS\",\"target\":null}]}";

static int run_workflow(int force_fail, int reject, const char **stamp_tx, const char **hash, const char **release_tx, const char **refund_tx)
{
    fm_error err;
    mock_signum mock;
    fm_signaai_config cfg;
    fm_signaai *client;
    fm_registry *registry;
    fm_compiled *compiled;
    fm_store *shared;
    static char stamp_buf[80];
    static char hash_buf[80];
    static char release_buf[80];
    static char refund_buf[80];
    mock_signum_init(&mock);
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
    CHECK(client != NULL);
    registry = fm_registry_create(&err);
    fm_registry_register(registry, "AgentWork", work_factory, NULL, &err);
    fm_registry_register(registry, "Review", review_factory, NULL, &err);
    CHECK(fm_signaai_register(registry, client, &err) == FM_OK);
    compiled = fm_compile(registry, WORKFLOW, NULL, &err);
    if (compiled == NULL) {
        fprintf(stderr, "compile failed: %s\n", err.message);
        return 1;
    }
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("summarize this"), &err);
    fm_store_set(shared, "force_fail", fm_value_bool(force_fail), &err);
    fm_store_set(shared, "reject", fm_value_bool(reject), &err);
    CHECK(fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err) == FM_OK);
    {
        const char *v = fm_value_as_string(fm_store_get(shared, "signaai_stamp_tx"));
        snprintf(stamp_buf, sizeof(stamp_buf), "%s", v != NULL ? v : "");
        v = fm_value_as_string(fm_store_get(shared, "signaai_content_hash"));
        snprintf(hash_buf, sizeof(hash_buf), "%s", v != NULL ? v : "");
        v = fm_value_as_string(fm_store_get(shared, "signaai_release_tx"));
        snprintf(release_buf, sizeof(release_buf), "%s", v != NULL ? v : "");
        v = fm_value_as_string(fm_store_get(shared, "signaai_refund_tx"));
        snprintf(refund_buf, sizeof(refund_buf), "%s", v != NULL ? v : "");
    }
    CHECK(fm_store_has(shared, "preimage") == 0);
    *stamp_tx = stamp_buf;
    *hash = hash_buf;
    *release_tx = release_buf;
    *refund_tx = refund_buf;
    fm_store_destroy(shared);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    fm_signaai_destroy(client);
    return 0;
}

static int test_stamp_and_approved_release(void)
{
    const char *stamp_tx;
    const char *hash;
    const char *release_tx;
    const char *refund_tx;
    CHECK(run_workflow(0, 0, &stamp_tx, &hash, &release_tx, &refund_tx) == 0);
    CHECK(stamp_tx[0] != '\0');
    CHECK(strcmp(hash, "39d8ba2ada2b71567f9e0c8e3cf54e857a990a4a83aa9a03a102b9c44aba1bf7") == 0);
    CHECK(release_tx[0] != '\0');
    CHECK(refund_tx[0] == '\0');
    CHECK(fm_action_code("SUCCESS") == FM_ACTION_SUCCESS);
    CHECK(fm_action_code("APPROVED") == FM_ACTION_APPROVED);
    return 0;
}

static int test_reject_refunds(void)
{
    const char *stamp_tx;
    const char *hash;
    const char *release_tx;
    const char *refund_tx;
    CHECK(run_workflow(0, 1, &stamp_tx, &hash, &release_tx, &refund_tx) == 0);
    CHECK(stamp_tx[0] != '\0');
    CHECK(release_tx[0] == '\0');
    CHECK(refund_tx[0] != '\0');
    CHECK(fm_action_code("REJECTED") == FM_ACTION_REJECTED);
    return 0;
}

static int test_fail_path_refunds(void)
{
    const char *stamp_tx;
    const char *hash;
    const char *release_tx;
    const char *refund_tx;
    CHECK(run_workflow(1, 0, &stamp_tx, &hash, &release_tx, &refund_tx) == 0);
    CHECK(stamp_tx[0] == '\0');
    CHECK(refund_tx[0] != '\0');
    CHECK(fm_action_code("FAIL") == FM_ACTION_FAIL);
    return 0;
}

static int host_called(const mock_signum *mock, const char *host)
{
    int i;
    for (i = 0; i < mock->url_count; i++) {
        if (strstr(mock->urls[i], host) != NULL) {
            return 1;
        }
    }
    return 0;
}

static int run_stamp_client(fm_signaai *client, fm_store **shared_out, fm_error *err)
{
    fm_registry *registry;
    fm_compiled *compiled;
    fm_store *shared;
    fm_status st;
    registry = fm_registry_create(err);
    if (registry == NULL || fm_signaai_register(registry, client, err) != FM_OK) {
        fm_registry_destroy(registry);
        return 1;
    }
    compiled = fm_compile(
        registry,
        "{\"start_node_id\":\"stamp\",\"nodes\":[{\"id\":\"stamp\",\"type\":\"SignaAIStamp\",\"label\":\"t\"}],\"edges\":[{\"source\":\"stamp\",\"action\":\"SUCCESS\",\"target\":null},{\"source\":\"stamp\",\"action\":\"FAIL\",\"target\":null}]}",
        NULL,
        err
    );
    if (compiled == NULL) {
        fm_registry_destroy(registry);
        return 1;
    }
    shared = fm_store_create(err);
    fm_store_set(shared, "answer", fm_value_string("hello"), err);
    st = fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, err);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    if (st != FM_OK) {
        fm_store_destroy(shared);
        return 1;
    }
    *shared_out = shared;
    return 0;
}

static int run_create_json(fm_signaai *client, const char *json, fm_store *shared, fm_error *err)
{
    fm_registry *registry;
    fm_compiled *compiled;
    fm_status st;
    registry = fm_registry_create(err);
    if (registry == NULL || fm_signaai_register(registry, client, err) != FM_OK) {
        fm_registry_destroy(registry);
        return 1;
    }
    compiled = fm_compile(registry, json, NULL, err);
    if (compiled == NULL) {
        fm_registry_destroy(registry);
        return 1;
    }
    st = fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, err);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    return st == FM_OK ? 0 : 1;
}

static int test_custom_mainnet_node_requires_flag(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    const char *nodes[1] = {"https://europe.signum.network"};
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.nodes = nodes;
    cfg.node_count = 1;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client == NULL);
    CHECK(err.code == FM_ERR_CONFIG);
    CHECK(mock.calls == 0);
    cfg.allow_mainnet = 1;
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    fm_signaai_destroy(client);
    return 0;
}

static int test_unverified_node_requires_flag(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    const char *nodes[1] = {"https://custom-node.example"};
    mock_signum_init(&mock);
    mock.constants_json = "{\"networkName\":\"Signum\",\"addressPrefix\":\"S\"}";
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.nodes = nodes;
    cfg.node_count = 1;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    {
        fm_store *shared = NULL;
        CHECK(run_stamp_client(client, &shared, &err) == 0);
        CHECK(fm_store_get(shared, "signaai_stamp_tx") == NULL);
        fm_store_destroy(shared);
    }
    CHECK(mock.broadcasts == 0);
    fm_signaai_destroy(client);
    mock.constants_json = "{}";
    mock.broadcasts = 0;
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    {
        fm_store *shared = NULL;
        CHECK(run_stamp_client(client, &shared, &err) == 0);
        CHECK(fm_store_get(shared, "signaai_stamp_tx") == NULL);
        fm_store_destroy(shared);
    }
    CHECK(mock.broadcasts == 0);
    fm_signaai_destroy(client);
    return 0;
}

static int test_json_error_fails_over(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    const char *nodes[2] = {"https://node-a.example", "https://node-b.example"};
    mock_signum_init(&mock);
    mock.fail_host = "node-a.example";
    mock.error_json = "{\"errorDescription\":\"node overloaded\"}";
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.nodes = nodes;
    cfg.node_count = 2;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    {
        fm_store *shared = NULL;
        CHECK(run_stamp_client(client, &shared, &err) == 0);
        CHECK(fm_store_get(shared, "signaai_stamp_tx") != NULL);
        fm_store_destroy(shared);
    }
    CHECK(host_called(&mock, "node-b.example"));
    CHECK(mock.broadcasts >= 1);
    fm_signaai_destroy(client);
    return 0;
}

static int test_protocol_rejection_does_not_retry(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    const char *nodes[2] = {"https://node-a.example", "https://node-b.example"};
    mock_signum_init(&mock);
    mock.fail_host = "node-a.example";
    mock.error_json = "{\"errorDescription\":\"Not enough funds\"}";
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.nodes = nodes;
    cfg.node_count = 2;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    {
        fm_store *shared = NULL;
        CHECK(run_stamp_client(client, &shared, &err) == 0);
        CHECK(fm_store_get(shared, "signaai_stamp_tx") == NULL);
        fm_store_destroy(shared);
    }
    CHECK(host_called(&mock, "node-b.example") == 0);
    CHECK(mock.broadcasts == 0);
    fm_signaai_destroy(client);
    return 0;
}

static int test_create_funds_deployed_at(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    fm_store *shared;
    const char *stored;
    mock_signum_init(&mock);
    mock.ats_json =
        "{\"ats\":["
        "{\"name\":\"SignaAIEscrow\",\"atRS\":\"S-AT-NEW\",\"at\":\"pending-deploy\"},"
        "{\"name\":\"OtherAT\",\"atRS\":\"S-OTHER\",\"at\":\"other\"},"
        "{\"name\":\"SignaAIEscrow\",\"atRS\":\"S-AT-OLD\",\"at\":\"old-tx\"}"
        "]}";
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    cfg.worker_account_rs = "S-WORKER";
    cfg.preimage_hex = "0000000000000000000000000000000000000000000000000000000000000001";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("task"), &err);
    CHECK(run_create_json(
              client,
              "{\"start_node_id\":\"escrow\",\"nodes\":[{\"id\":\"escrow\",\"type\":\"SignaAIEscrowCreate\",\"worker\":\"S-WORKER\",\"amount\":\"1\"}],\"edges\":[{\"source\":\"escrow\",\"action\":\"SUCCESS\",\"target\":null}]}",
              shared,
              &err
          ) == 0);
    stored = fm_value_as_string(fm_store_get(shared, "signaai_at_address"));
    CHECK(stored != NULL);
    CHECK(strcmp(stored, "S-AT-NEW") == 0);
    CHECK(strcmp(mock.funded_recipient, "S-AT-NEW") == 0);
    fm_store_destroy(shared);
    fm_signaai_destroy(client);
    return 0;
}

static int test_empty_signer_never_broadcasts(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign_empty;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    {
        fm_store *shared = NULL;
        CHECK(run_stamp_client(client, &shared, &err) == 0);
        CHECK(fm_store_get(shared, "signaai_stamp_tx") == NULL);
        fm_store_destroy(shared);
    }
    CHECK(mock.broadcasts == 0);
    fm_signaai_destroy(client);
    return 0;
}

static int test_invalid_signer_never_broadcasts(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign_invalid;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    {
        fm_store *shared = NULL;
        CHECK(run_stamp_client(client, &shared, &err) == 0);
        CHECK(fm_store_get(shared, "signaai_stamp_tx") == NULL);
        fm_store_destroy(shared);
    }
    CHECK(mock.broadcasts == 0);
    fm_signaai_destroy(client);
    return 0;
}

static int test_unsigned_worker_id_in_at_data(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    fm_store *shared;
    mock_signum_init(&mock);
    mock.account_id = "13703929038484906594";
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    cfg.worker_account_rs = "S-WORKER";
    cfg.preimage_hex = "0000000000000000000000000000000000000000000000000000000000000001";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("task"), &err);
    CHECK(run_create_json(
              client,
              "{\"start_node_id\":\"escrow\",\"nodes\":[{\"id\":\"escrow\",\"type\":\"SignaAIEscrowCreate\",\"worker\":\"S-WORKER\",\"amount\":\"1\",\"deadline_minutes\":60}],\"edges\":[{\"source\":\"escrow\",\"action\":\"SUCCESS\",\"target\":null}]}",
              shared,
              &err
          ) == 0);
    CHECK(strncmp(mock.last_data, "62a20d9eda222ebe", 16) == 0);
    fm_store_destroy(shared);
    fm_signaai_destroy(client);
    return 0;
}

static int test_release_after_refund_fails(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    fm_store *shared;
    int broadcasts_after_refund;
    mock_signum_init(&mock);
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
    CHECK(client != NULL);
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("task"), &err);
    CHECK(run_create_json(
              client,
              "{\"start_node_id\":\"escrow\",\"nodes\":["
              "{\"id\":\"escrow\",\"type\":\"SignaAIEscrowCreate\",\"worker\":\"S-WORKER\",\"amount\":\"1\"},"
              "{\"id\":\"refund\",\"type\":\"SignaAIEscrowRefund\",\"reason\":\"rejected\"}],"
              "\"edges\":["
              "{\"source\":\"escrow\",\"action\":\"SUCCESS\",\"target\":\"refund\"},"
              "{\"source\":\"refund\",\"action\":\"SUCCESS\",\"target\":null}]}",
              shared,
              &err
          ) == 0);
    broadcasts_after_refund = mock.broadcasts;
    CHECK(run_create_json(
              client,
              "{\"start_node_id\":\"release\",\"nodes\":[{\"id\":\"release\",\"type\":\"SignaAIEscrowRelease\"}],\"edges\":[{\"source\":\"release\",\"action\":\"SUCCESS\",\"target\":null},{\"source\":\"release\",\"action\":\"FAIL\",\"target\":null}]}",
              shared,
              &err
          ) == 0);
    CHECK(mock.broadcasts == broadcasts_after_refund);
    CHECK(fm_store_get(shared, "signaai_release_tx") == NULL);
    fm_store_destroy(shared);
    fm_signaai_destroy(client);
    return 0;
}

static int test_json_amount_and_deadline_types(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    fm_store *shared;
    const char *deadline;
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    cfg.worker_account_rs = "S-WORKER";
    cfg.preimage_hex = "0000000000000000000000000000000000000000000000000000000000000001";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    shared = fm_store_create(&err);
    fm_store_set(shared, "prompt", fm_value_string("task"), &err);
    CHECK(run_create_json(
              client,
              "{\"start_node_id\":\"escrow\",\"nodes\":[{\"id\":\"escrow\",\"type\":\"SignaAIEscrowCreate\",\"worker\":\"S-WORKER\",\"amount\":5,\"deadline_minutes\":\"60\"}],\"edges\":[{\"source\":\"escrow\",\"action\":\"SUCCESS\",\"target\":null}]}",
              shared,
              &err
          ) == 0);
    CHECK(strcmp(mock.funded_recipient, "S-AT-ESCROW") == 0);
    CHECK(strcmp(mock.last_amount, "500000000") == 0);
    deadline = NULL;
    {
        int64_t block = 0;
        CHECK(fm_value_as_int(fm_store_get(shared, "signaai_deadline_block"), &block));
        CHECK(block == 1015);
        (void)deadline;
    }
    fm_store_destroy(shared);
    fm_signaai_destroy(client);
    return 0;
}

static int test_escrow_slots_recycle(void)
{
    fm_error err;
    fm_signaai_config cfg;
    mock_signum mock;
    fm_signaai *client;
    int i;
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    cfg.sign = mock_sign;
    cfg.account_rs = "S-PAYER";
    cfg.public_key_hex = "aa";
    cfg.worker_account_rs = "S-WORKER";
    cfg.preimage_hex = "0000000000000000000000000000000000000000000000000000000000000001";
    client = fm_signaai_create(&cfg, &err);
    CHECK(client != NULL);
    for (i = 0; i < 17; i++) {
        fm_store *shared = fm_store_create(&err);
        fm_store_set(shared, "prompt", fm_value_string("task"), &err);
        CHECK(run_create_json(
                  client,
                  "{\"start_node_id\":\"escrow\",\"nodes\":["
                  "{\"id\":\"escrow\",\"type\":\"SignaAIEscrowCreate\",\"worker\":\"S-WORKER\",\"amount\":\"1\"},"
                  "{\"id\":\"refund\",\"type\":\"SignaAIEscrowRefund\",\"reason\":\"rejected\"}],"
                  "\"edges\":["
                  "{\"source\":\"escrow\",\"action\":\"SUCCESS\",\"target\":\"refund\"},"
                  "{\"source\":\"refund\",\"action\":\"SUCCESS\",\"target\":null}]}",
                  shared,
                  &err
              ) == 0);
        CHECK(fm_store_get(shared, "signaai_escrow_id") != NULL);
        fm_store_destroy(shared);
    }
    fm_signaai_destroy(client);
    return 0;
}

static int test_registry_types(void)
{
    fm_error err;
    mock_signum mock;
    fm_signaai_config cfg;
    fm_signaai *client;
    fm_registry *registry;
    mock_signum_init(&mock);
    memset(&cfg, 0, sizeof(cfg));
    cfg.http = mock_http;
    cfg.http_user = &mock;
    client = fm_signaai_create(&cfg, &err);
    registry = fm_registry_create(&err);
    CHECK(fm_signaai_register(registry, client, &err) == FM_OK);
    CHECK(fm_registry_contains(registry, "SignaAIStamp"));
    CHECK(fm_registry_contains(registry, "SignaAIEscrowCreate"));
    CHECK(fm_registry_contains(registry, "SignaAIEscrowRelease"));
    CHECK(fm_registry_contains(registry, "SignaAIEscrowRefund"));
    fm_registry_destroy(registry);
    fm_signaai_destroy(client);
    return 0;
}

int main(void)
{
    printf("1..20\n");
    run_test("sha256 matches SignaAI hashes", test_sha256_and_signaai_hashes);
    run_test("protocol messages match SignaAI", test_protocol_messages);
    run_test("nqt conversion and AT data layout", test_nqt_and_at_layout);
    run_test("mainnet requires explicit config", test_mainnet_requires_explicit_flag);
    run_test("node failover", test_node_failover);
    run_test("registry exposes SignaAI node types", test_registry_types);
    run_test("stamp then approved escrow release", test_stamp_and_approved_release);
    run_test("rejected review refunds escrow", test_reject_refunds);
    run_test("agent fail path refunds", test_fail_path_refunds);
    run_test("custom mainnet node requires allow_mainnet", test_custom_mainnet_node_requires_flag);
    run_test("unverified node requires allow_mainnet", test_unverified_node_requires_flag);
    run_test("JSON node error fails over", test_json_error_fails_over);
    run_test("protocol rejection is not retried", test_protocol_rejection_does_not_retry);
    run_test("create funds the AT just deployed", test_create_funds_deployed_at);
    run_test("empty signer never broadcasts", test_empty_signer_never_broadcasts);
    run_test("invalid signer never broadcasts", test_invalid_signer_never_broadcasts);
    run_test("unsigned worker id is encoded in AT data", test_unsigned_worker_id_in_at_data);
    run_test("release after refund fails", test_release_after_refund_fails);
    run_test("JSON amount and deadline types are honored", test_json_amount_and_deadline_types);
    run_test("finished escrow slots are recycled", test_escrow_slots_recycle);
    printf("%d tests, %d failed\n", g_tests, g_fails);
    return g_fails == 0 ? 0 : 1;
}
