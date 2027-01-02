#include "mock_signum.h"

#include <stdio.h>
#include <string.h>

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
        if (*p == '%' && p[1] && p[2]) {
            unsigned int v = 0;
            sscanf(p + 1, "%2x", &v);
            out[n++] = (char)v;
            p += 3;
        } else if (*p == '+') {
            out[n++] = ' ';
            p += 1;
        } else {
            out[n++] = *p;
            p += 1;
        }
    }
    out[n] = '\0';
    return out;
}

void mock_signum_init(mock_signum *mock)
{
    memset(mock, 0, sizeof(*mock));
}

fm_status mock_sign(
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

fm_status mock_http(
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
    char message[FM_SIGNAAI_MSG_MAX];
    (void)method;
    mock->calls += 1;
    if (mock->fail_first > 0) {
        mock->fail_first -= 1;
        if (err != NULL) {
            err->code = FM_ERR_EXEC;
            snprintf(err->message, FM_ERRMSG_MAX, "mock node unavailable");
        }
        return FM_ERR_EXEC;
    }
    find_param(src, "requestType", request, sizeof(request));
    snprintf(mock->last_request, sizeof(mock->last_request), "%s", request);
    find_param(src, "message", message, sizeof(message));
    if (message[0] != '\0') {
        snprintf(mock->last_message, sizeof(mock->last_message), "%s", message);
        if (mock->message_count < 32) {
            snprintf(mock->messages[mock->message_count], FM_SIGNAAI_MSG_MAX, "%s", message);
            mock->message_count += 1;
        }
    }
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
        snprintf(
            response,
            response_cap,
            "{\"unsignedTransactionBytes\":\"aa\",\"transaction\":\"pending-%d\"}",
            mock->calls
        );
    }
    return FM_OK;
}
