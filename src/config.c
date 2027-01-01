#include "config.h"

static int is_space(char c) {
    return c == ' ' || c == '\t';
}

static char to_lower_ascii(char c) {
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

static int key_equals(const char *key, size_t key_len, const char *lit) {
    size_t i = 0;
    while (i < key_len && lit[i] != '\0') {
        if (to_lower_ascii(key[i]) != lit[i]) {
            return 0;
        }
        i++;
    }
    return i == key_len && lit[i] == '\0';
}

static void copy_sanitized_ascii(char *dst, size_t dst_max, const char *src, size_t src_len) {
    size_t out = 0;
    for (size_t i = 0; i < src_len && out < dst_max; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c >= 0x20 && c <= 0x7E) {
            dst[out++] = (char)c;
        }
    }
    dst[out] = '\0';
}

static void set_string_field(
    int *has_flag,
    char *dst,
    const char *val,
    size_t val_len,
    unsigned int *parsed_fields
) {
    copy_sanitized_ascii(dst, EFIDUCK_MAX_STR_LEN, val, val_len);
    if (dst[0] != '\0') {
        if (!(*has_flag)) {
            (*parsed_fields)++;
        }
        *has_flag = 1;
    } else {
        if (*has_flag) {
            (*parsed_fields)--;
        }
        *has_flag = 0;
    }
}

static void set_chainload_field(int *has_flag, char *dst, const char *val, size_t val_len) {
    char tmp[EFIDUCK_MAX_PATH_LEN + 1];
    copy_sanitized_ascii(tmp, EFIDUCK_MAX_PATH_LEN, val, val_len);

    if (tmp[0] == '\0') {
        dst[0] = '\0';
        *has_flag = 0;
        return;
    }

    /* Normalize '/' to '\' and ensure a leading '\' for UEFI file paths */
    size_t out = 0;
    if (tmp[0] != '\\' && tmp[0] != '/') {
        dst[out++] = '\\';
    }
    for (size_t i = 0; tmp[i] != '\0' && out < EFIDUCK_MAX_PATH_LEN; i++) {
        dst[out++] = (tmp[i] == '/') ? '\\' : tmp[i];
    }
    dst[out] = '\0';
    *has_flag = 1;
}

void efiduck_config_init(EfiduckConfig *cfg) {
    if (cfg == NULL) {
        return;
    }
    unsigned char *p = (unsigned char *)cfg;
    for (size_t i = 0; i < sizeof(*cfg); i++) {
        p[i] = 0;
    }
    cfg->verbose = 1;
}

int efiduck_config_parse(const char *data, size_t len, EfiduckConfig *cfg) {
    if (cfg == NULL) {
        return 0;
    }

    efiduck_config_init(cfg);
    if (data == NULL || len == 0) {
        return 1;
    }

    size_t pos = 0;

    /* Skip optional UTF-8 BOM (EF BB BF) */
    if (len >= 3 &&
        (unsigned char)data[0] == 0xEF &&
        (unsigned char)data[1] == 0xBB &&
        (unsigned char)data[2] == 0xBF) {
        pos = 3;
    }

    while (pos < len) {
        size_t line_start = pos;
        while (pos < len && data[pos] != '\n' && data[pos] != '\r') {
            pos++;
        }
        size_t line_end = pos;

        if (pos < len && data[pos] == '\r') {
            pos++;
        }
        if (pos < len && data[pos] == '\n') {
            pos++;
        }

        while (line_start < line_end && is_space(data[line_start])) {
            line_start++;
        }
        while (line_end > line_start && is_space(data[line_end - 1])) {
            line_end--;
        }

        if (line_start == line_end || data[line_start] == '#' || data[line_start] == ';') {
            continue;
        }

        size_t eq = line_start;
        while (eq < line_end && data[eq] != '=') {
            eq++;
        }
        if (eq == line_end) {
            cfg->unknown_keys++;
            continue;
        }

        size_t key_start = line_start;
        size_t key_end = eq;
        while (key_end > key_start && is_space(data[key_end - 1])) {
            key_end--;
        }
        size_t key_len = key_end - key_start;
        const char *key = data + key_start;

        size_t val_start = eq + 1;
        size_t val_end = line_end;
        while (val_start < val_end && is_space(data[val_start])) {
            val_start++;
        }
        while (val_end > val_start && is_space(data[val_end - 1])) {
            val_end--;
        }

        if (val_end - val_start >= 2) {
            char first = data[val_start];
            char last = data[val_end - 1];
            if ((first == '"' && last == '"') || (first == '\'' && last == '\'')) {
                val_start++;
                val_end--;
            }
        }

        const char *val = data + val_start;
        size_t val_len = val_end - val_start;

        if (key_equals(key, key_len, "manufacturer")) {
            set_string_field(&cfg->has_manufacturer, cfg->manufacturer, val, val_len, &cfg->parsed_fields);
        } else if (key_equals(key, key_len, "product_name") || key_equals(key, key_len, "product")) {
            set_string_field(&cfg->has_product_name, cfg->product_name, val, val_len, &cfg->parsed_fields);
        } else if (key_equals(key, key_len, "version")) {
            set_string_field(&cfg->has_version, cfg->version, val, val_len, &cfg->parsed_fields);
        } else if (key_equals(key, key_len, "serial_number") || key_equals(key, key_len, "serial")) {
            set_string_field(&cfg->has_serial_number, cfg->serial_number, val, val_len, &cfg->parsed_fields);
        } else if (key_equals(key, key_len, "sku_number") || key_equals(key, key_len, "sku")) {
            set_string_field(&cfg->has_sku_number, cfg->sku_number, val, val_len, &cfg->parsed_fields);
        } else if (key_equals(key, key_len, "family")) {
            set_string_field(&cfg->has_family, cfg->family, val, val_len, &cfg->parsed_fields);
        } else if (key_equals(key, key_len, "chainload")) {
            set_chainload_field(&cfg->has_chainload, cfg->chainload, val, val_len);
        } else if (key_equals(key, key_len, "verbose")) {
            if (key_equals(val, val_len, "0") || key_equals(val, val_len, "false") || key_equals(val, val_len, "no")) {
                cfg->verbose = 0;
            } else if (key_equals(val, val_len, "1") || key_equals(val, val_len, "true") || key_equals(val, val_len, "yes")) {
                cfg->verbose = 1;
            }
        } else {
            cfg->unknown_keys++;
        }
    }

    return 1;
}
