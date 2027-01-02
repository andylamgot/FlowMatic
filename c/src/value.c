#include "internal.h"

static fm_value *value_alloc(fm_value_kind kind)
{
    fm_value *value = (fm_value *)fm_malloc(sizeof(*value));
    if (value == NULL) {
        return NULL;
    }
    memset(value, 0, sizeof(*value));
    value->kind = kind;
    return value;
}

fm_status fm_map_init(fm_map *map)
{
    map->entries = NULL;
    map->len = 0;
    map->cap = 0;
    return FM_OK;
}

void fm_map_clear(fm_map *map)
{
    size_t i;
    if (map == NULL) {
        return;
    }
    for (i = 0; i < map->len; i++) {
        fm_free(map->entries[i].key);
        fm_value_destroy(map->entries[i].value);
    }
    fm_free(map->entries);
    map->entries = NULL;
    map->len = 0;
    map->cap = 0;
}

static int map_find(const fm_map *map, const char *key)
{
    size_t i;
    if (map == NULL || key == NULL) {
        return -1;
    }
    for (i = 0; i < map->len; i++) {
        if (strcmp(map->entries[i].key, key) == 0) {
            return (int)i;
        }
    }
    return -1;
}

fm_status fm_map_set(fm_map *map, const char *key, fm_value *value, int32_t max_entries, fm_error *err)
{
    int idx;
    char *copy;
    fm_map_entry *grown;
    size_t next_cap;
    if (map == NULL || key == NULL || value == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "map set requires map, key, and value");
        return FM_ERR_INVALID_ARG;
    }
    idx = map_find(map, key);
    if (idx >= 0) {
        fm_value_destroy(map->entries[idx].value);
        map->entries[idx].value = value;
        fm_error_clear(err);
        return FM_OK;
    }
    if (max_entries > 0 && (int32_t)map->len >= max_entries) {
        fm_error_set(err, FM_ERR_LIMIT, "store exceeded max_store_entries=%d", (int)max_entries);
        return FM_ERR_LIMIT;
    }
    if (map->len == map->cap) {
        next_cap = map->cap == 0 ? 8 : map->cap * 2;
        grown = (fm_map_entry *)fm_realloc(map->entries, next_cap * sizeof(*grown));
        if (grown == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory growing map");
            return FM_ERR_NO_MEMORY;
        }
        map->entries = grown;
        map->cap = next_cap;
    }
    copy = fm_strdup(key);
    if (copy == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory copying map key");
        return FM_ERR_NO_MEMORY;
    }
    map->entries[map->len].key = copy;
    map->entries[map->len].value = value;
    map->len += 1;
    fm_error_clear(err);
    return FM_OK;
}

fm_value *fm_map_get(const fm_map *map, const char *key)
{
    int idx = map_find(map, key);
    if (idx < 0) {
        return NULL;
    }
    return map->entries[idx].value;
}

int fm_map_has(const fm_map *map, const char *key)
{
    return map_find(map, key) >= 0;
}

fm_status fm_map_remove(fm_map *map, const char *key)
{
    int idx = map_find(map, key);
    if (idx < 0) {
        return FM_ERR_NOT_FOUND;
    }
    fm_free(map->entries[idx].key);
    fm_value_destroy(map->entries[idx].value);
    if ((size_t)idx + 1 < map->len) {
        memmove(
            &map->entries[idx],
            &map->entries[idx + 1],
            (map->len - (size_t)idx - 1) * sizeof(fm_map_entry)
        );
    }
    map->len -= 1;
    return FM_OK;
}

fm_status fm_map_clone_into(fm_map *dst, const fm_map *src, fm_error *err)
{
    size_t i;
    fm_status st;
    for (i = 0; i < src->len; i++) {
        fm_value *copy = fm_value_clone(src->entries[i].value);
        if (copy == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory cloning map");
            return FM_ERR_NO_MEMORY;
        }
        st = fm_map_set(dst, src->entries[i].key, copy, 0, err);
        if (st != FM_OK) {
            fm_value_destroy(copy);
            return st;
        }
    }
    return FM_OK;
}

fm_value *fm_value_null(void)
{
    fm_runtime_ensure(NULL);
    return value_alloc(FM_NULL);
}

fm_value *fm_value_bool(int value)
{
    fm_value *out;
    fm_runtime_ensure(NULL);
    out = value_alloc(FM_BOOL);
    if (out != NULL) {
        out->boolean = value ? 1 : 0;
    }
    return out;
}

fm_value *fm_value_int(int64_t value)
{
    fm_value *out;
    fm_runtime_ensure(NULL);
    out = value_alloc(FM_INT);
    if (out != NULL) {
        out->integer = value;
    }
    return out;
}

fm_value *fm_value_float(double value)
{
    fm_value *out;
    fm_runtime_ensure(NULL);
    out = value_alloc(FM_FLOAT);
    if (out != NULL) {
        out->floating = value;
    }
    return out;
}

fm_value *fm_value_string(const char *value)
{
    fm_value *out;
    fm_runtime_ensure(NULL);
    if (value == NULL) {
        return fm_value_null();
    }
    out = value_alloc(FM_STRING);
    if (out == NULL) {
        return NULL;
    }
    out->string = fm_strdup(value);
    if (out->string == NULL) {
        fm_free(out);
        return NULL;
    }
    return out;
}

fm_value *fm_value_list(void)
{
    fm_runtime_ensure(NULL);
    return value_alloc(FM_LIST);
}

