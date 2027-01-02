#include "internal.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#define FM_SIGNAAI_MAX_NODES 8
#define FM_SIGNAAI_ESCROWS 16
#define FM_SIGNAAI_NODE_CFGS 64
#define FM_SIGNAAI_DEFAULT_RESPONSE 65536

static const char *TESTNET_NODES[] = {
    "https://europe3.testnet.signum.network"
};
static const char *MAINNET_NODES[] = {
    "https://europe.signum.network",
    "https://us.signum.network",
    "https://brazil.signum.network"
};

typedef struct fm_signaai_escrow {
    int used;
    char escrow_id[17];
    char preimage_hex[FM_SIGNAAI_PREIMAGE_HEX];
    char at_address[64];
    char worker[64];
    char payer[64];
    int64_t amount_nqt;
    int64_t deadline_block;
} fm_signaai_escrow;

typedef struct fm_signaai_bound {
    fm_node *node;
    fm_signaai_node_cfg cfg;
} fm_signaai_bound;

struct fm_signaai {
    char network[16];
    int allow_mainnet;
    char nodes[FM_SIGNAAI_MAX_NODES][128];
    unsigned char node_net[FM_SIGNAAI_MAX_NODES];
    size_t node_count;
    size_t active_node;
    char account_rs[64];
    char public_key_hex[80];
    char worker_account_rs[64];
    char worker_public_key_hex[80];
    fm_signaai_http_fn http;
    void *http_user;
    fm_signaai_sign_fn sign;
    void *sign_user;
    fm_signaai_sign_fn worker_sign;
    void *worker_sign_user;
    char injected_preimage[FM_SIGNAAI_PREIMAGE_HEX];
    size_t response_cap;
    fm_signaai_escrow escrows[FM_SIGNAAI_ESCROWS];
    fm_signaai_bound cfgs[FM_SIGNAAI_NODE_CFGS];
    size_t cfg_count;
};

static void set_err(fm_error *err, fm_status code, const char *msg)
{
    if (err == NULL) {
        return;
    }
    err->code = code;
    snprintf(err->message, FM_ERRMSG_MAX, "%s", msg);
    err->message[FM_ERRMSG_MAX - 1] = '\0';
}

static int copy_field(char *dst, size_t cap, const char *src)
{
    if (src == NULL) {
        dst[0] = '\0';
        return 1;
    }
    if (strlen(src) + 1 > cap) {
        return 0;
    }
    memcpy(dst, src, strlen(src) + 1);
    return 1;
}

static int is_unreserved(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '.' || c == '~';
}

static fm_status url_encode_append(char *out, size_t cap, size_t *used, const char *value, fm_error *err)
{
    static const char *digits = "0123456789ABCDEF";
    size_t i;
    if (value == NULL) {
        value = "";
    }
    for (i = 0; value[i] != '\0'; i++) {
        unsigned char c = (unsigned char)value[i];
        if (is_unreserved(c)) {
            if (*used + 2 > cap) {
                set_err(err, FM_ERR_LIMIT, "request buffer too small");
                return FM_ERR_LIMIT;
            }
            out[(*used)++] = (char)c;
        } else {
            if (*used + 4 > cap) {
                set_err(err, FM_ERR_LIMIT, "request buffer too small");
                return FM_ERR_LIMIT;
            }
            out[(*used)++] = '%';
            out[(*used)++] = digits[(c >> 4) & 0x0f];
            out[(*used)++] = digits[c & 0x0f];
        }
    }
    out[*used] = '\0';
    return FM_OK;
}

static fm_status form_add(char *out, size_t cap, size_t *used, const char *key, const char *value, fm_error *err)
{
    if (*used > 0) {
        if (*used + 2 > cap) {
            set_err(err, FM_ERR_LIMIT, "request buffer too small");
            return FM_ERR_LIMIT;
        }
        out[(*used)++] = '&';
        out[*used] = '\0';
    }
    if (url_encode_append(out, cap, used, key, err) != FM_OK) {
        return FM_ERR_LIMIT;
    }
    if (*used + 2 > cap) {
        set_err(err, FM_ERR_LIMIT, "request buffer too small");
        return FM_ERR_LIMIT;
    }
    out[(*used)++] = '=';
    out[*used] = '\0';
    return url_encode_append(out, cap, used, value, err);
}

