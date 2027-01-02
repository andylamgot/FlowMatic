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
    (void)unsigned_tx_hex;
    snprintf(signed_tx_hex, signed_tx_cap, "aabbccdd");
    return FM_OK;
}

fm_status mock_sign_empty(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
)
{
    (void)user;
    (void)unsigned_tx_hex;
    (void)err;
    if (signed_tx_cap > 0) {
        signed_tx_hex[0] = '\0';
    }
    return FM_OK;
}

fm_status mock_sign_invalid(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
)
{
    (void)user;
    (void)unsigned_tx_hex;
    (void)err;
    snprintf(signed_tx_hex, signed_tx_cap, "not-hex");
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
    char recipient[80];
    char amount[32];
    char data[FM_SIGNAAI_AT_DATA_HEX];
    (void)method;
    mock->calls += 1;
    snprintf(mock->last_url, sizeof(mock->last_url), "%s", url != NULL ? url : "");
    if (mock->url_count < 64) {
        snprintf(mock->urls[mock->url_count], sizeof(mock->urls[0]), "%s", mock->last_url);
        mock->url_count += 1;
    }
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
    find_param(src, "recipient", recipient, sizeof(recipient));
    find_param(src, "amountNQT", amount, sizeof(amount));
    find_param(src, "data", data, sizeof(data));
    if (recipient[0] != '\0') {
        snprintf(mock->last_recipient, sizeof(mock->last_recipient), "%s", recipient);
    }
    if (amount[0] != '\0') {
        snprintf(mock->last_amount, sizeof(mock->last_amount), "%s", amount);
    }
    if (data[0] != '\0') {
        snprintf(mock->last_data, sizeof(mock->last_data), "%s", data);
    }
    if (strcmp(request, "sendMoney") == 0 && recipient[0] != '\0' && message[0] == '\0') {
        snprintf(mock->funded_recipient, sizeof(mock->funded_recipient), "%s", recipient);
    }
    if (message[0] != '\0') {
        snprintf(mock->last_message, sizeof(mock->last_message), "%s", message);
        if (mock->message_count < 32) {
            snprintf(mock->messages[mock->message_count], FM_SIGNAAI_MSG_MAX, "%s", message);
            mock->message_count += 1;
        }
    }
    if (mock->fail_host != NULL && url != NULL && strstr(url, mock->fail_host) != NULL &&
        strcmp(request, "getConstants") != 0) {
        if (mock->error_json != NULL) {
            snprintf(response, response_cap, "%s", mock->error_json);
            return FM_OK;
        }
    }
    if (mock->error_json_first > 0 && mock->error_json != NULL && strcmp(request, "getConstants") != 0) {
        mock->error_json_first -= 1;
        snprintf(response, response_cap, "%s", mock->error_json);
        return FM_OK;
    }
    if (strcmp(request, "getBlockchainStatus") == 0) {
        snprintf(response, response_cap, "{\"numberOfBlocks\":1000}");
    } else if (strcmp(request, "getConstants") == 0) {
        snprintf(
            response,
            response_cap,
            "%s",
            mock->constants_json != NULL ? mock->constants_json
                                         : "{\"networkName\":\"Signum-TESTNET\",\"addressPrefix\":\"TS\"}"
        );
    } else if (strcmp(request, "getAccount") == 0) {
        snprintf(
            response,
            response_cap,
            "{\"account\":\"%s\",\"accountRS\":\"S-WORKER\"}",
            mock->account_id != NULL ? mock->account_id : "42"
        );
    } else if (strcmp(request, "getAccountATs") == 0) {
        snprintf(
            response,
            response_cap,
            "%s",
            mock->ats_json != NULL ? mock->ats_json
                                   : "{\"ats\":[{\"name\":\"SignaAIEscrow\",\"atRS\":\"S-AT-ESCROW\"}]}"
        );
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
