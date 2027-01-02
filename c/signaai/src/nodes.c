#include "internal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(fm_error *err, fm_status code, const char *msg)
{
    if (err == NULL) {
        return;
    }
    err->code = code;
    snprintf(err->message, FM_ERRMSG_MAX, "%s", msg);
    err->message[FM_ERRMSG_MAX - 1] = '\0';
}

static const char *spec_str(const fm_value *spec, const char *key, const char *fallback)
{
    const char *v = fm_value_as_string(fm_value_map_get(spec, key));
    return v != NULL ? v : fallback;
}

static int64_t spec_i64(const fm_value *spec, const char *key, int64_t fallback)
{
    const fm_value *v = fm_value_map_get(spec, key);
    int64_t n = 0;
    const char *s;
    char *end = NULL;
    if (fm_value_as_int(v, &n)) {
        return n;
    }
    s = fm_value_as_string(v);
    if (s == NULL || s[0] == '\0') {
        return fallback;
    }
    n = strtoll(s, &end, 10);
    if (end == s || (end != NULL && *end != '\0')) {
        return fallback;
    }
    return n;
}

static void spec_amount(const fm_value *spec, char *out, size_t cap)
{
    const fm_value *v = fm_value_map_get(spec, "amount");
    const char *s = fm_value_as_string(v);
    int64_t n = 0;
    double f = 0;
    if (s != NULL && s[0] != '\0') {
        snprintf(out, cap, "%s", s);
        return;
    }
    if (fm_value_as_int(v, &n)) {
        snprintf(out, cap, "%lld", (long long)n);
        return;
    }
    if (fm_value_as_float(v, &f)) {
        snprintf(out, cap, "%.8f", f);
        return;
    }
    snprintf(out, cap, "1");
}

static const fm_signaai_node_cfg *cfg_of(fm_node *node, void *user)
{
    return fm_signaai_node_cfg_of((fm_signaai *)user, node);
}

static fm_status store_str(fm_store *shared, const char *key, const char *value, fm_error *err)
{
    fm_value *v = fm_value_string(value != NULL ? value : "");
    if (v == NULL) {
        set_err(err, FM_ERR_NO_MEMORY, "out of memory writing store");
        return FM_ERR_NO_MEMORY;
    }
    return fm_store_set(shared, key, v, err);
}

static fm_status store_i64(fm_store *shared, const char *key, int64_t value, fm_error *err)
{
    fm_value *v = fm_value_int(value);
    if (v == NULL) {
        set_err(err, FM_ERR_NO_MEMORY, "out of memory writing store");
        return FM_ERR_NO_MEMORY;
    }
    return fm_store_set(shared, key, v, err);
}