static const char *json_string_field(const fm_value *obj, const char *key)
{
    const fm_value *v;
    if (obj == NULL || fm_value_kind_of(obj) != FM_MAP) {
        return NULL;
    }
    v = fm_value_map_get(obj, key);
    if (v == NULL) {
        return NULL;
    }
    return fm_value_as_string(v);
}

static int json_i64_field(const fm_value *obj, const char *key, int64_t *out)
{
    const fm_value *v;
    const char *s;
    if (obj == NULL || out == NULL) {
        return 0;
    }
    v = fm_value_map_get(obj, key);
    if (v == NULL) {
        return 0;
    }
    if (fm_value_as_int(v, out)) {
        return 1;
    }
    s = fm_value_as_string(v);
    if (s == NULL) {
        return 0;
    }
    *out = (int64_t)strtoll(s, NULL, 10);
    return 1;
}

static int json_u64_field(const fm_value *obj, const char *key, uint64_t *out)
{
    const fm_value *v;
    const char *s;
    char *end = NULL;
    unsigned long long parsed;
    int64_t as_int = 0;
    if (obj == NULL || out == NULL) {
        return 0;
    }
    v = fm_value_map_get(obj, key);
    if (v == NULL) {
        return 0;
    }
    if (fm_value_as_int(v, &as_int)) {
        if (as_int < 0) {
            return 0;
        }
        *out = (uint64_t)as_int;
        return 1;
    }
    s = fm_value_as_string(v);
    if (s == NULL || s[0] == '\0' || s[0] == '-') {
        return 0;
    }
    parsed = strtoull(s, &end, 10);
    if (end == s || (end != NULL && *end != '\0')) {
        return 0;
    }
    *out = (uint64_t)parsed;
    return 1;
}

static int json_truthy(const fm_value *obj, const char *key)
{
    const fm_value *v = fm_value_map_get(obj, key);
    int b = 0;
    if (v == NULL) {
        return 0;
    }
    if (fm_value_as_bool(v, &b)) {
        return b;
    }
    return 0;
}

static fm_status parse_response(const char *text, fm_value **out, fm_error *err)
{
    fm_limits limits = fm_limits_default();
    limits.max_json_bytes = 1024u * 1024u;
    return fm_json_parse(text, strlen(text), &limits, out, err);
}

static int response_failed(const fm_value *obj, char *msg, size_t cap)
{
    const char *e = json_string_field(obj, "error");
    const char *d = json_string_field(obj, "errorDescription");
    if (e == NULL && d == NULL) {
        return 0;
    }
    snprintf(msg, cap, "%s", d != NULL ? d : e);
    return 1;
}

static int contains_ci(const char *hay, const char *needle)
{
    size_t n;
    size_t i;
    if (hay == NULL || needle == NULL || needle[0] == '\0') {
        return 0;
    }
    n = strlen(needle);
    for (i = 0; hay[i] != '\0'; i++) {
        size_t j = 0;
        while (j < n && hay[i + j] != '\0' &&
               tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) {
            j += 1;
        }
        if (j == n) {
            return 1;
        }
    }
    return 0;
}

static int protocol_rejection(const char *msg)
{
    return contains_ci(msg, "not enough funds") || contains_ci(msg, "insufficient") ||
           contains_ci(msg, "incorrect transaction") || contains_ci(msg, "invalid transaction") ||
           contains_ci(msg, "invalid signature");
}

