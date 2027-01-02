#define _POSIX_C_SOURCE 200809L

#include "flowmatic/signaai.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FLOWMATIC_SIGNAAI_SIGN_HELPER
#define FLOWMATIC_SIGNAAI_SIGN_HELPER "sign_helper.py"
#endif

#ifndef FLOWMATIC_SIGNAAI_HTTP_HELPER
#define FLOWMATIC_SIGNAAI_HTTP_HELPER "http_helper.py"
#endif

static fm_status live_http(
    void *user,
    const char *method,
    const char *url,
    const char *body,
    char *response,
    size_t response_cap,
    fm_error *err
)
{
    char cmd[1280];
    char body_path[] = "/tmp/fm-signaai-body-XXXXXX";
    FILE *fp;
    FILE *body_fp;
    size_t n = 0;
    int ch;
    int fd = -1;
    (void)user;
    if (strcmp(method, "GET") == 0) {
        snprintf(cmd, sizeof(cmd), "python3 '%s' GET '%s'", FLOWMATIC_SIGNAAI_HTTP_HELPER, url);
    } else {
        fd = mkstemp(body_path);
        if (fd < 0) {
            if (err != NULL) {
                err->code = FM_ERR_EXEC;
                snprintf(err->message, FM_ERRMSG_MAX, "could not create http body");
            }
            return FM_ERR_EXEC;
        }
        body_fp = fdopen(fd, "w");
        if (body_fp == NULL) {
            if (err != NULL) {
                err->code = FM_ERR_EXEC;
                snprintf(err->message, FM_ERRMSG_MAX, "could not write http body");
            }
            return FM_ERR_EXEC;
        }
        if (body != NULL) {
            fputs(body, body_fp);
        }
        fclose(body_fp);
        snprintf(cmd, sizeof(cmd), "python3 '%s' POST '%s' < '%s'", FLOWMATIC_SIGNAAI_HTTP_HELPER, url, body_path);
    }
    fp = popen(cmd, "r");
    if (fp == NULL) {
        if (fd >= 0) {
            remove(body_path);
        }
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "http helper failed to start");
        }
        return FM_ERR_EXEC;
    }
    while (n + 1 < response_cap && (ch = fgetc(fp)) != EOF) {
        response[n++] = (char)ch;
    }
    response[n] = '\0';
    if (pclose(fp) != 0 || n == 0) {
        if (fd >= 0) {
            remove(body_path);
        }
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "http helper request failed");
        }
        return FM_ERR_EXEC;
    }
    if (fd >= 0) {
        remove(body_path);
    }
    return FM_OK;
}

static fm_status live_sign(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
)
{
    char in_path[] = "/tmp/fm-signaai-unsigned-XXXXXX";
    char cmd[768];
    FILE *fp;
    FILE *in;
    size_t n = 0;
    int ch;
    int fd;
    (void)user;
    fd = mkstemp(in_path);
    if (fd < 0) {
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "could not create signer input");
        }
        return FM_ERR_EXEC;
    }
    in = fdopen(fd, "w");
    if (in == NULL) {
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "could not write signer input");
        }
        return FM_ERR_EXEC;
    }
    fputs(unsigned_tx_hex, in);
    fclose(in);
    snprintf(cmd, sizeof(cmd), "python3 '%s' < '%s'", FLOWMATIC_SIGNAAI_SIGN_HELPER, in_path);
    fp = popen(cmd, "r");
    if (fp == NULL) {
        remove(in_path);
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "signer helper failed to start");
        }
        return FM_ERR_EXEC;
    }
    while (n + 1 < signed_tx_cap && (ch = fgetc(fp)) != EOF) {
        signed_tx_hex[n++] = (char)ch;
    }
    signed_tx_hex[n] = '\0';
    pclose(fp);
    remove(in_path);
    if (n == 0) {
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "signer helper failed");
        }
        return FM_ERR_EXEC;
    }
    return FM_OK;
}

int main(void)
{
    const char *secret = getenv("SIGNAAI_TESTNET_SECRET");
    const char *network = getenv("SIGNUM_NETWORK");
    fm_error err;
    fm_signaai_config cfg;
    fm_signaai *client;
    fm_registry *registry;
    fm_compiled *compiled;
    fm_store *shared;
    if (secret == NULL || secret[0] == '\0') {
        printf("skip testnet integration: SIGNAAI_TESTNET_SECRET is not set\n");
        return 0;
    }
    if (network != NULL && strcmp(network, "testnet") != 0) {
        fprintf(stderr, "refusing to run: testnet integration only\n");
        return 1;
    }
    memset(&cfg, 0, sizeof(cfg));
    cfg.network = "testnet";
    cfg.http = live_http;
    cfg.sign = live_sign;
    cfg.account_rs = getenv("SIGNAAI_TESTNET_ACCOUNT");
    cfg.public_key_hex = getenv("SIGNAAI_TESTNET_PUBLIC_KEY");
    if (cfg.account_rs == NULL || cfg.public_key_hex == NULL) {
        fprintf(stderr, "set SIGNAAI_TESTNET_ACCOUNT and SIGNAAI_TESTNET_PUBLIC_KEY\n");
        return 1;
    }
    client = fm_signaai_create(&cfg, &err);
    if (client == NULL) {
        fprintf(stderr, "client failed: %s\n", err.message);
        return 1;
    }
    registry = fm_registry_create(&err);
    fm_signaai_register(registry, client, &err);
    compiled = fm_compile(
        registry,
        "{\"start_node_id\":\"stamp\",\"nodes\":[{\"id\":\"stamp\",\"type\":\"SignaAIStamp\",\"label\":\"flowmatic-c\"}],\"edges\":[{\"source\":\"stamp\",\"action\":\"SUCCESS\",\"target\":null}]}",
        NULL,
        &err
    );
    if (compiled == NULL) {
        fprintf(stderr, "compile failed: %s\n", err.message);
        return 1;
    }
    shared = fm_store_create(&err);
    fm_store_set(shared, "answer", fm_value_string("flowmatic c testnet stamp"), &err);
    if (fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err) != FM_OK) {
        fprintf(stderr, "stamp failed: %s\n", err.message);
        return 1;
    }
    printf(
        "testnet stamp tx=%s hash=%s\n",
        fm_value_as_string(fm_store_get(shared, "signaai_stamp_tx")),
        fm_value_as_string(fm_store_get(shared, "signaai_content_hash"))
    );
    fm_store_destroy(shared);
    fm_compiled_destroy(compiled);
    fm_registry_destroy(registry);
    fm_signaai_destroy(client);
    return 0;
}
