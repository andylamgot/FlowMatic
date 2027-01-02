#ifndef FLOWMATIC_SIGNAAI_H
#define FLOWMATIC_SIGNAAI_H

#include "flowmatic/flowmatic.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FM_SIGNAAI_NQT_PER_SIGNA 100000000LL
#define FM_SIGNAAI_FEE_STANDARD 2000000LL
#define FM_SIGNAAI_FEE_MESSAGE 5000000LL
#define FM_SIGNAAI_AT_MIN_ACTIVATION_NQT 100000000LL
#define FM_SIGNAAI_AT_DEPLOY_FEE_NQT 50000000LL
#define FM_SIGNAAI_TX_DEADLINE_MINUTES 1440
#define FM_SIGNAAI_HASH_HEX 65
#define FM_SIGNAAI_MSG_MAX 1024
#define FM_SIGNAAI_AT_DATA_HEX 97
#define FM_SIGNAAI_PREIMAGE_HEX 65

typedef struct fm_signaai fm_signaai;

typedef fm_status (*fm_signaai_http_fn)(
    void *user,
    const char *method,
    const char *url,
    const char *body,
    char *response,
    size_t response_cap,
    fm_error *err
);

typedef fm_status (*fm_signaai_sign_fn)(
    void *user,
    const char *unsigned_tx_hex,
    char *signed_tx_hex,
    size_t signed_tx_cap,
    fm_error *err
);

typedef struct fm_signaai_config {
    const char *network;
    int allow_mainnet;
    const char *const *nodes;
    size_t node_count;
    const char *account_rs;
    const char *public_key_hex;
    const char *worker_account_rs;
    const char *worker_public_key_hex;
    fm_signaai_http_fn http;
    void *http_user;
    fm_signaai_sign_fn sign;
    void *sign_user;
    fm_signaai_sign_fn worker_sign;
    void *worker_sign_user;
    const char *preimage_hex;
    size_t response_cap;
} fm_signaai_config;

typedef struct fm_signaai_hashes {
    char content_hash[FM_SIGNAAI_HASH_HEX];
    char sources_hash[FM_SIGNAAI_HASH_HEX];
    char combined_hash[FM_SIGNAAI_HASH_HEX];
} fm_signaai_hashes;

FM_API void fm_signaai_sha256_hex(const void *data, size_t len, char out[FM_SIGNAAI_HASH_HEX]);
FM_API fm_status fm_signaai_hash_content(
    const char *content,
    const char *sources,
    fm_signaai_hashes *out,
    fm_error *err
);
FM_API fm_status fm_signaai_sanitize_label(const char *label, char *out, size_t cap, fm_error *err);
FM_API fm_status fm_signaai_build_sigproof(
    const char *content_hash,
    const char *sources_hash,
    const char *label,
    char *out,
    size_t cap,
    fm_error *err
);
FM_API fm_status fm_signaai_build_escrow_create(
    const char *escrow_id,
    const char *worker,
    int64_t amount_nqt,
    const char *task_hash,
    int64_t deadline_block,
    const char *operator_addr,
    const char *task_description,
    char *out,
    size_t cap,
    fm_error *err
);
FM_API fm_status fm_signaai_build_escrow_fund(const char *escrow_id, char *out, size_t cap, fm_error *err);
FM_API fm_status fm_signaai_build_escrow_submit(
    const char *escrow_id,
    const char *result_hash,
    const char *proof_tx,
    char *out,
    size_t cap,
    fm_error *err
);
FM_API fm_status fm_signaai_build_escrow_release(
    const char *escrow_id,
    const char *worker,
    char *out,
    size_t cap,
    fm_error *err
);
FM_API fm_status fm_signaai_build_escrow_refund(
    const char *escrow_id,
    const char *payer,
    char *out,
    size_t cap,
    fm_error *err
);
FM_API fm_status fm_signaai_build_arbit_open(
    const char *escrow_id,
    const char *claimant,
    const char *reason_hash,
    char *out,
    size_t cap,
    fm_error *err
);
FM_API fm_status fm_signaai_nqt_from_signa(const char *amount, int64_t *nqt_out, fm_error *err);
FM_API fm_status fm_signaai_encode_long_le(int64_t value, char out[17], fm_error *err);
FM_API fm_status fm_signaai_at_data_field(
    const char *preimage_hex,
    int64_t worker_account_id,
    int64_t deadline_block,
    char out[FM_SIGNAAI_AT_DATA_HEX],
    fm_error *err
);
FM_API const char *fm_signaai_at_code_hex(void);
FM_API int64_t fm_signaai_fee_message(const char *message);

FM_API fm_signaai *fm_signaai_create(const fm_signaai_config *config, fm_error *err);
FM_API void fm_signaai_destroy(fm_signaai *client);
FM_API const char *fm_signaai_network(const fm_signaai *client);
FM_API fm_status fm_signaai_register(fm_registry *registry, fm_signaai *client, fm_error *err);

#ifdef __cplusplus
}
#endif

#endif