static int host_equals_ci(const char *host, const char *want)
{
    size_t i;
    if (host == NULL || want == NULL) {
        return 0;
    }
    for (i = 0; host[i] != '\0' || want[i] != '\0'; i++) {
        if (tolower((unsigned char)host[i]) != tolower((unsigned char)want[i])) {
            return 0;
        }
    }
    return 1;
}

static int host_ends_with_ci(const char *host, const char *suffix)
{
    size_t hlen;
    size_t slen;
    size_t i;
    if (host == NULL || suffix == NULL) {
        return 0;
    }
    hlen = strlen(host);
    slen = strlen(suffix);
    if (hlen < slen) {
        return 0;
    }
    for (i = 0; i < slen; i++) {
        if (tolower((unsigned char)host[hlen - slen + i]) != tolower((unsigned char)suffix[i])) {
            return 0;
        }
    }
    return 1;
}

static int url_host(const char *url, char *host, size_t cap)
{
    const char *p;
    size_t n = 0;
    if (url == NULL || host == NULL || cap == 0) {
        return 0;
    }
    p = strstr(url, "://");
    p = p != NULL ? p + 3 : url;
    while (*p != '\0' && *p != '/' && *p != ':' && *p != '?' && n + 1 < cap) {
        host[n++] = *p++;
    }
    host[n] = '\0';
    return n > 0;
}

static int known_testnet_url(const char *url)
{
    char host[128];
    if (!url_host(url, host, sizeof(host))) {
        return 0;
    }
    return host_ends_with_ci(host, ".testnet.signum.network") || host_equals_ci(host, "testnet.signum.network");
}

static int known_mainnet_url(const char *url)
{
    char host[128];
    size_t i;
    if (!url_host(url, host, sizeof(host))) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        char known[128];
        if (url_host(MAINNET_NODES[i], known, sizeof(known)) && host_equals_ci(host, known)) {
            return 1;
        }
    }
    if (host_ends_with_ci(host, ".signum.network") && !known_testnet_url(url)) {
        return 1;
    }
    return host_equals_ci(host, "signum.network");
}

static int constants_are_testnet(const fm_value *obj)
{
    const char *network = json_string_field(obj, "networkName");
    const char *prefix = json_string_field(obj, "addressPrefix");
    if (network != NULL && contains_ci(network, "TESTNET")) {
        return 1;
    }
    if (prefix != NULL && host_equals_ci(prefix, "TS")) {
        return 1;
    }
    if (json_truthy(obj, "isTestnet")) {
        return 1;
    }
    return 0;
}

static int constants_are_mainnet(const fm_value *obj)
{
    const char *network = json_string_field(obj, "networkName");
    const char *prefix = json_string_field(obj, "addressPrefix");
    if (constants_are_testnet(obj)) {
        return 0;
    }
    if (network != NULL && host_equals_ci(network, "Signum")) {
        return 1;
    }
    if (prefix != NULL && host_equals_ci(prefix, "S")) {
        return 1;
    }
    return 0;
}

fm_status fm_signaai_http_call(
    fm_signaai *client,
    const char *method,
    const char *query_or_body,
    int is_post,
    fm_value **out,
    fm_error *err
);

static fm_status call_once(
    fm_signaai *client,
    size_t node_index,
    const char *method,
    const char *query_or_body,
    int is_post,
    fm_value **out,
    fm_error *err
)
{
    char url[512];
    char *response;
    fm_status st;
    const char *body = is_post ? query_or_body : NULL;
    if (is_post) {
        snprintf(url, sizeof(url), "%s/api", client->nodes[node_index]);
    } else {
        snprintf(url, sizeof(url), "%s/api?%s", client->nodes[node_index], query_or_body);
    }
    response = (char *)malloc(client->response_cap);
    if (response == NULL) {
        set_err(err, FM_ERR_NO_MEMORY, "out of memory for node response");
        return FM_ERR_NO_MEMORY;
    }
    response[0] = '\0';
    st = client->http(client->http_user, method, url, body, response, client->response_cap, err);
    if (st != FM_OK) {
        free(response);
        return st;
    }
    st = parse_response(response, out, err);
    free(response);
    return st;
}

