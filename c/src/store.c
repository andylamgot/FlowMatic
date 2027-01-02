#define _DEFAULT_SOURCE
#include "internal.h"

static void store_lock_raw(fm_store *store)
{
#ifdef FLOWMATIC_WITH_THREADS
    if (store != NULL && store->lock_ready) {
#  ifdef _WIN32
        EnterCriticalSection(&store->lock);
#  else
        pthread_mutex_lock(&store->lock);
#  endif
    }
#else
    (void)store;
#endif
}

static void store_unlock_raw(fm_store *store)
{
#ifdef FLOWMATIC_WITH_THREADS
    if (store != NULL && store->lock_ready) {
#  ifdef _WIN32
        LeaveCriticalSection(&store->lock);
#  else
        pthread_mutex_unlock(&store->lock);
#  endif
    }
#else
    (void)store;
#endif
}

fm_store *fm_store_create_limit(int32_t max_entries, fm_error *err)
{
    fm_store *store;
    fm_runtime_ensure(err);
    store = (fm_store *)fm_malloc(sizeof(*store));
    if (store == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating store");
        return NULL;
    }
    memset(store, 0, sizeof(*store));
    fm_map_init(&store->map);
    store->max_entries = max_entries > 0 ? max_entries : FM_DEFAULT_MAX_STORE_ENTRIES;
#ifdef FLOWMATIC_WITH_THREADS
#  ifdef _WIN32
    InitializeCriticalSection(&store->lock);
#  else
    {
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&store->lock, &attr);
        pthread_mutexattr_destroy(&attr);
    }
#  endif
    store->lock_ready = 1;
#endif
    fm_error_clear(err);
    return store;
}

fm_store *fm_store_create(fm_error *err)
{
    return fm_store_create_limit(FM_DEFAULT_MAX_STORE_ENTRIES, err);
}

void fm_store_destroy(fm_store *store)
{
    if (store == NULL) {
        return;
    }
#ifdef FLOWMATIC_WITH_THREADS
    if (store->lock_ready) {
#  ifdef _WIN32
        DeleteCriticalSection(&store->lock);
#  else
        pthread_mutex_destroy(&store->lock);
#  endif
        store->lock_ready = 0;
    }
#endif
    fm_map_clear(&store->map);
    fm_free(store);
}

fm_status fm_store_set(fm_store *store, const char *key, fm_value *value, fm_error *err)
{
    fm_status st;
    if (store == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "store is NULL");
        return FM_ERR_INVALID_ARG;
    }
    store_lock_raw(store);
    st = fm_map_set(&store->map, key, value, store->max_entries, err);
    store_unlock_raw(store);
    return st;
}

const fm_value *fm_store_get(const fm_store *store, const char *key)
{
    fm_value *value;
    if (store == NULL) {
        return NULL;
    }
    store_lock_raw((fm_store *)store);
    value = fm_map_get(&store->map, key);
    store_unlock_raw((fm_store *)store);
    return value;
}

int fm_store_has(const fm_store *store, const char *key)
{
    int has;
    if (store == NULL) {
        return 0;
    }
    store_lock_raw((fm_store *)store);
    has = fm_map_has(&store->map, key);
    store_unlock_raw((fm_store *)store);
    return has;
}

fm_status fm_store_remove(fm_store *store, const char *key, fm_error *err)
{
    fm_status st;
    if (store == NULL || key == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "store remove requires store and key");
        return FM_ERR_INVALID_ARG;
    }
    store_lock_raw(store);
    st = fm_map_remove(&store->map, key);
    store_unlock_raw(store);
    if (st != FM_OK) {
        fm_error_set(err, st, "key '%s' was not found", key);
        return st;
    }
    fm_error_clear(err);
    return FM_OK;
}

size_t fm_store_len(const fm_store *store)
{
    size_t len;
    if (store == NULL) {
        return 0;
    }
    store_lock_raw((fm_store *)store);
    len = store->map.len;
    store_unlock_raw((fm_store *)store);
    return len;
}

const char *fm_store_key_at(const fm_store *store, size_t index)
{
    const char *key;
    if (store == NULL) {
        return NULL;
    }
    store_lock_raw((fm_store *)store);
    if (index >= store->map.len) {
        store_unlock_raw((fm_store *)store);
        return NULL;
    }
    key = store->map.entries[index].key;
    store_unlock_raw((fm_store *)store);
    return key;
}

fm_status fm_store_clone(const fm_store *src, fm_store **out, fm_error *err)
{
    fm_store *dst;
    fm_status st;
    if (src == NULL || out == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "store clone requires source and output");
        return FM_ERR_INVALID_ARG;
    }
    dst = fm_store_create_limit(src->max_entries, err);
    if (dst == NULL) {
        return FM_ERR_NO_MEMORY;
    }
    store_lock_raw((fm_store *)src);
    st = fm_map_clone_into(&dst->map, &src->map, err);
    store_unlock_raw((fm_store *)src);
    if (st != FM_OK) {
        fm_store_destroy(dst);
        return st;
    }
    *out = dst;
    return FM_OK;
}

fm_status fm_store_copy_from_value(fm_store *store, const fm_value *map, fm_error *err)
{
    size_t i;
    fm_status st;
    if (store == NULL || map == NULL || map->kind != FM_MAP) {
        fm_error_set(err, FM_ERR_TYPE, "store copy requires a map value");
        return FM_ERR_TYPE;
    }
    for (i = 0; i < map->map.len; i++) {
        fm_value *copy = fm_value_clone(map->map.entries[i].value);
        if (copy == NULL) {
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory copying store");
            return FM_ERR_NO_MEMORY;
        }
        st = fm_store_set(store, map->map.entries[i].key, copy, err);
        if (st != FM_OK) {
            fm_value_destroy(copy);
            return st;
        }
    }
    return FM_OK;
}

fm_status fm_store_to_value(const fm_store *store, fm_value **out, fm_error *err)
{
    fm_value *map;
    size_t i;
    fm_status st;
    if (store == NULL || out == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "store to value requires store and output");
        return FM_ERR_INVALID_ARG;
    }
    map = fm_value_map();
    if (map == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory converting store");
        return FM_ERR_NO_MEMORY;
    }
    store_lock_raw((fm_store *)store);
    for (i = 0; i < store->map.len; i++) {
        fm_value *copy = fm_value_clone(store->map.entries[i].value);
        if (copy == NULL) {
            store_unlock_raw((fm_store *)store);
            fm_value_destroy(map);
            fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory converting store");
            return FM_ERR_NO_MEMORY;
        }
        st = fm_value_map_set(map, store->map.entries[i].key, copy, err);
        if (st != FM_OK) {
            store_unlock_raw((fm_store *)store);
            fm_value_destroy(copy);
            fm_value_destroy(map);
            return st;
        }
    }
    store_unlock_raw((fm_store *)store);
    *out = map;
    fm_error_clear(err);
    return FM_OK;
}

fm_status fm_store_lock(fm_store *store, fm_error *err)
{
    if (store == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "store is NULL");
        return FM_ERR_INVALID_ARG;
    }
    store_lock_raw(store);
    fm_error_clear(err);
    return FM_OK;
}

fm_status fm_store_unlock(fm_store *store, fm_error *err)
{
    if (store == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "store is NULL");
        return FM_ERR_INVALID_ARG;
    }
    store_unlock_raw(store);
    fm_error_clear(err);
    return FM_OK;
}
