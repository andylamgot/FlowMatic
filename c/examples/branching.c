#include "flowmatic/flowmatic.h"

#include <stdio.h>

static fm_status score_post(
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
    int64_t score = 0;
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_res;
    (void)err;
    fm_value_as_int(fm_store_get(shared, "score"), &score);
    snprintf(action, action_cap, "%s", score >= 70 ? "pass" : "retry");
    return FM_OK;
}

static fm_status pass_prep(
    fm_node *node,
    void *user,
    fm_store *shared,
    fm_value **prep_out,
    fm_error *err
)
{
    fm_value *result = fm_value_string("pass");
    (void)node;
    (void)user;
    *prep_out = NULL;
    if (result == NULL || fm_store_set(shared, "result", result, err) != FM_OK) {
        fm_value_destroy(result);
        return FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status retry_prep(
    fm_node *node,
    void *user,
    fm_store *shared,
    fm_value **prep_out,
    fm_error *err
)
{
    int64_t score = 0;
    int64_t attempts = 0;
    (void)node;
    (void)user;
    *prep_out = NULL;
    fm_value_as_int(fm_store_get(shared, "score"), &score);
    fm_value_as_int(fm_store_get(shared, "attempts"), &attempts);
    if (fm_store_set(shared, "score", fm_value_int(score + 15), err) != FM_OK) {
        return err->code;
    }
    if (fm_store_set(shared, "attempts", fm_value_int(attempts + 1), err) != FM_OK) {
        return err->code;
    }
    return FM_OK;
}

static int run_branch(int initial, const char *label)
{
    fm_error err;
    fm_node_ops score_ops = {NULL, NULL, score_post, NULL};
    fm_node_ops pass_ops = {pass_prep, NULL, NULL, NULL};
    fm_node_ops retry_ops = {retry_prep, NULL, NULL, NULL};
    fm_node *score = fm_node_create(&score_ops, NULL, 1, 0, &err);
    fm_node *pass = fm_node_create(&pass_ops, NULL, 1, 0, &err);
    fm_node *retry = fm_node_create(&retry_ops, NULL, 1, 0, &err);
    fm_node *flow = fm_flow_create(score, NULL, &err);
    fm_store *shared = fm_store_create(&err);
    int64_t attempts = 0;
    int64_t score_out = 0;
    const char *result;

    fm_store_set(shared, "score", fm_value_int(initial), &err);
    fm_store_set(shared, "attempts", fm_value_int(0), &err);
    fm_node_next(score, pass, "pass", &err);
    fm_node_next(score, retry, "retry", &err);
    fm_node_next(retry, score, "default", &err);
    if (fm_flow_run(flow, shared, NULL, 0, &err) != FM_OK) {
        fprintf(stderr, "%s failed: %s\n", label, err.message);
        return 1;
    }
    fm_value_as_int(fm_store_get(shared, "attempts"), &attempts);
    fm_value_as_int(fm_store_get(shared, "score"), &score_out);
    result = fm_value_as_string(fm_store_get(shared, "result"));
    printf("%s result=%s score=%lld attempts=%lld\n",
           label,
           result != NULL ? result : "(none)",
           (long long)score_out,
           (long long)attempts);
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(score);
    fm_node_destroy(pass);
    fm_node_destroy(retry);
    return 0;
}

int main(void)
{
    if (run_branch(40, "fail-path") != 0) {
        return 1;
    }
    if (run_branch(80, "pass-path") != 0) {
        return 1;
    }
    return 0;
}