static fm_status send_text_message(
    fm_signaai *client,
    const char *recipient,
    const char *message,
    int worker,
    char *tx_out,
    size_t tx_cap,
    fm_error *err
)
{
    char form[4096];
    char fee[32];
    size_t used = 0;
    const char *pubkey = worker ? fm_signaai_worker_public_key(client) : fm_signaai_public_key(client);
    snprintf(fee, sizeof(fee), "%lld", (long long)fm_signaai_fee_message(message));
    if (fm_signaai_form_add(form, sizeof(form), &used, "requestType", "sendMessage", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "recipient", recipient, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "message", message, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "messageIsText", "true", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "feeNQT", fee, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "deadline", "1440", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "publicKey", pubkey, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_LIMIT;
    }
    return fm_signaai_sign_broadcast(client, form, worker, tx_out, tx_cap, err);
}

static fm_status send_money(
    fm_signaai *client,
    const char *recipient,
    int64_t amount_nqt,
    const char *message,
    int message_is_text,
    int worker,
    char *tx_out,
    size_t tx_cap,
    fm_error *err
)
{
    char form[4096];
    char amount[32];
    char fee[32];
    size_t used = 0;
    const char *pubkey = worker ? fm_signaai_worker_public_key(client) : fm_signaai_public_key(client);
    int64_t fee_nqt = message != NULL ? fm_signaai_fee_message(message) : FM_SIGNAAI_FEE_STANDARD;
    snprintf(amount, sizeof(amount), "%lld", (long long)amount_nqt);
    snprintf(fee, sizeof(fee), "%lld", (long long)fee_nqt);
    if (fm_signaai_form_add(form, sizeof(form), &used, "requestType", "sendMoney", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "recipient", recipient, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "amountNQT", amount, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "feeNQT", fee, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "deadline", "1440", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "publicKey", pubkey, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_LIMIT;
    }
    if (message != NULL) {
        if (fm_signaai_form_add(form, sizeof(form), &used, "message", message, err) != FM_OK ||
            fm_signaai_form_add(form, sizeof(form), &used, "messageIsText", message_is_text ? "true" : "false", err) != FM_OK) {
            return err != NULL ? err->code : FM_ERR_LIMIT;
        }
    }
    return fm_signaai_sign_broadcast(client, form, worker, tx_out, tx_cap, err);
}

static fm_status copy_store_prep(fm_node *node, void *user, fm_store *shared, fm_value **prep_out, fm_error *err)
{
    (void)node;
    (void)user;
    return fm_store_to_value(shared, prep_out, err);
}

static fm_status empty_fallback(
    fm_node *node,
    void *user,
    const fm_value *prep_res,
    const fm_error *exec_err,
    fm_value **exec_out,
    fm_error *err
)
{
    (void)node;
    (void)user;
    (void)prep_res;
    (void)exec_err;
    (void)err;
    *exec_out = NULL;
    return FM_OK;
}

static fm_status stamp_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    fm_signaai *client = (fm_signaai *)user;
    const fm_signaai_node_cfg *cfg = cfg_of(node, user);
    const char *content_key = cfg != NULL ? cfg->content_key : "answer";
    const char *content = fm_value_as_string(fm_value_map_get(prep_res, content_key));
    const char *sources = fm_value_as_string(fm_value_map_get(prep_res, "sources"));
    fm_signaai_hashes hashes;
    char message[FM_SIGNAAI_MSG_MAX];
    char tx[80];
    if (content == NULL) {
        set_err(err, FM_ERR_NOT_FOUND, "stamp content is missing from the store");
        return FM_ERR_NOT_FOUND;
    }
    if (sources == NULL) {
        sources = cfg != NULL ? cfg->sources : "";
    }
    if (fm_signaai_hash_content(content, sources, &hashes, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (fm_signaai_build_sigproof(
            hashes.content_hash,
            hashes.sources_hash,
            cfg != NULL ? cfg->label : "",
            message,
            sizeof(message),
            err
        ) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (send_text_message(client, fm_signaai_account(client), message, 0, tx, sizeof(tx), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    *exec_out = fm_value_map();
    if (*exec_out == NULL) {
        set_err(err, FM_ERR_NO_MEMORY, "out of memory stamping");
        return FM_ERR_NO_MEMORY;
    }
    if (fm_value_map_set(*exec_out, "tx", fm_value_string(tx), err) != FM_OK ||
        fm_value_map_set(*exec_out, "hash", fm_value_string(hashes.content_hash), err) != FM_OK ||
        fm_value_map_set(*exec_out, "sources_hash", fm_value_string(hashes.sources_hash), err) != FM_OK) {
        fm_value_destroy(*exec_out);
        *exec_out = NULL;
        return err != NULL ? err->code : FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status stamp_post(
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
    (void)node;
    (void)user;
    (void)prep_res;
    if (exec_res == NULL) {
        snprintf(action, action_cap, "FAIL");
        return FM_OK;
    }
    if (store_str(shared, "signaai_stamp_tx", fm_value_as_string(fm_value_map_get(exec_res, "tx")), err) != FM_OK ||
        store_str(shared, "signaai_content_hash", fm_value_as_string(fm_value_map_get(exec_res, "hash")), err) != FM_OK ||
        store_str(shared, "signaai_sources_hash", fm_value_as_string(fm_value_map_get(exec_res, "sources_hash")), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    snprintf(action, action_cap, "SUCCESS");
    return FM_OK;
}

static int64_t deadline_blocks(int64_t minutes)
{
    int64_t blocks;
    if (minutes < 1) {
        minutes = 1;
    }
    blocks = (minutes + 3) / 4;
    return blocks < 1 ? 1 : blocks;
}

static fm_status create_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    fm_signaai *client = (fm_signaai *)user;
    fm_value *status = NULL;
    fm_value *account = NULL;
    fm_value *ats = NULL;
    fm_signaai_escrow *slot;
    char query[1024];
    char form[8192];
    char data_hex[FM_SIGNAAI_AT_DATA_HEX];
    char preimage[FM_SIGNAAI_PREIMAGE_HEX];
    char escrow_id[17];
    char task_hash_full[FM_SIGNAAI_HASH_HEX];
    char task_hash[33];
    char create_msg[FM_SIGNAAI_MSG_MAX];
    char fund_msg[FM_SIGNAAI_MSG_MAX];
    char deploy_tx[80];
    char money_tx[80];
    char record_tx[80];
    char fund_msg_tx[80];
    char at_address[64];
    const fm_signaai_node_cfg *cfg = cfg_of(node, user);
    const char *task_key = cfg != NULL ? cfg->task_key : "prompt";
    const char *task = fm_value_as_string(fm_value_map_get(prep_res, task_key));
    const char *worker = cfg != NULL ? cfg->worker : "";
    const char *amount = cfg != NULL ? cfg->amount : "1";
    int64_t current_block = 0;
    uint64_t worker_id = 0;
    int64_t amount_nqt = 0;
    int64_t deadline_block;
    size_t used = 0;
    size_t i;
    if (task == NULL) {
        task = "";
    }
    if (worker[0] == '\0') {
        worker = fm_signaai_worker_account(client);
    }
    if (worker == NULL || worker[0] == '\0') {
        set_err(err, FM_ERR_CONFIG, "escrow worker address is required");
        return FM_ERR_CONFIG;
    }
    if (fm_signaai_nqt_from_signa(amount, &amount_nqt, err) != FM_OK || amount_nqt <= 0) {
        if (err != NULL && err->code == FM_OK) {
            set_err(err, FM_ERR_INVALID_ARG, "escrow amount must be greater than zero");
        }
        return err != NULL && err->code != FM_OK ? err->code : FM_ERR_INVALID_ARG;
    }
    if (fm_signaai_form_add(query, sizeof(query), &used, "requestType", "getBlockchainStatus", err) != FM_OK) {
        return FM_ERR_LIMIT;
    }
    if (fm_signaai_http_call(client, "GET", query, 0, &status, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    fm_signaai_json_i64(status, "numberOfBlocks", &current_block);
    fm_value_destroy(status);
    used = 0;
    if (fm_signaai_form_add(query, sizeof(query), &used, "requestType", "getAccount", err) != FM_OK ||
        fm_signaai_form_add(query, sizeof(query), &used, "account", worker, err) != FM_OK) {
        return FM_ERR_LIMIT;
    }
    if (fm_signaai_http_call(client, "GET", query, 0, &account, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (!fm_signaai_json_u64(account, "account", &worker_id)) {
        fm_value_destroy(account);
        set_err(err, FM_ERR_EXEC, "worker account id missing");
        return FM_ERR_EXEC;
    }
    fm_value_destroy(account);
    slot = fm_signaai_alloc_escrow(client);
    if (slot == NULL) {
        set_err(err, FM_ERR_LIMIT, "too many live escrows");
        return FM_ERR_LIMIT;
    }
    if (fm_signaai_make_preimage(client, preimage, err) != FM_OK) {
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    deadline_block = current_block + deadline_blocks(cfg != NULL ? cfg->deadline_minutes : 1440);
    if (fm_signaai_at_data_field(preimage, (int64_t)worker_id, deadline_block, data_hex, err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    used = 0;
    if (fm_signaai_form_add(form, sizeof(form), &used, "requestType", "createATProgram", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "name", "SignaAIEscrow", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "description", "SignaAI agent task escrow - hash preimage release", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "code", fm_signaai_at_code_hex(), err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "data", data_hex, err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "dpages", "1", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "cspages", "1", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "uspages", "1", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "minActivationAmountNQT", "100000000", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "feeNQT", "50000000", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "deadline", "1440", err) != FM_OK ||
        fm_signaai_form_add(form, sizeof(form), &used, "publicKey", fm_signaai_public_key(client), err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_LIMIT;
    }
    if (fm_signaai_sign_broadcast(client, form, 0, deploy_tx, sizeof(deploy_tx), err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    used = 0;
    at_address[0] = '\0';
    if (fm_signaai_form_add(query, sizeof(query), &used, "requestType", "getAccountATs", err) != FM_OK ||
        fm_signaai_form_add(query, sizeof(query), &used, "account", fm_signaai_account(client), err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return FM_ERR_LIMIT;
    }
    if (fm_signaai_http_call(client, "GET", query, 0, &ats, err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    {
        const fm_value *list = fm_value_map_get(ats, "ats");
        const char *first_match = NULL;
        if (list != NULL && fm_value_kind_of(list) == FM_LIST) {
            for (i = 0; i < fm_value_list_len(list); i++) {
                const fm_value *at = fm_value_list_get(list, i);
                const char *name = fm_signaai_json_str(at, "name");
                const char *at_rs = fm_signaai_json_str(at, "atRS");
                const char *at_id = fm_signaai_json_str(at, "at");
                if (name != NULL && strcmp(name, "SignaAIEscrow") == 0 && at_rs != NULL) {
                    if (at_id != NULL && strcmp(at_id, deploy_tx) == 0) {
                        snprintf(at_address, sizeof(at_address), "%s", at_rs);
                        break;
                    }
                    if (first_match == NULL) {
                        first_match = at_rs;
                    }
                }
            }
        }
        if (at_address[0] == '\0' && first_match != NULL) {
            snprintf(at_address, sizeof(at_address), "%s", first_match);
        }
    }
    fm_value_destroy(ats);
    if (at_address[0] == '\0') {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        set_err(err, FM_ERR_EXEC, "deployed AT address not found");
        return FM_ERR_EXEC;
    }
    if (send_money(client, at_address, amount_nqt, NULL, 1, 0, money_tx, sizeof(money_tx), err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (fm_signaai_random_hex(escrow_id, 8, err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    fm_signaai_sha256_hex(task, strlen(task), task_hash_full);
    memcpy(task_hash, task_hash_full, 32);
    task_hash[32] = '\0';
    if (fm_signaai_build_escrow_create(
            escrow_id,
            worker,
            amount_nqt,
            task_hash,
            deadline_block,
            at_address,
            NULL,
            create_msg,
            sizeof(create_msg),
            err
        ) != FM_OK ||
        fm_signaai_build_escrow_fund(escrow_id, fund_msg, sizeof(fund_msg), err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (send_text_message(client, fm_signaai_account(client), create_msg, 0, record_tx, sizeof(record_tx), err) != FM_OK ||
        send_text_message(client, at_address, fund_msg, 0, fund_msg_tx, sizeof(fund_msg_tx), err) != FM_OK) {
        memset(preimage, 0, sizeof(preimage));
        fm_signaai_free_escrow(slot);
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    fm_signaai_escrow_fill(
        slot,
        escrow_id,
        preimage,
        at_address,
        worker,
        fm_signaai_account(client),
        amount_nqt,
        deadline_block
    );
    memset(preimage, 0, sizeof(preimage));
    *exec_out = fm_value_map();
    if (*exec_out == NULL) {
        set_err(err, FM_ERR_NO_MEMORY, "out of memory creating escrow result");
        return FM_ERR_NO_MEMORY;
    }
    if (fm_value_map_set(*exec_out, "escrow_id", fm_value_string(escrow_id), err) != FM_OK ||
        fm_value_map_set(*exec_out, "at_address", fm_value_string(at_address), err) != FM_OK ||
        fm_value_map_set(*exec_out, "deploy_tx", fm_value_string(deploy_tx), err) != FM_OK ||
        fm_value_map_set(*exec_out, "fund_tx", fm_value_string(money_tx), err) != FM_OK ||
        fm_value_map_set(*exec_out, "record_tx", fm_value_string(record_tx), err) != FM_OK ||
        fm_value_map_set(*exec_out, "deadline_block", fm_value_int(deadline_block), err) != FM_OK) {
        fm_value_destroy(*exec_out);
        *exec_out = NULL;
        return err != NULL ? err->code : FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status create_post(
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
    int64_t deadline = 0;
    (void)node;
    (void)user;
    (void)prep_res;
    if (exec_res == NULL) {
        snprintf(action, action_cap, "FAIL");
        return FM_OK;
    }
    fm_value_as_int(fm_value_map_get(exec_res, "deadline_block"), &deadline);
    if (store_str(shared, "signaai_escrow_id", fm_value_as_string(fm_value_map_get(exec_res, "escrow_id")), err) != FM_OK ||
        store_str(shared, "signaai_at_address", fm_value_as_string(fm_value_map_get(exec_res, "at_address")), err) != FM_OK ||
        store_str(shared, "signaai_deploy_tx", fm_value_as_string(fm_value_map_get(exec_res, "deploy_tx")), err) != FM_OK ||
        store_str(shared, "signaai_fund_tx", fm_value_as_string(fm_value_map_get(exec_res, "fund_tx")), err) != FM_OK ||
        store_i64(shared, "signaai_deadline_block", deadline, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    snprintf(action, action_cap, "SUCCESS");
    return FM_OK;
}

static fm_status release_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    fm_signaai *client = (fm_signaai *)user;
    const char *escrow_id = fm_value_as_string(fm_value_map_get(prep_res, "signaai_escrow_id"));
    const char *result_hash = fm_value_as_string(fm_value_map_get(prep_res, "signaai_content_hash"));
    const char *proof_tx = fm_value_as_string(fm_value_map_get(prep_res, "signaai_stamp_tx"));
    fm_signaai_escrow *slot;
    char padded[65];
    char submit_msg[FM_SIGNAAI_MSG_MAX];
    char release_msg[FM_SIGNAAI_MSG_MAX];
    char submit_tx[80];
    char release_tx[80];
    const char *preimage;
    size_t n;
    (void)node;
    if (escrow_id == NULL) {
        set_err(err, FM_ERR_NOT_FOUND, "escrow id missing from store");
        return FM_ERR_NOT_FOUND;
    }
    slot = fm_signaai_find_escrow(client, escrow_id);
    if (slot == NULL) {
        set_err(err, FM_ERR_NOT_FOUND, "escrow preimage is not held by this client");
        return FM_ERR_NOT_FOUND;
    }
    preimage = fm_signaai_escrow_preimage(slot);
    n = preimage != NULL ? strlen(preimage) : 0;
    if (n != 64) {
        set_err(err, FM_ERR_EXEC, "escrow preimage is not available");
        return FM_ERR_EXEC;
    }
    memset(padded, '0', 64);
    padded[64] = '\0';
    memcpy(padded, preimage, n < 64 ? n : 64);
    if (send_money(
            client,
            fm_signaai_escrow_at(slot),
            FM_SIGNAAI_AT_MIN_ACTIVATION_NQT,
            padded,
            0,
            1,
            submit_tx,
            sizeof(submit_tx),
            err
        ) != FM_OK) {
        memset(padded, 0, sizeof(padded));
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    memset(padded, 0, sizeof(padded));
    if (result_hash == NULL) {
        result_hash = "";
    }
    if (fm_signaai_build_escrow_submit(escrow_id, result_hash, proof_tx, submit_msg, sizeof(submit_msg), err) != FM_OK ||
        fm_signaai_build_escrow_release(escrow_id, fm_signaai_escrow_worker(slot), release_msg, sizeof(release_msg), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (send_text_message(client, fm_signaai_escrow_at(slot), submit_msg, 1, submit_tx, sizeof(submit_tx), err) != FM_OK ||
        send_text_message(client, fm_signaai_account(client), release_msg, 0, release_tx, sizeof(release_tx), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    fm_signaai_free_escrow(slot);
    *exec_out = fm_value_map();
    if (*exec_out == NULL ||
        fm_value_map_set(*exec_out, "release_tx", fm_value_string(release_tx), err) != FM_OK) {
        fm_value_destroy(*exec_out);
        *exec_out = NULL;
        return FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status release_post(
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
    (void)node;
    (void)user;
    (void)prep_res;
    if (exec_res == NULL) {
        snprintf(action, action_cap, "FAIL");
        return FM_OK;
    }
    if (store_str(shared, "signaai_release_tx", fm_value_as_string(fm_value_map_get(exec_res, "release_tx")), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    snprintf(action, action_cap, "SUCCESS");
    return FM_OK;
}

static fm_status refund_exec(fm_node *node, void *user, const fm_value *prep_res, fm_value **exec_out, fm_error *err)
{
    fm_signaai *client = (fm_signaai *)user;
    const char *escrow_id = fm_value_as_string(fm_value_map_get(prep_res, "signaai_escrow_id"));
    const fm_signaai_node_cfg *cfg = cfg_of(node, user);
    const char *reason = cfg != NULL ? cfg->reason : "rejected";
    fm_signaai_escrow *slot;
    char reason_hash[FM_SIGNAAI_HASH_HEX];
    char open_msg[FM_SIGNAAI_MSG_MAX];
    char refund_msg[FM_SIGNAAI_MSG_MAX];
    char open_tx[80];
    char refund_tx[80];
    const char *payer;
    if (escrow_id == NULL) {
        escrow_id = "none";
    }
    slot = strcmp(escrow_id, "none") == 0 ? NULL : fm_signaai_find_escrow(client, escrow_id);
    payer = slot != NULL ? fm_signaai_escrow_payer(slot) : fm_signaai_account(client);
    fm_signaai_sha256_hex(reason, strlen(reason), reason_hash);
    if (fm_signaai_build_arbit_open(escrow_id, payer, reason_hash, open_msg, sizeof(open_msg), err) != FM_OK ||
        fm_signaai_build_escrow_refund(escrow_id, payer, refund_msg, sizeof(refund_msg), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (send_text_message(client, payer, open_msg, 0, open_tx, sizeof(open_tx), err) != FM_OK ||
        send_text_message(client, payer, refund_msg, 0, refund_tx, sizeof(refund_tx), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    if (slot != NULL) {
        fm_signaai_free_escrow(slot);
    }
    *exec_out = fm_value_map();
    if (*exec_out == NULL ||
        fm_value_map_set(*exec_out, "refund_tx", fm_value_string(refund_tx), err) != FM_OK ||
        fm_value_map_set(*exec_out, "dispute_tx", fm_value_string(open_tx), err) != FM_OK) {
        fm_value_destroy(*exec_out);
        *exec_out = NULL;
        return FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status refund_post(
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
    (void)node;
    (void)user;
    (void)prep_res;
    if (exec_res == NULL) {
        snprintf(action, action_cap, "FAIL");
        return FM_OK;
    }
    if (store_str(shared, "signaai_refund_tx", fm_value_as_string(fm_value_map_get(exec_res, "refund_tx")), err) != FM_OK ||
        store_str(shared, "signaai_dispute_tx", fm_value_as_string(fm_value_map_get(exec_res, "dispute_tx")), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    snprintf(action, action_cap, "SUCCESS");
    return FM_OK;
}

static void copy_cap(char *dst, size_t cap, const char *src)
{
    snprintf(dst, cap, "%s", src != NULL ? src : "");
}

static fm_status apply_spec(fm_signaai *client, fm_node *node, const fm_value *spec, fm_error *err)
{
    fm_signaai_node_cfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    copy_cap(cfg.content_key, sizeof(cfg.content_key), spec_str(spec, "content_key", "answer"));
    copy_cap(cfg.sources, sizeof(cfg.sources), spec_str(spec, "sources", ""));
    copy_cap(cfg.label, sizeof(cfg.label), spec_str(spec, "label", ""));
    copy_cap(cfg.worker, sizeof(cfg.worker), spec_str(spec, "worker", ""));
    copy_cap(cfg.task_key, sizeof(cfg.task_key), spec_str(spec, "task_key", "prompt"));
    copy_cap(cfg.reason, sizeof(cfg.reason), spec_str(spec, "reason", "rejected"));
    cfg.deadline_minutes = spec_i64(spec, "deadline_minutes", 1440);
    spec_amount(spec, cfg.amount, sizeof(cfg.amount));
    return fm_signaai_bind_node(client, node, &cfg, err);
}

static fm_node *make_typed(fm_node_ops *ops, void *user, const fm_value *spec, fm_error *err)
{
    fm_node *node = fm_node_create(ops, user, 1, 0, err);
    if (node == NULL) {
        return NULL;
    }
    if (apply_spec((fm_signaai *)user, node, spec, err) != FM_OK) {
        fm_node_destroy(node);
        return NULL;
    }
    return node;
}

static fm_node *stamp_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops;
    ops.prep = copy_store_prep;
    ops.exec = stamp_exec;
    ops.post = stamp_post;
    ops.fallback = empty_fallback;
    return make_typed(&ops, user, spec, err);
}

static fm_node *create_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops;
    ops.prep = copy_store_prep;
    ops.exec = create_exec;
    ops.post = create_post;
    ops.fallback = empty_fallback;
    return make_typed(&ops, user, spec, err);
}

static fm_node *release_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops;
    ops.prep = copy_store_prep;
    ops.exec = release_exec;
    ops.post = release_post;
    ops.fallback = empty_fallback;
    return make_typed(&ops, user, spec, err);
}

static fm_node *refund_factory(void *user, const fm_value *spec, fm_error *err)
{
    fm_node_ops ops;
    ops.prep = copy_store_prep;
    ops.exec = refund_exec;
    ops.post = refund_post;
    ops.fallback = empty_fallback;
    return make_typed(&ops, user, spec, err);
}

fm_status fm_signaai_register(fm_registry *registry, fm_signaai *client, fm_error *err)
{
    if (registry == NULL || client == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "registry and SignaAI client are required");
        return FM_ERR_INVALID_ARG;
    }
    if (fm_registry_register(registry, "SignaAIStamp", stamp_factory, client, err) != FM_OK ||
        fm_registry_register(registry, "SignaAIEscrowCreate", create_factory, client, err) != FM_OK ||
        fm_registry_register(registry, "SignaAIEscrowRelease", release_factory, client, err) != FM_OK ||
        fm_registry_register(registry, "SignaAIEscrowRefund", refund_factory, client, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_EXEC;
    }
    return FM_OK;
}
