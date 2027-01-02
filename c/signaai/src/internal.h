#ifndef FLOWMATIC_SIGNAAI_INTERNAL_H
#define FLOWMATIC_SIGNAAI_INTERNAL_H

#include "flowmatic/signaai.h"

#include <stdint.h>

typedef struct fm_signaai_escrow fm_signaai_escrow;

typedef struct fm_signaai_node_cfg {
    char content_key[64];
    char sources[256];
    char label[64];
    char worker[64];
    char amount[32];
    char task_key[64];
    char reason[128];
    int64_t deadline_minutes;
} fm_signaai_node_cfg;

fm_status fm_signaai_bind_node(fm_signaai *client, fm_node *node, const fm_signaai_node_cfg *cfg, fm_error *err);
const fm_signaai_node_cfg *fm_signaai_node_cfg_of(fm_signaai *client, fm_node *node);

fm_status fm_signaai_http_call(
    fm_signaai *client,
    const char *method,
    const char *query_or_body,
    int is_post,
    fm_value **out,
    fm_error *err
);
fm_signaai_escrow *fm_signaai_find_escrow(fm_signaai *client, const char *escrow_id);
fm_signaai_escrow *fm_signaai_alloc_escrow(fm_signaai *client);
const char *fm_signaai_account(const fm_signaai *client);
const char *fm_signaai_public_key(const fm_signaai *client);
const char *fm_signaai_worker_account(const fm_signaai *client);
const char *fm_signaai_worker_public_key(const fm_signaai *client);
fm_status fm_signaai_make_preimage(fm_signaai *client, char out[FM_SIGNAAI_PREIMAGE_HEX], fm_error *err);
fm_status fm_signaai_random_hex(char *out, size_t nbytes, fm_error *err);
fm_status fm_signaai_sign_broadcast(
    fm_signaai *client,
    const char *form,
    int worker,
    char *tx_out,
    size_t tx_cap,
    fm_error *err
);
int fm_signaai_json_i64(const fm_value *obj, const char *key, int64_t *out);
int fm_signaai_json_u64(const fm_value *obj, const char *key, uint64_t *out);
const char *fm_signaai_json_str(const fm_value *obj, const char *key);
int fm_signaai_json_truthy(const fm_value *obj, const char *key);
fm_status fm_signaai_form_add(char *out, size_t cap, size_t *used, const char *key, const char *value, fm_error *err);

const char *fm_signaai_escrow_id(const fm_signaai_escrow *escrow);
const char *fm_signaai_escrow_preimage(const fm_signaai_escrow *escrow);
const char *fm_signaai_escrow_at(const fm_signaai_escrow *escrow);
const char *fm_signaai_escrow_worker(const fm_signaai_escrow *escrow);
const char *fm_signaai_escrow_payer(const fm_signaai_escrow *escrow);
void fm_signaai_escrow_fill(
    fm_signaai_escrow *escrow,
    const char *escrow_id,
    const char *preimage_hex,
    const char *at_address,
    const char *worker,
    const char *payer,
    int64_t amount_nqt,
    int64_t deadline_block
);
void fm_signaai_escrow_clear_preimage(fm_signaai_escrow *escrow);
void fm_signaai_free_escrow(fm_signaai_escrow *escrow);

#endif
