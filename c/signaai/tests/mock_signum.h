#ifndef FLOWMATIC_SIGNAAI_MOCK_H
#define FLOWMATIC_SIGNAAI_MOCK_H

#include "flowmatic/signaai.h"

typedef struct mock_signum {
    int calls;
    int fail_first;
    int broadcasts;
    char last_message[FM_SIGNAAI_MSG_MAX];
    char last_request[64];
    char messages[32][FM_SIGNAAI_MSG_MAX];
    int message_count;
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
void mock_signum_init(mock_signum *mock);

#endif
