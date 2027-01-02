#ifndef FLOWMATIC_SIGNAAI_MOCK_H
#define FLOWMATIC_SIGNAAI_MOCK_H

#include "flowmatic/signaai.h"

typedef struct mock_signum {
    int calls;
    int fail_first;
    int broadcasts;
    int error_json_first;
    const char *error_json;
    const char *fail_host;
    const char *ats_json;
    const char *account_id;
    const char *constants_json;
    char last_message[FM_SIGNAAI_MSG_MAX];
    char last_request[64];
    char last_url[256];
    char last_recipient[80];
    char last_amount[32];
    char last_data[FM_SIGNAAI_AT_DATA_HEX];
    char funded_recipient[80];
    char messages[32][FM_SIGNAAI_MSG_MAX];
    char urls[64][256];
    int message_count;
    int url_count;
} mock_signum;

fm_status mock_http(
    void *user,
    const char *method,
    const char *url,
    const char *body,
    char *response,
    size_t response_cap,
    fm_error *err
);
fm_status mock_sign(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
);
fm_status mock_sign_empty(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
);
fm_status mock_sign_invalid(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
);
void mock_signum_init(mock_signum *mock);

#endif
