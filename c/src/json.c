#include "internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>

typedef struct json_parser {
    const char *s;
    size_t n;
    size_t i;
    int depth;
    int max_depth;
    fm_error *err;
} json_parser;

static void skip_ws(json_parser *p)
{
    while (p->i < p->n && (p->s[p->i] == ' ' || p->s[p->i] == '\t' || p->s[p->i] == '\n' || p->s[p->i] == '\r')) {
        p->i += 1;
    }
}

static int peek(json_parser *p)
{
    skip_ws(p);
    if (p->i >= p->n) {
        return -1;
    }
    return (unsigned char)p->s[p->i];
}

static int take(json_parser *p, char c)
{
    skip_ws(p);
    if (p->i < p->n && p->s[p->i] == c) {
        p->i += 1;
        return 1;
    }
    return 0;
}

static fm_status parse_value(json_parser *p, fm_value **out);

static fm_status parse_string_raw(json_parser *p, char **out)
{
    size_t start;
    size_t cap;
    size_t len;
    char *buf;
    if (!take(p, '"')) {
        fm_error_set(p->err, FM_ERR_COMPILE, "JSON string expected at offset %lu", (unsigned long)p->i);
        return FM_ERR_COMPILE;
    }
    start = p->i;
    cap = 16;
    len = 0;
    buf = (char *)fm_malloc(cap);
    if (buf == NULL) {
        fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON string");
        return FM_ERR_NO_MEMORY;
    }
    while (p->i < p->n) {
        unsigned char c = (unsigned char)p->s[p->i++];
        char decoded;
        if (c == '"') {
            buf[len] = '\0';
            *out = buf;
            return FM_OK;
        }
        if (c == '\\') {
            unsigned int cp;
            int k;
            if (p->i >= p->n) {
                break;
            }
            c = (unsigned char)p->s[p->i++];
            switch (c) {
            case '"':
            case '\\':
            case '/':
                decoded = (char)c;
                break;
            case 'b':
                decoded = '\b';
                break;
            case 'f':
                decoded = '\f';
                break;
            case 'n':
                decoded = '\n';
                break;
            case 'r':
                decoded = '\r';
                break;
            case 't':
                decoded = '\t';
                break;
            case 'u':
                cp = 0;
                for (k = 0; k < 4; k++) {
                    char h;
                    if (p->i >= p->n) {
                        fm_free(buf);
                        fm_error_set(p->err, FM_ERR_COMPILE, "truncated JSON unicode escape");
                        return FM_ERR_COMPILE;
                    }
                    h = p->s[p->i++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') {
                        cp += (unsigned int)(h - '0');
                    } else if (h >= 'a' && h <= 'f') {
                        cp += (unsigned int)(h - 'a' + 10);
                    } else if (h >= 'A' && h <= 'F') {
                        cp += (unsigned int)(h - 'A' + 10);
                    } else {
                        fm_free(buf);
                        fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON unicode escape");
                        return FM_ERR_COMPILE;
                    }
                }
                if (cp < 0x80) {
                    decoded = (char)cp;
                } else {
                    char utf[4];
                    int ulen = 0;
                    int u;
                    if (cp < 0x800) {
                        utf[ulen++] = (char)(0xC0 | (cp >> 6));
                        utf[ulen++] = (char)(0x80 | (cp & 0x3F));
                    } else {
                        utf[ulen++] = (char)(0xE0 | (cp >> 12));
                        utf[ulen++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                        utf[ulen++] = (char)(0x80 | (cp & 0x3F));
                    }
                    if (len + (size_t)ulen + 1 > cap) {
                        char *grown;
                        while (len + (size_t)ulen + 1 > cap) {
                            cap *= 2;
                        }
                        grown = (char *)fm_realloc(buf, cap);
                        if (grown == NULL) {
                            fm_free(buf);
                            fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON string");
                            return FM_ERR_NO_MEMORY;
                        }
                        buf = grown;
                    }
                    for (u = 0; u < ulen; u++) {
                        buf[len++] = utf[u];
                    }
                    continue;
                }
                break;
            default:
                fm_free(buf);
                fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON escape");
                return FM_ERR_COMPILE;
            }
            c = (unsigned char)decoded;
        } else if (c < 0x20) {
            fm_free(buf);
            fm_error_set(p->err, FM_ERR_COMPILE, "unescaped control character in JSON string");
            return FM_ERR_COMPILE;
        }
        if (len + 2 > cap) {
            char *grown;
            cap *= 2;
            grown = (char *)fm_realloc(buf, cap);
            if (grown == NULL) {
                fm_free(buf);
                fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON string");
                return FM_ERR_NO_MEMORY;
            }
            buf = grown;
        }
        buf[len++] = (char)c;
        (void)start;
    }
    fm_free(buf);
    fm_error_set(p->err, FM_ERR_COMPILE, "unterminated JSON string");
    return FM_ERR_COMPILE;
}

static fm_status parse_number(json_parser *p, fm_value **out)
{
    size_t start = p->i;
    int is_float = 0;
    char *endptr;
    char tmp[128];
    size_t n;
    if (p->s[p->i] == '-') {
        p->i += 1;
    }
    if (p->i >= p->n || !isdigit((unsigned char)p->s[p->i])) {
        fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON number at offset %lu", (unsigned long)start);
        return FM_ERR_COMPILE;
    }
    if (p->s[p->i] == '0') {
        p->i += 1;
    } else {
        while (p->i < p->n && isdigit((unsigned char)p->s[p->i])) {
            p->i += 1;
        }
    }
    if (p->i < p->n && p->s[p->i] == '.') {
        is_float = 1;
        p->i += 1;
        if (p->i >= p->n || !isdigit((unsigned char)p->s[p->i])) {
            fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON fraction");
            return FM_ERR_COMPILE;
        }
        while (p->i < p->n && isdigit((unsigned char)p->s[p->i])) {
            p->i += 1;
        }
    }
    if (p->i < p->n && (p->s[p->i] == 'e' || p->s[p->i] == 'E')) {
        is_float = 1;
        p->i += 1;
        if (p->i < p->n && (p->s[p->i] == '+' || p->s[p->i] == '-')) {
            p->i += 1;
        }
        if (p->i >= p->n || !isdigit((unsigned char)p->s[p->i])) {
            fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON exponent");
            return FM_ERR_COMPILE;
        }
        while (p->i < p->n && isdigit((unsigned char)p->s[p->i])) {
            p->i += 1;
        }
    }
    n = p->i - start;
    if (n >= sizeof(tmp)) {
        fm_error_set(p->err, FM_ERR_COMPILE, "JSON number is too long");
        return FM_ERR_COMPILE;
    }
    memcpy(tmp, p->s + start, n);
    tmp[n] = '\0';
    if (!is_float) {
        long long v = strtoll(tmp, &endptr, 10);
        if (endptr != tmp + n) {
            fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON integer");
            return FM_ERR_COMPILE;
        }
        *out = fm_value_int((int64_t)v);
    } else {
        double v = strtod(tmp, &endptr);
        if (endptr != tmp + n) {
            fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON float");
            return FM_ERR_COMPILE;
        }
        if (v == (double)(int64_t)v && fabs(v) <= 9007199254740991.0) {
            *out = fm_value_int((int64_t)v);
        } else {
            *out = fm_value_float(v);
        }
    }
    if (*out == NULL) {
        fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON number");
        return FM_ERR_NO_MEMORY;
    }
    return FM_OK;
}

static fm_status parse_array(json_parser *p, fm_value **out)
{
    fm_value *list;
    fm_status st;
    if (!take(p, '[')) {
        fm_error_set(p->err, FM_ERR_COMPILE, "JSON array expected");
        return FM_ERR_COMPILE;
    }
    p->depth += 1;
    if (p->depth > p->max_depth) {
        fm_error_set(p->err, FM_ERR_LIMIT, "JSON exceeded max depth %d", p->max_depth);
        return FM_ERR_LIMIT;
    }
    list = fm_value_list();
    if (list == NULL) {
        fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON array");
        return FM_ERR_NO_MEMORY;
    }
    if (peek(p) == ']') {
        take(p, ']');
        p->depth -= 1;
        *out = list;
        return FM_OK;
    }
    for (;;) {
        fm_value *item = NULL;
        st = parse_value(p, &item);
        if (st != FM_OK) {
            fm_value_destroy(list);
            return st;
        }
        st = fm_value_list_append(list, item, p->err);
        if (st != FM_OK) {
            fm_value_destroy(item);
            fm_value_destroy(list);
            return st;
        }
        if (take(p, ',')) {
            continue;
        }
        if (take(p, ']')) {
            p->depth -= 1;
            *out = list;
            return FM_OK;
        }
        fm_value_destroy(list);
        fm_error_set(p->err, FM_ERR_COMPILE, "JSON array is missing ',' or ']'");
        return FM_ERR_COMPILE;
    }
}

static fm_status parse_object(json_parser *p, fm_value **out)
{
    fm_value *map;
    fm_status st;
    if (!take(p, '{')) {
        fm_error_set(p->err, FM_ERR_COMPILE, "JSON object expected");
        return FM_ERR_COMPILE;
    }
    p->depth += 1;
    if (p->depth > p->max_depth) {
        fm_error_set(p->err, FM_ERR_LIMIT, "JSON exceeded max depth %d", p->max_depth);
        return FM_ERR_LIMIT;
    }
    map = fm_value_map();
    if (map == NULL) {
        fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON object");
        return FM_ERR_NO_MEMORY;
    }
    if (peek(p) == '}') {
        take(p, '}');
        p->depth -= 1;
        *out = map;
        return FM_OK;
    }
    for (;;) {
        char *key = NULL;
        fm_value *item = NULL;
        st = parse_string_raw(p, &key);
        if (st != FM_OK) {
            fm_value_destroy(map);
            return st;
        }
        if (!take(p, ':')) {
            fm_free(key);
            fm_value_destroy(map);
            fm_error_set(p->err, FM_ERR_COMPILE, "JSON object is missing ':'");
            return FM_ERR_COMPILE;
        }
        st = parse_value(p, &item);
        if (st != FM_OK) {
            fm_free(key);
            fm_value_destroy(map);
            return st;
        }
        st = fm_value_map_set(map, key, item, p->err);
        fm_free(key);
        if (st != FM_OK) {
            fm_value_destroy(item);
            fm_value_destroy(map);
            return st;
        }
        if (take(p, ',')) {
            continue;
        }
        if (take(p, '}')) {
            p->depth -= 1;
            *out = map;
            return FM_OK;
        }
        fm_value_destroy(map);
        fm_error_set(p->err, FM_ERR_COMPILE, "JSON object is missing ',' or '}'");
        return FM_ERR_COMPILE;
    }
}

static int match_lit(json_parser *p, const char *lit)
{
    size_t n = strlen(lit);
    skip_ws(p);
    if (p->i + n <= p->n && memcmp(p->s + p->i, lit, n) == 0) {
        p->i += n;
        return 1;
    }
    return 0;
}

static fm_status parse_value(json_parser *p, fm_value **out)
{
    int c = peek(p);
    if (c < 0) {
        fm_error_set(p->err, FM_ERR_COMPILE, "unexpected end of JSON");
        return FM_ERR_COMPILE;
    }
    if (c == '{') {
        return parse_object(p, out);
    }
    if (c == '[') {
        return parse_array(p, out);
    }
    if (c == '"') {
        char *s = NULL;
        fm_status st = parse_string_raw(p, &s);
        if (st != FM_OK) {
            return st;
        }
        *out = fm_value_string(s);
        fm_free(s);
        if (*out == NULL) {
            fm_error_set(p->err, FM_ERR_NO_MEMORY, "out of memory parsing JSON string");
            return FM_ERR_NO_MEMORY;
        }
        return FM_OK;
    }
    if (c == '-' || isdigit(c)) {
        skip_ws(p);
        return parse_number(p, out);
    }
    if (match_lit(p, "true")) {
        *out = fm_value_bool(1);
        return *out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
    }
    if (match_lit(p, "false")) {
        *out = fm_value_bool(0);
        return *out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
    }
    if (match_lit(p, "null")) {
        *out = fm_value_null();
        return *out != NULL ? FM_OK : FM_ERR_NO_MEMORY;
    }
    fm_error_set(p->err, FM_ERR_COMPILE, "invalid JSON value at offset %lu", (unsigned long)p->i);
    return FM_ERR_COMPILE;
}

fm_status fm_json_parse(const char *text, size_t len, const fm_limits *limits, fm_value **out, fm_error *err)
{
    json_parser p;
    fm_limits use;
    fm_status st;
    fm_value *value = NULL;
    fm_runtime_ensure(err);
    if (text == NULL || out == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "JSON parse requires text and output");
        return FM_ERR_INVALID_ARG;
    }
    use = limits != NULL ? *limits : fm_limits_default();
    if (use.max_json_bytes > 0 && len > use.max_json_bytes) {
        fm_error_set(err, FM_ERR_LIMIT, "JSON exceeded max_json_bytes=%lu", (unsigned long)use.max_json_bytes);
        return FM_ERR_LIMIT;
    }
    p.s = text;
    p.n = len;
    p.i = 0;
    p.depth = 0;
    p.max_depth = use.max_json_depth > 0 ? use.max_json_depth : FM_DEFAULT_MAX_JSON_DEPTH;
    p.err = err;
    st = parse_value(&p, &value);
    if (st != FM_OK) {
        return st;
    }
    skip_ws(&p);
    if (p.i != p.n) {
        fm_value_destroy(value);
        fm_error_set(err, FM_ERR_COMPILE, "trailing data after JSON value");
        return FM_ERR_COMPILE;
    }
    *out = value;
    fm_error_clear(err);
    return FM_OK;
}