static fm_status verify_node(fm_signaai *client, size_t node_index, fm_error *err)
{
    fm_value *parsed = NULL;
    fm_error local;
    fm_status st;
    if (client->allow_mainnet || client->node_net[node_index] == 1) {
        return FM_OK;
    }
    if (client->node_net[node_index] == 2) {
        set_err(err, FM_ERR_CONFIG, "mainnet requires allow_mainnet");
        return FM_ERR_CONFIG;
    }
    if (known_testnet_url(client->nodes[node_index])) {
        client->node_net[node_index] = 1;
        return FM_OK;
    }
    if (known_mainnet_url(client->nodes[node_index])) {
        client->node_net[node_index] = 2;
        set_err(err, FM_ERR_CONFIG, "mainnet requires allow_mainnet");
        return FM_ERR_CONFIG;
    }
    st = call_once(client, node_index, "GET", "requestType=getConstants", 0, &parsed, &local);
    if (st != FM_OK || parsed == NULL) {
        if (err != NULL) {
            *err = local;
        }
        return st != FM_OK ? st : FM_ERR_EXEC;
    }
    if (constants_are_testnet(parsed)) {
        client->node_net[node_index] = 1;
        fm_value_destroy(parsed);
        return FM_OK;
    }
    if (constants_are_mainnet(parsed)) {
        client->node_net[node_index] = 2;
        fm_value_destroy(parsed);
        set_err(err, FM_ERR_CONFIG, "mainnet requires allow_mainnet");
        return FM_ERR_CONFIG;
    }
    fm_value_destroy(parsed);
    client->node_net[node_index] = 3;
    set_err(err, FM_ERR_CONFIG, "node could not be verified as testnet");
    return FM_ERR_CONFIG;
}

fm_status fm_signaai_http_call(
    fm_signaai *client,
    const char *method,
    const char *query_or_body,
    int is_post,
    fm_value **out,
    fm_error *err
)
{
    size_t attempt;
    fm_status last = FM_ERR_EXEC;
    if (client == NULL || client->http == NULL || query_or_body == NULL || out == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "SignaAI client HTTP is not configured");
        return FM_ERR_INVALID_ARG;
    }
    *out = NULL;
    for (attempt = 0; attempt < client->node_count; attempt++) {
        size_t idx = (client->active_node + attempt) % client->node_count;
        fm_value *parsed = NULL;
        fm_error local;
        fm_status st;
        memset(&local, 0, sizeof(local));
        st = verify_node(client, idx, &local);
        if (st != FM_OK) {
            last = st;
            if (err != NULL) {
                *err = local;
            }
            if (st == FM_ERR_CONFIG) {
                continue;
            }
            continue;
        }
        st = call_once(client, idx, method, query_or_body, is_post, &parsed, &local);
        if (st == FM_OK && parsed != NULL) {
            char fail[FM_ERRMSG_MAX];
            if (!response_failed(parsed, fail, sizeof(fail))) {
                client->active_node = idx;
                *out = parsed;
                if (err != NULL) {
                    err->code = FM_OK;
                    err->message[0] = '\0';
                }
                return FM_OK;
            }
            fm_value_destroy(parsed);
            set_err(err, FM_ERR_EXEC, fail);
            if (protocol_rejection(fail)) {
                return FM_ERR_EXEC;
            }
            last = FM_ERR_EXEC;
            continue;
        }
        last = st;
        if (err != NULL) {
            *err = local;
        }
    }
    if (err != NULL && err->code == FM_OK) {
        set_err(err, last, "all Signum nodes failed");
    }
    return last != FM_OK ? last : FM_ERR_EXEC;
}

