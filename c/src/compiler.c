#include "internal.h"

static const char *value_string_or_null(const fm_value *obj, const char *key)
{
    const fm_value *v;
    if (obj == NULL || fm_value_kind_of(obj) != FM_MAP) {
        return NULL;
    }
    v = fm_value_map_get(obj, key);
    if (v == NULL || fm_value_kind_of(v) == FM_NULL) {
        return NULL;
    }
    return fm_value_as_string(v);
}

static int read_int_field(const fm_value *obj, const char *key, int64_t *out)
{
    const fm_value *v = fm_value_map_get(obj, key);
    if (v == NULL) {
        return 0;
    }
    return fm_value_as_int(v, out);
}

fm_registry *fm_registry_create(fm_error *err)
{
    fm_registry *registry;
    fm_runtime_ensure(err);
    registry = (fm_registry *)fm_malloc(sizeof(*registry));
    if (registry == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory creating registry");
        return NULL;
    }
    registry->head = NULL;
    fm_error_clear(err);
    return registry;
}

void fm_registry_destroy(fm_registry *registry)
{
    fm_reg_entry *entry;
    fm_reg_entry *next;
    if (registry == NULL) {
        return;
    }
    entry = registry->head;
    while (entry != NULL) {
        next = entry->next;
        fm_free(entry->type);
        fm_free(entry);
        entry = next;
    }
    fm_free(registry);
}

fm_status fm_registry_register(
    fm_registry *registry,
    const char *type,
    fm_factory_fn factory,
    void *user,
    fm_error *err
)
{
    fm_reg_entry *entry;
    if (registry == NULL || type == NULL || type[0] == '\0' || factory == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "node type must not be blank");
        return FM_ERR_INVALID_ARG;
    }
    entry = registry->head;
    while (entry != NULL) {
        if (strcmp(entry->type, type) == 0) {
            entry->factory = factory;
            entry->user = user;
            fm_error_clear(err);
            return FM_OK;
        }
        entry = entry->next;
    }
    entry = (fm_reg_entry *)fm_malloc(sizeof(*entry));
    if (entry == NULL) {
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory registering node type");
        return FM_ERR_NO_MEMORY;
    }
    entry->type = fm_strdup(type);
    if (entry->type == NULL) {
        fm_free(entry);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory registering node type");
        return FM_ERR_NO_MEMORY;
    }
    entry->factory = factory;
    entry->user = user;
    entry->next = registry->head;
    registry->head = entry;
    fm_error_clear(err);
    return FM_OK;
}

int fm_registry_contains(const fm_registry *registry, const char *type)
{
    fm_reg_entry *entry;
    if (registry == NULL || type == NULL) {
        return 0;
    }
    entry = registry->head;
    while (entry != NULL) {
        if (strcmp(entry->type, type) == 0) {
            return 1;
        }
        entry = entry->next;
    }
    return 0;
}

static fm_node *registry_create_node(fm_registry *registry, const char *type, const fm_value *spec, fm_error *err)
{
    fm_reg_entry *entry = registry->head;
    while (entry != NULL) {
        if (strcmp(entry->type, type) == 0) {
            return entry->factory(entry->user, spec, err);
        }
        entry = entry->next;
    }
    fm_error_set(err, FM_ERR_COMPILE, "Unknown node type '%s'", type);
    return NULL;
}

static void compiled_add_node(fm_compiled *compiled, const char *id, fm_node *node)
{
    fm_compiled_entry *entry = (fm_compiled_entry *)fm_malloc(sizeof(*entry));
    if (entry == NULL) {
        return;
    }
    entry->id = fm_strdup(id);
    entry->node = node;
    node->compiled_owned = 1;
    entry->next = compiled->nodes;
    compiled->nodes = entry;
}

static fm_node *compiled_find(fm_compiled *compiled, const char *id)
{
    fm_compiled_entry *entry = compiled->nodes;
    while (entry != NULL) {
        if (strcmp(entry->id, id) == 0) {
            return entry->node;
        }
        entry = entry->next;
    }
    return NULL;
}

static fm_compiled *compile_fail(
    fm_compiled *compiled,
    fm_value *root,
    fm_error *err,
    fm_status code,
    const char *fmt,
    ...
)
{
    char msg[FM_ERRMSG_MAX];
    va_list ap;
    msg[0] = '\0';
    if (fmt != NULL) {
        va_start(ap, fmt);
        vsnprintf(msg, sizeof(msg), fmt, ap);
        va_end(ap);
        msg[FM_ERRMSG_MAX - 1] = '\0';
    } else if (err != NULL) {
        snprintf(msg, sizeof(msg), "%s", err->message);
        if (code == FM_OK) {
            code = err->code != FM_OK ? err->code : FM_ERR_COMPILE;
        }
    }
    if (compiled != NULL) {
        fm_compiled_destroy(compiled);
    }
    fm_value_destroy(root);
    if (fmt != NULL) {
        fm_error_set(err, code, "%s", msg);
    } else if (err != NULL) {
        err->code = code;
        snprintf(err->message, FM_ERRMSG_MAX, "%s", msg);
        err->message[FM_ERRMSG_MAX - 1] = '\0';
    }
    return NULL;
}