typedef struct json_buf {
    char *data;
    size_t len;
    size_t cap;
} json_buf;

static fm_status buf_grow(json_buf *b, size_t need)
{
    char *grown;
    size_t cap = b->cap == 0 ? 64 : b->cap;
    while (b->len + need + 1 > cap) {
        cap *= 2;
    }
    if (cap == b->cap) {
        return FM_OK;
    }
    grown = (char *)fm_realloc(b->data, cap);
    if (grown == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    b->data = grown;
    b->cap = cap;
    return FM_OK;
}

static fm_status buf_append(json_buf *b, const char *s, size_t n)
{
    if (buf_grow(b, n) != FM_OK) {
        return FM_ERR_NO_MEMORY;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return FM_OK;
}

static fm_status stringify_value(const fm_value *value, json_buf *b);

static fm_status stringify_string(const char *s, json_buf *b)
{
    size_t i;
    if (buf_append(b, "\"", 1) != FM_OK) {
        return FM_ERR_NO_MEMORY;
    }
    for (i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        char esc[8];
        if (c == '"' || c == '\\') {
            esc[0] = '\\';
            esc[1] = (char)c;
            if (buf_append(b, esc, 2) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        } else if (c == '\n') {
            if (buf_append(b, "\\n", 2) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        } else if (c == '\r') {
            if (buf_append(b, "\\r", 2) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        } else if (c == '\t') {
            if (buf_append(b, "\\t", 2) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        } else if (c < 0x20) {
            snprintf(esc, sizeof(esc), "\\u%04x", c);
            if (buf_append(b, esc, 6) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        } else if (buf_append(b, (const char *)&s[i], 1) != FM_OK) {
            return FM_ERR_NO_MEMORY;
        }
    }
    return buf_append(b, "\"", 1);
}

static fm_status stringify_value(const fm_value *value, json_buf *b)
{
    char tmp[64];
    size_t i;
    fm_value_kind kind = fm_value_kind_of(value);
    switch (kind) {
    case FM_NULL:
        return buf_append(b, "null", 4);
    case FM_BOOL: {
        int v = 0;
        fm_value_as_bool(value, &v);
        return buf_append(b, v ? "true" : "false", v ? 4 : 5);
    }
    case FM_INT: {
        int64_t v = 0;
        fm_value_as_int(value, &v);
        snprintf(tmp, sizeof(tmp), "%lld", (long long)v);
        return buf_append(b, tmp, strlen(tmp));
    }
    case FM_FLOAT: {
        double v = 0;
        fm_value_as_float(value, &v);
        snprintf(tmp, sizeof(tmp), "%.17g", v);
        return buf_append(b, tmp, strlen(tmp));
    }
    case FM_STRING:
        return stringify_string(fm_value_as_string(value), b);
    case FM_LIST:
        if (buf_append(b, "[", 1) != FM_OK) {
            return FM_ERR_NO_MEMORY;
        }
        for (i = 0; i < fm_value_list_len(value); i++) {
            if (i > 0 && buf_append(b, ",", 1) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
            if (stringify_value(fm_value_list_get(value, i), b) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        }
        return buf_append(b, "]", 1);
    case FM_MAP:
        if (buf_append(b, "{", 1) != FM_OK) {
            return FM_ERR_NO_MEMORY;
        }
        for (i = 0; i < fm_value_map_len(value); i++) {
            if (i > 0 && buf_append(b, ",", 1) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
            if (stringify_string(fm_value_map_key_at(value, i), b) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
            if (buf_append(b, ":", 1) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
            if (stringify_value(fm_value_map_value_at(value, i), b) != FM_OK) {
                return FM_ERR_NO_MEMORY;
            }
        }
        return buf_append(b, "}", 1);
    }
    return FM_ERR_TYPE;
}

fm_status fm_json_stringify(const fm_value *value, char **out, fm_error *err)
{
    json_buf b;
    fm_runtime_ensure(err);
    if (out == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "stringify output is NULL");
        return FM_ERR_INVALID_ARG;
    }
    memset(&b, 0, sizeof(b));
    if (stringify_value(value, &b) != FM_OK) {
        fm_free(b.data);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory stringifying JSON");
        return FM_ERR_NO_MEMORY;
    }
    if (b.data == NULL) {
        b.data = fm_strdup("null");
        if (b.data == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory stringifying JSON");
            return FM_ERR_NO_MEMORY;
        }
    }
    *out = b.data;
    fm_error_clear(err);
    return FM_OK;
}