fm_status fm_signaai_random_hex(char *out, size_t nbytes, fm_error *err)
{
    uint8_t buf[32];
    static const char *digits = "0123456789abcdef";
    size_t i;
    if (out == NULL || nbytes == 0 || nbytes > sizeof(buf)) {
        set_err(err, FM_ERR_INVALID_ARG, "random hex length is invalid");
        return FM_ERR_INVALID_ARG;
    }
#ifdef _WIN32
    if (BCryptGenRandom(NULL, buf, (ULONG)nbytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        set_err(err, FM_ERR_EXEC, "could not generate random bytes");
        return FM_ERR_EXEC;
    }
#else
    int fd = open("/dev/urandom", O_RDONLY);
    ssize_t n;
    if (fd < 0) {
        set_err(err, FM_ERR_EXEC, "could not open urandom");
        return FM_ERR_EXEC;
    }
    n = read(fd, buf, nbytes);
    close(fd);
    if (n != (ssize_t)nbytes) {
        set_err(err, FM_ERR_EXEC, "could not read urandom");
        return FM_ERR_EXEC;
    }
#endif
    for (i = 0; i < nbytes; i++) {
        out[i * 2] = digits[(buf[i] >> 4) & 0x0f];
        out[i * 2 + 1] = digits[buf[i] & 0x0f];
    }
    out[nbytes * 2] = '\0';
    memset(buf, 0, sizeof(buf));
    return FM_OK;
}

static fm_status sign_and_broadcast(
    fm_signaai *client,
    const char *form,
    int worker,
    char *tx_out,
    size_t tx_cap,
    fm_error *err
)
{
    fm_value *unsigned_tx = NULL;
    fm_value *broadcast = NULL;
    const char *unsigned_hex;
    const char *tx_id;
    char signed_hex[8192];
    char body[16384];
    size_t used = 0;
    fm_signaai_sign_fn signer = worker && client->worker_sign != NULL ? client->worker_sign : client->sign;
    void *signer_user = worker && client->worker_sign != NULL ? client->worker_sign_user : client->sign_user;
    fm_status st;
    if (signer == NULL) {
        set_err(err, FM_ERR_CONFIG, "SignaAI signer callback is required");
        return FM_ERR_CONFIG;
    }
    st = fm_signaai_http_call(client, "POST", form, 1, &unsigned_tx, err);
    if (st != FM_OK) {
        return st;
    }
    unsigned_hex = json_string_field(unsigned_tx, "unsignedTransactionBytes");
    tx_id = json_string_field(unsigned_tx, "transaction");
    if (unsigned_hex == NULL) {
        fm_value_destroy(unsigned_tx);
        set_err(err, FM_ERR_EXEC, "node did not return unsignedTransactionBytes");
        return FM_ERR_EXEC;
    }
    signed_hex[0] = '\0';
    st = signer(signer_user, unsigned_hex, signed_hex, sizeof(signed_hex), err);
    signed_hex[sizeof(signed_hex) - 1] = '\0';
    if (st != FM_OK) {
        fm_value_destroy(unsigned_tx);
        return st;
    }
    {
        size_t n = strlen(signed_hex);
        size_t i;
        int valid = n > 0 && (n % 2u) == 0;
        for (i = 0; valid && i < n; i++) {
            if (!isxdigit((unsigned char)signed_hex[i])) {
                valid = 0;
            }
        }
        if (!valid) {
            fm_value_destroy(unsigned_tx);
            set_err(err, FM_ERR_EXEC, "signer returned empty or invalid transaction bytes");
            return FM_ERR_EXEC;
        }
    }
    if (form_add(body, sizeof(body), &used, "requestType", "broadcastTransaction", err) != FM_OK ||
        form_add(body, sizeof(body), &used, "transactionBytes", signed_hex, err) != FM_OK) {
        fm_value_destroy(unsigned_tx);
        return FM_ERR_LIMIT;
    }
    st = fm_signaai_http_call(client, "POST", body, 1, &broadcast, err);
    if (st != FM_OK) {
        fm_value_destroy(unsigned_tx);
        return st;
    }
    if (tx_id == NULL) {
        tx_id = json_string_field(broadcast, "transaction");
    }
    if (tx_id == NULL || tx_out == NULL || strlen(tx_id) + 1 > tx_cap) {
        fm_value_destroy(unsigned_tx);
        fm_value_destroy(broadcast);
        set_err(err, FM_ERR_EXEC, "broadcast did not return a transaction id");
        return FM_ERR_EXEC;
    }
    memcpy(tx_out, tx_id, strlen(tx_id) + 1);
    fm_value_destroy(unsigned_tx);
    fm_value_destroy(broadcast);
    return FM_OK;
}

fm_signaai *fm_signaai_create(const fm_signaai_config *config, fm_error *err)
{
    fm_signaai *client;
    const char *network;
    size_t i;
    if (config == NULL || config->http == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "SignaAI config requires an HTTP callback");
        return NULL;
    }
    network = config->network;
    if (network == NULL || network[0] == '\0') {
        network = "testnet";
    }
    if (strcmp(network, "mainnet") == 0) {
        if (!config->allow_mainnet) {
            set_err(err, FM_ERR_CONFIG, "mainnet requires allow_mainnet");
            return NULL;
        }
    } else if (strcmp(network, "testnet") != 0) {
        set_err(err, FM_ERR_CONFIG, "network must be testnet or mainnet");
        return NULL;
    }
    client = (fm_signaai *)calloc(1, sizeof(*client));
    if (client == NULL) {
        set_err(err, FM_ERR_NO_MEMORY, "out of memory creating SignaAI client");
        return NULL;
    }
    copy_field(client->network, sizeof(client->network), network);
    client->allow_mainnet = config->allow_mainnet ? 1 : 0;
    if (config->nodes != NULL && config->node_count > 0) {
        if (config->node_count > FM_SIGNAAI_MAX_NODES) {
            free(client);
            set_err(err, FM_ERR_LIMIT, "too many Signum nodes");
            return NULL;
        }
        for (i = 0; i < config->node_count; i++) {
            if (!copy_field(client->nodes[i], sizeof(client->nodes[i]), config->nodes[i])) {
                free(client);
                set_err(err, FM_ERR_LIMIT, "node URL too long");
                return NULL;
            }
        }
        client->node_count = config->node_count;
    } else if (strcmp(network, "mainnet") == 0) {
        for (i = 0; i < 3; i++) {
            copy_field(client->nodes[i], sizeof(client->nodes[i]), MAINNET_NODES[i]);
        }
        client->node_count = 3;
    } else {
        copy_field(client->nodes[0], sizeof(client->nodes[0]), TESTNET_NODES[0]);
        client->node_count = 1;
    }
    if (!client->allow_mainnet) {
        for (i = 0; i < client->node_count; i++) {
            if (known_mainnet_url(client->nodes[i])) {
                free(client);
                set_err(err, FM_ERR_CONFIG, "mainnet requires allow_mainnet");
                return NULL;
            }
        }
    }
    if (!copy_field(client->account_rs, sizeof(client->account_rs), config->account_rs) ||
        !copy_field(client->public_key_hex, sizeof(client->public_key_hex), config->public_key_hex) ||
        !copy_field(client->worker_account_rs, sizeof(client->worker_account_rs), config->worker_account_rs) ||
        !copy_field(client->worker_public_key_hex, sizeof(client->worker_public_key_hex), config->worker_public_key_hex) ||
        !copy_field(client->injected_preimage, sizeof(client->injected_preimage), config->preimage_hex)) {
        free(client);
        set_err(err, FM_ERR_LIMIT, "SignaAI config field too long");
        return NULL;
    }
    client->http = config->http;
    client->http_user = config->http_user;
    client->sign = config->sign;
    client->sign_user = config->sign_user;
    client->worker_sign = config->worker_sign;
    client->worker_sign_user = config->worker_sign_user;
    client->response_cap = config->response_cap != 0 ? config->response_cap : FM_SIGNAAI_DEFAULT_RESPONSE;
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return client;
}