fm_value *fm_value_map(void)
{
    fm_value *out;
    fm_runtime_ensure(NULL);
    out = value_alloc(FM_MAP);
    if (out != NULL) {
        fm_map_init(&out->map);
    }
    return out;
}

void fm_value_destroy(fm_value *value)
{
    size_t i;
    if (value == NULL) {
        return;
    }
    if (value->kind == FM_STRING) {
        fm_free(value->string);
    } else if (value->kind == FM_LIST) {
        for (i = 0; i < value->item_len; i++) {
            fm_value_destroy(value->items[i]);
        }
        fm_free(value->items);
    } else if (value->kind == FM_MAP) {
        fm_map_clear(&value->map);
    }
    fm_free(value);
}

fm_value *fm_value_clone(const fm_value *value)
{
    fm_value *out;
    size_t i;
    fm_error err;
    if (value == NULL) {
        return fm_value_null();
    }
    switch (value->kind) {
    case FM_NULL:
        return fm_value_null();
    case FM_BOOL:
        return fm_value_bool(value->boolean);
    case FM_INT:
        return fm_value_int(value->integer);
    case FM_FLOAT:
        return fm_value_float(value->floating);
    case FM_STRING:
        return fm_value_string(value->string);
    case FM_LIST:
        out = fm_value_list();
        if (out == NULL) {
            return NULL;
        }
        for (i = 0; i < value->item_len; i++) {
            fm_value *item = fm_value_clone(value->items[i]);
            if (item == NULL || fm_value_list_append(out, item, &err) != FM_OK) {
                fm_value_destroy(item);
                fm_value_destroy(out);
                return NULL;
            }
        }
        return out;
    case FM_MAP:
        out = fm_value_map();
        if (out == NULL) {
            return NULL;
        }
        if (fm_map_clone_into(&out->map, &value->map, &err) != FM_OK) {
            fm_value_destroy(out);
            return NULL;
        }
        return out;
    }
    return NULL;
}

fm_value_kind fm_value_kind_of(const fm_value *value)
{
    return value == NULL ? FM_NULL : value->kind;
}

int fm_value_as_bool(const fm_value *value, int *out)
{
    if (value == NULL || value->kind != FM_BOOL || out == NULL) {
        return 0;
    }
    *out = value->boolean;
    return 1;
}

int fm_value_as_int(const fm_value *value, int64_t *out)
{
    if (value == NULL || out == NULL) {
        return 0;
    }
    if (value->kind == FM_INT) {
        *out = value->integer;
        return 1;
    }
    if (value->kind == FM_FLOAT && value->floating == (double)(int64_t)value->floating) {
        *out = (int64_t)value->floating;
        return 1;
    }
    return 0;
}

int fm_value_as_float(const fm_value *value, double *out)
{
    if (value == NULL || out == NULL) {
        return 0;
    }
    if (value->kind == FM_FLOAT) {
        *out = value->floating;
        return 1;
    }
    if (value->kind == FM_INT) {
        *out = (double)value->integer;
        return 1;
    }
    return 0;
}

const char *fm_value_as_string(const fm_value *value)
{
    if (value == NULL || value->kind != FM_STRING) {
        return NULL;
    }
    return value->string;
}

size_t fm_value_list_len(const fm_value *value)
{
    if (value == NULL || value->kind != FM_LIST) {
        return 0;
    }
    return value->item_len;
}

const fm_value *fm_value_list_get(const fm_value *value, size_t index)
{
    if (value == NULL || value->kind != FM_LIST || index >= value->item_len) {
        return NULL;
    }
    return value->items[index];
}

fm_status fm_value_list_append(fm_value *list, fm_value *item, fm_error *err)
{
    fm_value **grown;
    size_t next_cap;
    if (list == NULL || list->kind != FM_LIST || item == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "list append requires a list and item");
        return FM_ERR_INVALID_ARG;
    }
    if (list->item_len == list->item_cap) {
        next_cap = list->item_cap == 0 ? 8 : list->item_cap * 2;
        grown = (fm_value **)fm_realloc(list->items, next_cap * sizeof(*grown));
        if (grown == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory growing list");
            return FM_ERR_NO_MEMORY;
        }
        list->items = grown;
        list->item_cap = next_cap;
    }
    list->items[list->item_len++] = item;
    fm_error_clear(err);
    return FM_OK;
}

size_t fm_value_map_len(const fm_value *value)
{
    if (value == NULL || value->kind != FM_MAP) {
        return 0;
    }
    return value->map.len;
}

const char *fm_value_map_key_at(const fm_value *value, size_t index)
{
    if (value == NULL || value->kind != FM_MAP || index >= value->map.len) {
        return NULL;
    }
    return value->map.entries[index].key;
}

const fm_value *fm_value_map_value_at(const fm_value *value, size_t index)
{
    if (value == NULL || value->kind != FM_MAP || index >= value->map.len) {
        return NULL;
    }
    return value->map.entries[index].value;
}

const fm_value *fm_value_map_get(const fm_value *value, const char *key)
{
    if (value == NULL || value->kind != FM_MAP) {
        return NULL;
    }
    return fm_map_get(&value->map, key);
}

fm_status fm_value_map_set(fm_value *map, const char *key, fm_value *item, fm_error *err)
{
    if (map == NULL || map->kind != FM_MAP) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "map set requires a map value");
        return FM_ERR_INVALID_ARG;
    }
    return fm_map_set(&map->map, key, item, 0, err);
}
