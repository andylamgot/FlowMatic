#include "flowmatic/signaai.h"
#include "sha256.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char AT_CODE_HEX[] =
    "320b033504011100000012fb0000003033040307000000350001080000001e08000000072835070307000000"
    "320a033504010a0000003506030900000012470000001a1000000033100108000000320903322301331601"
    "000000003317010100000033180102000000331901030000003505020b000000100b000000110b0000001e"
    "0b0000000b1a9700000033160104000000320304133500030b000000100b000000110c000000030d000000"
    "200c000000060000000f040d000000100d000000110b0000001e0b0000000b1afa0000003500040b000000"
    "100b0000001011000000110b000000110c0000003316010b0000003302040c000000133500030b000000"
    "100b000000110b0000003706040d0000000b00000005000000100d000000110600000013";

static void set_err(fm_error *err, fm_status code, const char *msg)
{
    if (err == NULL) {
        return;
    }
    err->code = code;
    snprintf(err->message, FM_ERRMSG_MAX, "%s", msg);
    err->message[FM_ERRMSG_MAX - 1] = '\0';
}

static void hex_encode(const uint8_t *in, size_t n, char *out)
{
    static const char *digits = "0123456789abcdef";
    size_t i;
    for (i = 0; i < n; i++) {
        out[i * 2] = digits[(in[i] >> 4) & 0x0f];
        out[i * 2 + 1] = digits[in[i] & 0x0f];
    }
    out[n * 2] = '\0';
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static int hex_decode(const char *hex, uint8_t *out, size_t out_len)
{
    size_t i;
    if (hex == NULL || strlen(hex) != out_len * 2) {
        return 0;
    }
    for (i = 0; i < out_len; i++) {
        int hi = hex_nibble(hex[i * 2]);
        int lo = hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return 0;
        }
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return 1;
}

void fm_signaai_sha256_hex(const void *data, size_t len, char out[FM_SIGNAAI_HASH_HEX])
{
    uint8_t digest[32];
    fm_sha256(data, len, digest);
    hex_encode(digest, 32, out);
}

static int append_source(char ***items, size_t *len, size_t *cap, const char *start, size_t n)
{
    char *copy;
    char **grown;
    while (n > 0 && isspace((unsigned char)start[0])) {
        start += 1;
        n -= 1;
    }
    while (n > 0 && isspace((unsigned char)start[n - 1])) {
        n -= 1;
    }
    if (n == 0) {
        return 1;
    }
    if (*len == *cap) {
        size_t next = *cap == 0 ? 4 : *cap * 2;
        grown = (char **)realloc(*items, next * sizeof(char *));
        if (grown == NULL) {
            return 0;
        }
        *items = grown;
        *cap = next;
    }
    copy = (char *)malloc(n + 1);
    if (copy == NULL) {
        return 0;
    }
    memcpy(copy, start, n);
    copy[n] = '\0';
    (*items)[*len] = copy;
    *len += 1;
    return 1;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

fm_status fm_signaai_hash_content(
    const char *content,
    const char *sources,
    fm_signaai_hashes *out,
    fm_error *err
)
{
    char **items = NULL;
    size_t len = 0;
    size_t cap = 0;
    size_t i;
    size_t joined_len = 0;
    char *joined = NULL;
    const char *p;
    const char *start;
    fm_sha256_ctx ctx;
    uint8_t digest[32];
    if (out == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "hash output is NULL");
        return FM_ERR_INVALID_ARG;
    }
    if (content == NULL) {
        content = "";
    }
    fm_signaai_sha256_hex(content, strlen(content), out->content_hash);
    if (sources != NULL && sources[0] != '\0') {
        start = sources;
        for (p = sources;; p++) {
            if (*p == ',' || *p == '\0') {
                if (!append_source(&items, &len, &cap, start, (size_t)(p - start))) {
                    for (i = 0; i < len; i++) {
                        free(items[i]);
                    }
                    free(items);
                    set_err(err, FM_ERR_NO_MEMORY, "out of memory hashing sources");
                    return FM_ERR_NO_MEMORY;
                }
                if (*p == '\0') {
                    break;
                }
                start = p + 1;
            }
        }
    }
    if (len > 1) {
        qsort(items, len, sizeof(char *), cmp_str);
    }
    for (i = 0; i < len; i++) {
        joined_len += strlen(items[i]);
        if (i + 1 < len) {
            joined_len += 1;
        }
    }
    joined = (char *)malloc(joined_len + 1);
    if (joined == NULL) {
        for (i = 0; i < len; i++) {
            free(items[i]);
        }
        free(items);
        set_err(err, FM_ERR_NO_MEMORY, "out of memory hashing sources");
        return FM_ERR_NO_MEMORY;
    }
    joined[0] = '\0';
    for (i = 0; i < len; i++) {
        if (i > 0) {
            strcat(joined, "|");
        }
        strcat(joined, items[i]);
        free(items[i]);
    }
    free(items);
    fm_signaai_sha256_hex(joined, joined_len, out->sources_hash);
    fm_sha256_init(&ctx);
    fm_sha256_update(&ctx, content, strlen(content));
    fm_sha256_update(&ctx, joined, joined_len);
    fm_sha256_final(&ctx, digest);
    hex_encode(digest, 32, out->combined_hash);
    free(joined);
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

fm_status fm_signaai_sanitize_label(const char *label, char *out, size_t cap, fm_error *err)
{
    size_t i;
    size_t n;
    if (out == NULL || cap == 0) {
        set_err(err, FM_ERR_INVALID_ARG, "label output is NULL");
        return FM_ERR_INVALID_ARG;
    }
    if (label == NULL) {
        label = "";
    }
    n = strlen(label);
    if (n > 40) {
        n = 40;
    }
    if (n + 1 > cap) {
        set_err(err, FM_ERR_LIMIT, "label buffer too small");
        return FM_ERR_LIMIT;
    }
    for (i = 0; i < n; i++) {
        out[i] = label[i] == ':' ? '-' : label[i];
    }
    out[n] = '\0';
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

static fm_status copy_msg(char *out, size_t cap, const char *msg, fm_error *err)
{
    size_t n;
    if (out == NULL || cap == 0 || msg == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "message output is NULL");
        return FM_ERR_INVALID_ARG;
    }
    n = strlen(msg);
    if (n + 1 > cap) {
        set_err(err, FM_ERR_LIMIT, "message buffer too small");
        return FM_ERR_LIMIT;
    }
    memcpy(out, msg, n + 1);
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

fm_status fm_signaai_build_sigproof(
    const char *content_hash,
    const char *sources_hash,
    const char *label,
    char *out,
    size_t cap,
    fm_error *err
)
{
    char clean[41];
    char msg[FM_SIGNAAI_MSG_MAX];
    if (content_hash == NULL) {
        content_hash = "";
    }
    if (sources_hash == NULL) {
        sources_hash = "";
    }
    if (fm_signaai_sanitize_label(label, clean, sizeof(clean), err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_INVALID_ARG;
    }
    snprintf(msg, sizeof(msg), "SIGPROOF:v1:%s:%s:%s", content_hash, sources_hash, clean);
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_build_escrow_create(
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
)
{
    char msg[FM_SIGNAAI_MSG_MAX];
    if (escrow_id == NULL || worker == NULL || task_hash == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "escrow create fields are required");
        return FM_ERR_INVALID_ARG;
    }
    if (operator_addr == NULL) {
        operator_addr = "";
    }
    if (task_description != NULL && task_description[0] != '\0') {
        snprintf(
            msg,
            sizeof(msg),
            "ESCROW:CREATE:%s:%s:%lld:%s:%lld:%s:%s",
            escrow_id,
            worker,
            (long long)amount_nqt,
            task_hash,
            (long long)deadline_block,
            operator_addr,
            task_description
        );
    } else if (operator_addr[0] != '\0') {
        snprintf(
            msg,
            sizeof(msg),
            "ESCROW:CREATE:%s:%s:%lld:%s:%lld:%s",
            escrow_id,
            worker,
            (long long)amount_nqt,
            task_hash,
            (long long)deadline_block,
            operator_addr
        );
    } else {
        snprintf(
            msg,
            sizeof(msg),
            "ESCROW:CREATE:%s:%s:%lld:%s:%lld",
            escrow_id,
            worker,
            (long long)amount_nqt,
            task_hash,
            (long long)deadline_block
        );
    }
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_build_escrow_fund(const char *escrow_id, char *out, size_t cap, fm_error *err)
{
    char msg[FM_SIGNAAI_MSG_MAX];
    if (escrow_id == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "escrow id is required");
        return FM_ERR_INVALID_ARG;
    }
    snprintf(msg, sizeof(msg), "ESCROW:FUND:%s", escrow_id);
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_build_escrow_submit(
    const char *escrow_id,
    const char *result_hash,
    const char *proof_tx,
    char *out,
    size_t cap,
    fm_error *err
)
{
    char msg[FM_SIGNAAI_MSG_MAX];
    if (escrow_id == NULL || result_hash == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "escrow submit fields are required");
        return FM_ERR_INVALID_ARG;
    }
    if (proof_tx != NULL && proof_tx[0] != '\0') {
        snprintf(msg, sizeof(msg), "ESCROW:SUBMIT:%s:%s:%s", escrow_id, result_hash, proof_tx);
    } else {
        snprintf(msg, sizeof(msg), "ESCROW:SUBMIT:%s:%s", escrow_id, result_hash);
    }
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_build_escrow_release(
    const char *escrow_id,
    const char *worker,
    char *out,
    size_t cap,
    fm_error *err
)
{
    char msg[FM_SIGNAAI_MSG_MAX];
    if (escrow_id == NULL || worker == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "escrow release fields are required");
        return FM_ERR_INVALID_ARG;
    }
    snprintf(msg, sizeof(msg), "ESCROW:RELEASE:%s:%s", escrow_id, worker);
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_build_escrow_refund(
    const char *escrow_id,
    const char *payer,
    char *out,
    size_t cap,
    fm_error *err
)
{
    char msg[FM_SIGNAAI_MSG_MAX];
    if (escrow_id == NULL || payer == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "escrow refund fields are required");
        return FM_ERR_INVALID_ARG;
    }
    snprintf(msg, sizeof(msg), "ESCROW:REFUND:%s:%s", escrow_id, payer);
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_build_arbit_open(
    const char *escrow_id,
    const char *claimant,
    const char *reason_hash,
    char *out,
    size_t cap,
    fm_error *err
)
{
    char msg[FM_SIGNAAI_MSG_MAX];
    if (escrow_id == NULL || claimant == NULL || reason_hash == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "arbitration fields are required");
        return FM_ERR_INVALID_ARG;
    }
    snprintf(msg, sizeof(msg), "ARBIT_OPEN:%s:%s:%s", escrow_id, claimant, reason_hash);
    return copy_msg(out, cap, msg, err);
}

fm_status fm_signaai_nqt_from_signa(const char *amount, int64_t *nqt_out, fm_error *err)
{
    const char *p;
    int64_t whole = 0;
    int64_t frac = 0;
    int frac_digits = 0;
    int seen_digit = 0;
    if (amount == NULL || nqt_out == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "SIGNA amount is required");
        return FM_ERR_INVALID_ARG;
    }
    p = amount;
    while (*p == ' ' || *p == '\t') {
        p += 1;
    }
    if (*p == '-') {
        set_err(err, FM_ERR_INVALID_ARG, "SIGNA amount cannot be negative");
        return FM_ERR_INVALID_ARG;
    }
    if (*p == '+') {
        p += 1;
    }
    while (*p >= '0' && *p <= '9') {
        seen_digit = 1;
        if (whole > (INT64_MAX / 10)) {
            set_err(err, FM_ERR_LIMIT, "SIGNA amount overflow");
            return FM_ERR_LIMIT;
        }
        whole = whole * 10 + (*p - '0');
        p += 1;
    }
    if (*p == '.') {
        p += 1;
        while (*p >= '0' && *p <= '9') {
            seen_digit = 1;
            if (frac_digits < 8) {
                frac = frac * 10 + (*p - '0');
                frac_digits += 1;
            }
            p += 1;
        }
    }
    while (*p == ' ' || *p == '\t') {
        p += 1;
    }
    if (!seen_digit || *p != '\0') {
        set_err(err, FM_ERR_INVALID_ARG, "invalid SIGNA amount");
        return FM_ERR_INVALID_ARG;
    }
    while (frac_digits < 8) {
        frac *= 10;
        frac_digits += 1;
    }
    if (whole > (INT64_MAX - frac) / FM_SIGNAAI_NQT_PER_SIGNA) {
        set_err(err, FM_ERR_LIMIT, "SIGNA amount overflow");
        return FM_ERR_LIMIT;
    }
    *nqt_out = whole * FM_SIGNAAI_NQT_PER_SIGNA + frac;
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

fm_status fm_signaai_encode_long_le(int64_t value, char out[17], fm_error *err)
{
    uint64_t u = (uint64_t)value;
    uint8_t bytes[8];
    int i;
    if (out == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "encode output is NULL");
        return FM_ERR_INVALID_ARG;
    }
    for (i = 0; i < 8; i++) {
        bytes[i] = (uint8_t)(u & 0xffu);
        u >>= 8;
    }
    hex_encode(bytes, 8, out);
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

fm_status fm_signaai_at_data_field(
    const char *preimage_hex,
    int64_t worker_account_id,
    int64_t deadline_block,
    char out[FM_SIGNAAI_AT_DATA_HEX],
    fm_error *err
)
{
    uint8_t preimage[32];
    uint8_t digest[32];
    char part[17];
    int i;
    if (out == NULL || !hex_decode(preimage_hex, preimage, 32)) {
        set_err(err, FM_ERR_INVALID_ARG, "preimage must be 32-byte hex");
        return FM_ERR_INVALID_ARG;
    }
    fm_sha256(preimage, 32, digest);
    if (fm_signaai_encode_long_le(worker_account_id, part, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_INVALID_ARG;
    }
    memcpy(out, part, 16);
    if (fm_signaai_encode_long_le(deadline_block, part, err) != FM_OK) {
        return err != NULL ? err->code : FM_ERR_INVALID_ARG;
    }
    memcpy(out + 16, part, 16);
    for (i = 0; i < 4; i++) {
        hex_encode(digest + i * 8, 8, part);
        memcpy(out + 32 + i * 16, part, 16);
    }
    out[96] = '\0';
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

const char *fm_signaai_at_code_hex(void)
{
    return AT_CODE_HEX;
}

int64_t fm_signaai_fee_message(const char *message)
{
    size_t n = message != NULL ? strlen(message) : 0;
    int64_t chunks = (int64_t)((n + 1023u) / 1024u);
    int64_t fee;
    if (chunks < 1) {
        chunks = 1;
    }
    fee = chunks * 1000000LL;
    if (fee < FM_SIGNAAI_FEE_MESSAGE) {
        fee = FM_SIGNAAI_FEE_MESSAGE;
    }
    return fee;
}