void fm_signaai_destroy(fm_signaai *client)
{
    if (client == NULL) {
        return;
    }
    memset(client, 0, sizeof(*client));
    free(client);
}

const char *fm_signaai_network(const fm_signaai *client)
{
    return client == NULL ? NULL : client->network;
}

fm_signaai_escrow *fm_signaai_find_escrow(fm_signaai *client, const char *escrow_id);
fm_signaai_escrow *fm_signaai_alloc_escrow(fm_signaai *client);
const char *fm_signaai_account(const fm_signaai *client);
const char *fm_signaai_public_key(const fm_signaai *client);
const char *fm_signaai_worker_account(const fm_signaai *client);
const char *fm_signaai_worker_public_key(const fm_signaai *client);
const char *fm_signaai_injected_preimage(const fm_signaai *client);
fm_status fm_signaai_make_preimage(fm_signaai *client, char out[FM_SIGNAAI_PREIMAGE_HEX], fm_error *err);
fm_status fm_signaai_sign_broadcast(
    fm_signaai *client,
    const char *form,
    int worker,
    char *tx_out,
    size_t tx_cap,
    fm_error *err
);
int fm_signaai_json_i64(const fm_value *obj, const char *key, int64_t *out);
int fm_signaai_json_u64(const fm_value *obj, const char *key, uint64_t *out);const char *fm_signaai_json_str(const fm_value *obj, const char *key);
int fm_signaai_json_truthy(const fm_value *obj, const char *key);
fm_status fm_signaai_form_add(char *out, size_t cap, size_t *used, const char *key, const char *value, fm_error *err);

