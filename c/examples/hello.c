#include "flowmatic/flowmatic.h"

#include <stdio.h>
#include <stdlib.h>

static fm_status hello_prep(
    fm_node *node,
    void *user,
    fm_store *shared,
    fm_value **prep_out,
    fm_error *err
)
{
    fm_value *message = fm_value_string("hello from Flowmatic");
    (void)node;
    (void)user;
    (void)err;
    if (message == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    if (fm_store_set(shared, "message", message, err) != FM_OK) {
        fm_value_destroy(message);
        return err != NULL ? err->code : FM_ERR_INTERNAL;
    }
    *prep_out = fm_value_string("hello from Flowmatic");
    return *prep_out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
}

int main(void)
{
    fm_error err;
    fm_node_ops ops;
    fm_node *hello;
    fm_node *flow;
    fm_store *shared;
    const fm_value *message;

    ops.prep = hello_prep;
    ops.exec = NULL;
    ops.post = NULL;
    ops.fallback = NULL;

    hello = fm_node_create(&ops, NULL, 1, 0, &err);
    flow = fm_flow_create(hello, NULL, &err);
    shared = fm_store_create(&err);
    if (hello == NULL || flow == NULL || shared == NULL) {
        fprintf(stderr, "setup failed: %s\n", err.message);
        return 1;
    }
    if (fm_flow_run(flow, shared, NULL, 0, &err) != FM_OK) {
        fprintf(stderr, "run failed: %s\n", err.message);
        return 1;
    }
    message = fm_store_get(shared, "message");
    printf("%s\n", fm_value_as_string(message));
    fm_store_destroy(shared);
    fm_node_destroy(flow);
    fm_node_destroy(hello);
    return 0;
}