static void registered_types_text(fm_registry *registry, char *buf, size_t cap)
{
    fm_reg_entry *entry;
    size_t used = 0;
    buf[0] = '\0';
    entry = registry->head;
    while (entry != NULL) {
        size_t n = strlen(entry->type);
        if (used + n + 3 >= cap) {
            break;
        }
        if (used > 0) {
            buf[used++] = ',';
            buf[used++] = ' ';
        }
        memcpy(buf + used, entry->type, n);
        used += n;
        buf[used] = '\0';
        entry = entry->next;
    }
}

void fm_compiled_destroy(fm_compiled *compiled)
{
    fm_compiled_entry *entry;
    fm_compiled_entry *next;
    if (compiled == NULL) {
        return;
    }
    fm_node_destroy(compiled->flow);
    entry = compiled->nodes;
    while (entry != NULL) {
        next = entry->next;
        fm_node_destroy(entry->node);
        fm_free(entry->id);
        fm_free(entry);
        entry = next;
    }
    fm_free(compiled->start_id);
    fm_free(compiled);
}

fm_compiled *fm_compile(fm_registry *registry, const char *json, const fm_limits *limits, fm_error *err)
{
    fm_value *root = NULL;
    fm_compiled *compiled;
    fm_limits use;
    const char *start_id;
    const fm_value *nodes;
    const fm_value *edges;
    size_t i;
    fm_status st;
    int64_t timeout_ms;
    int64_t max_steps;
    if (registry == NULL || json == NULL) {
        fm_error_set(err, FM_ERR_INVALID_ARG, "compile requires a registry and JSON");
        return NULL;
    }
    use = limits != NULL ? *limits : fm_limits_default();
    st = fm_json_parse(json, strlen(json), &use, &root, err);
    if (st != FM_OK) {
        if (err != NULL && err->code == FM_ERR_COMPILE) {
            char tmp[FM_ERRMSG_MAX];
            snprintf(tmp, sizeof(tmp), "Workflow JSON is invalid: %.480s", err->message);
            fm_error_set(err, FM_ERR_COMPILE, "%s", tmp);
        }
        return NULL;
    }
    if (fm_value_kind_of(root) != FM_MAP) {
        return compile_fail(NULL, root, err, FM_ERR_COMPILE, "Workflow JSON is invalid: root must be an object");
    }
    start_id = value_string_or_null(root, "start_node_id");
    if (start_id == NULL) {
        return compile_fail(NULL, root, err, FM_ERR_COMPILE, "Workflow is missing start_node_id");
    }
    nodes = fm_value_map_get(root, "nodes");
    if (nodes == NULL || fm_value_kind_of(nodes) != FM_LIST) {
        return compile_fail(NULL, root, err, FM_ERR_COMPILE, "Workflow is missing nodes");
    }
    if (fm_value_list_len(nodes) == 0) {
        return compile_fail(NULL, root, err, FM_ERR_COMPILE, "Workflow has no nodes");
    }
    compiled = (fm_compiled *)fm_malloc(sizeof(*compiled));
    if (compiled == NULL) {
        return compile_fail(NULL, root, err, FM_ERR_NO_MEMORY, "out of memory compiling workflow");
    }
    memset(compiled, 0, sizeof(*compiled));
    compiled->limits = use;
    for (i = 0; i < fm_value_list_len(nodes); i++) {
        const fm_value *spec = fm_value_list_get(nodes, i);
        const char *id;
        const char *type;
        fm_node *node;
        char types[256];
        if (spec == NULL || fm_value_kind_of(spec) != FM_MAP) {
            return compile_fail(compiled, root, err, FM_ERR_COMPILE, "A node is missing id");
        }
        id = value_string_or_null(spec, "id");
        if (id == NULL) {
            return compile_fail(compiled, root, err, FM_ERR_COMPILE, "A node is missing id");
        }
        type = value_string_or_null(spec, "type");
        if (type == NULL) {
            return compile_fail(compiled, root, err, FM_ERR_COMPILE, "Node '%s' is missing type", id);
        }
        if (compiled_find(compiled, id) != NULL) {
            return compile_fail(compiled, root, err, FM_ERR_COMPILE, "Duplicate node id '%s'", id);
        }
        if (!fm_registry_contains(registry, type)) {
            registered_types_text(registry, types, sizeof(types));
            return compile_fail(
                compiled,
                root,
                err,
                FM_ERR_COMPILE,
                "Unknown node type '%s' for node '%s'. Registered types: %s",
                type,
                id,
                types
            );
        }
        node = registry_create_node(registry, type, spec, err);
        if (node == NULL) {
            if (err != NULL && err->code == FM_OK) {
                return compile_fail(compiled, root, err, FM_ERR_COMPILE, "Factory failed for node '%s'", id);
            }
            return compile_fail(compiled, root, err, FM_OK, NULL);
        }
        compiled_add_node(compiled, id, node);
        if (compiled_find(compiled, id) == NULL) {
            fm_node_destroy(node);
            return compile_fail(compiled, root, err, FM_ERR_NO_MEMORY, "out of memory compiling workflow");
        }
    }
    if (compiled_find(compiled, start_id) == NULL) {
        return compile_fail(
            compiled,
            root,
            err,
            FM_ERR_COMPILE,
            "start_node_id '%s' does not match any node",
            start_id
        );
    }
    edges = fm_value_map_get(root, "edges");
    if (edges != NULL && fm_value_kind_of(edges) != FM_NULL) {
        if (fm_value_kind_of(edges) != FM_LIST) {
            return compile_fail(compiled, root, err, FM_ERR_COMPILE, "Workflow edges must be an array");
        }
        for (i = 0; i < fm_value_list_len(edges); i++) {
            const fm_value *edge = fm_value_list_get(edges, i);
            const char *source;
            const char *action;
            const fm_value *target_el;
            fm_node *source_node;
            if (edge == NULL || fm_value_kind_of(edge) != FM_MAP) {
                return compile_fail(compiled, root, err, FM_ERR_COMPILE, "An edge is missing source");
            }
            source = value_string_or_null(edge, "source");
            if (source == NULL) {
                return compile_fail(compiled, root, err, FM_ERR_COMPILE, "An edge is missing source");
            }
            action = value_string_or_null(edge, "action");
            if (action == NULL) {
                action = "default";
            }
            source_node = compiled_find(compiled, source);
            if (source_node == NULL) {
                return compile_fail(
                    compiled,
                    root,
                    err,
                    FM_ERR_COMPILE,
                    "Edge source '%s' does not match any node",
                    source
                );
            }
            target_el = fm_value_map_get(edge, "target");
            if (target_el == NULL || fm_value_kind_of(target_el) == FM_NULL) {
                continue;
            }
            if (fm_value_kind_of(target_el) != FM_STRING) {
                return compile_fail(compiled, root, err, FM_ERR_COMPILE, "Edge from '%s' has an invalid target", source);
            }
            {
                const char *target = fm_value_as_string(target_el);
                fm_node *target_node = compiled_find(compiled, target);
                if (target_node == NULL) {
                    return compile_fail(
                        compiled,
                        root,
                        err,
                        FM_ERR_COMPILE,
                        "Dangling edge: '%s' --%s--> '%s' but '%s' is not a node",
                        source,
                        action,
                        target,
                        target
                    );
                }
                if (fm_node_next(source_node, target_node, action, err) != FM_OK) {
                    return compile_fail(compiled, root, err, FM_OK, NULL);
                }
            }
        }
    }
    if (read_int_field(root, "timeout_ms", &timeout_ms)) {
        compiled->limits.timeout_ms = timeout_ms;
    }
    if (read_int_field(root, "max_steps", &max_steps)) {
        compiled->limits.max_steps = (int32_t)max_steps;
    }
    if (fm_limits_validate(&compiled->limits, err) != FM_OK) {
        return compile_fail(compiled, root, err, FM_ERR_COMPILE, NULL);
    }
    compiled->start_id = fm_strdup(start_id);
    compiled->flow = fm_flow_create(compiled_find(compiled, start_id), &compiled->limits, err);
    fm_value_destroy(root);
    if (compiled->start_id == NULL || compiled->flow == NULL) {
        fm_compiled_destroy(compiled);
        fm_error_set(err, FM_ERR_NO_MEMORY, "out of memory compiling workflow");
        return NULL;
    }
    fm_error_clear(err);
    return compiled;
}

fm_node *fm_compiled_flow(fm_compiled *compiled)
{
    return compiled == NULL ? NULL : compiled->flow;
}

fm_node *fm_compiled_node(fm_compiled *compiled, const char *id)
{
    if (compiled == NULL || id == NULL) {
        return NULL;
    }
    return compiled_find(compiled, id);
}

const char *fm_compiled_start_id(const fm_compiled *compiled)
{
    return compiled == NULL ? NULL : compiled->start_id;
}

fm_limits fm_compiled_limits(const fm_compiled *compiled)
{
    if (compiled == NULL) {
        return fm_limits_default();
    }
    return compiled->limits;
}