fm_signaai_escrow *fm_signaai_find_escrow(fm_signaai *client, const char *escrow_id)
{
    int i;
    if (client == NULL || escrow_id == NULL) {
        return NULL;
    }
    for (i = 0; i < FM_SIGNAAI_ESCROWS; i++) {
        if (client->escrows[i].used && strcmp(client->escrows[i].escrow_id, escrow_id) == 0) {
            return &client->escrows[i];
        }
    }
    return NULL;
}

fm_signaai_escrow *fm_signaai_alloc_escrow(fm_signaai *client)
{
    int i;
    for (i = 0; i < FM_SIGNAAI_ESCROWS; i++) {
        if (!client->escrows[i].used) {
            memset(&client->escrows[i], 0, sizeof(client->escrows[i]));
            client->escrows[i].used = 1;
            return &client->escrows[i];
        }
    }
    return NULL;
}

void fm_signaai_free_escrow(fm_signaai_escrow *escrow)
{
    if (escrow != NULL) {
        memset(escrow, 0, sizeof(*escrow));
    }
}

const char *fm_signaai_account(const fm_signaai *client)
{
    return client->account_rs;
}

const char *fm_signaai_public_key(const fm_signaai *client)
{
    return client->public_key_hex;
}

const char *fm_signaai_worker_account(const fm_signaai *client)
{
    return client->worker_account_rs[0] != '\0' ? client->worker_account_rs : client->account_rs;
}

const char *fm_signaai_worker_public_key(const fm_signaai *client)
{
    return client->worker_public_key_hex[0] != '\0' ? client->worker_public_key_hex : client->public_key_hex;
}

const char *fm_signaai_injected_preimage(const fm_signaai *client)
{
    return client->injected_preimage;
}

fm_status fm_signaai_make_preimage(fm_signaai *client, char out[FM_SIGNAAI_PREIMAGE_HEX], fm_error *err)
{
    if (client->injected_preimage[0] != '\0') {
        memcpy(out, client->injected_preimage, 65);
        return FM_OK;
    }
    return fm_signaai_random_hex(out, 32, err);
}

fm_status fm_signaai_sign_broadcast(
    fm_signaai *client,
    const char *form,
    int worker,
    char *tx_out,
    size_t tx_cap,
    fm_error *err
)
{
    return sign_and_broadcast(client, form, worker, tx_out, tx_cap, err);
}

int fm_signaai_json_i64(const fm_value *obj, const char *key, int64_t *out)
{
    return json_i64_field(obj, key, out);
}

int fm_signaai_json_u64(const fm_value *obj, const char *key, uint64_t *out)
{
    return json_u64_field(obj, key, out);
}

const char *fm_signaai_json_str(const fm_value *obj, const char *key)
{
    return json_string_field(obj, key);
}

int fm_signaai_json_truthy(const fm_value *obj, const char *key)
{
    return json_truthy(obj, key);
}

fm_status fm_signaai_form_add(char *out, size_t cap, size_t *used, const char *key, const char *value, fm_error *err)
{
    return form_add(out, cap, used, key, value, err);
}

const char *fm_signaai_escrow_id(const fm_signaai_escrow *escrow)
{
    return escrow == NULL ? NULL : escrow->escrow_id;
}

const char *fm_signaai_escrow_preimage(const fm_signaai_escrow *escrow)
{
    return escrow == NULL ? NULL : escrow->preimage_hex;
}

const char *fm_signaai_escrow_at(const fm_signaai_escrow *escrow)
{
    return escrow == NULL ? NULL : escrow->at_address;
}

const char *fm_signaai_escrow_worker(const fm_signaai_escrow *escrow)
{
    return escrow == NULL ? NULL : escrow->worker;
}

const char *fm_signaai_escrow_payer(const fm_signaai_escrow *escrow)
{
    return escrow == NULL ? NULL : escrow->payer;
}

void fm_signaai_escrow_fill(
    fm_signaai_escrow *escrow,
    const char *escrow_id,
    const char *preimage_hex,
    const char *at_address,
    const char *worker,
    const char *payer,
    int64_t amount_nqt,
    int64_t deadline_block
)
{
    copy_field(escrow->escrow_id, sizeof(escrow->escrow_id), escrow_id);
    copy_field(escrow->preimage_hex, sizeof(escrow->preimage_hex), preimage_hex);
    copy_field(escrow->at_address, sizeof(escrow->at_address), at_address);
    copy_field(escrow->worker, sizeof(escrow->worker), worker);
    copy_field(escrow->payer, sizeof(escrow->payer), payer);
    escrow->amount_nqt = amount_nqt;
    escrow->deadline_block = deadline_block;
}

void fm_signaai_escrow_clear_preimage(fm_signaai_escrow *escrow)
{
    if (escrow != NULL) {
        memset(escrow->preimage_hex, 0, sizeof(escrow->preimage_hex));
    }
}

fm_status fm_signaai_bind_node(fm_signaai *client, fm_node *node, const fm_signaai_node_cfg *cfg, fm_error *err)
{
    if (client == NULL || node == NULL || cfg == NULL) {
        set_err(err, FM_ERR_INVALID_ARG, "node config bind requires client, node, and config");
        return FM_ERR_INVALID_ARG;
    }
    if (client->cfg_count >= FM_SIGNAAI_NODE_CFGS) {
        set_err(err, FM_ERR_LIMIT, "too many SignaAI nodes");
        return FM_ERR_LIMIT;
    }
    client->cfgs[client->cfg_count].node = node;
    client->cfgs[client->cfg_count].cfg = *cfg;
    client->cfg_count += 1;
    if (err != NULL) {
        err->code = FM_OK;
        err->message[0] = '\0';
    }
    return FM_OK;
}

const fm_signaai_node_cfg *fm_signaai_node_cfg_of(fm_signaai *client, fm_node *node)
{
    size_t i;
    if (client == NULL || node == NULL) {
        return NULL;
    }
    for (i = 0; i < client->cfg_count; i++) {
        if (client->cfgs[i].node == node) {
            return &client->cfgs[i].cfg;
        }
    }
    return NULL;
}
