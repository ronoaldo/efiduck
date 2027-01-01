#include "smbios.h"

const char *smbios_get_string(const uint8_t *record, uint8_t formatted_len, uint8_t string_index) {
    if (record == NULL || formatted_len < 4 || string_index == 0) {
        return NULL;
    }

    const char *cursor = (const char *)(record + formatted_len);

    /* Per SMBIOS spec, an empty string section starts with two NUL bytes. */
    if (cursor[0] == '\0' && cursor[1] == '\0') {
        return NULL;
    }

    uint8_t current = 1;
    while (*cursor != '\0') {
        if (current == string_index) {
            return cursor;
        }
        /* Advance past the current NUL-terminated string */
        while (*cursor != '\0') {
            cursor++;
        }
        cursor++; /* Skip NUL terminator; next '\0' means end of string section */
        current++;
    }

    return NULL;
}

int smbios_parse_type1(const uint8_t *record, SmbiosType1View *out) {
    if (record == NULL || out == NULL) {
        return 0;
    }

    uint8_t type = record[0];
    uint8_t len = record[1];
    if (type != SMBIOS_TYPE_SYSTEM_INFORMATION || len < SMBIOS_TYPE1_MIN_LEN_2_0) {
        return 0;
    }

    out->handle = (uint16_t)((uint16_t)record[2] | ((uint16_t)record[3] << 8));
    out->length = len;

    out->manufacturer_idx  = record[0x04];
    out->product_name_idx  = record[0x05];
    out->version_idx       = record[0x06];
    out->serial_number_idx = record[0x07];

    out->manufacturer  = smbios_get_string(record, len, out->manufacturer_idx);
    out->product_name  = smbios_get_string(record, len, out->product_name_idx);
    out->version       = smbios_get_string(record, len, out->version_idx);
    out->serial_number = smbios_get_string(record, len, out->serial_number_idx);

    if (len >= SMBIOS_TYPE1_MIN_LEN_2_4) {
        out->sku_number_idx = record[0x19];
        out->family_idx     = record[0x1A];
        out->sku_number     = smbios_get_string(record, len, out->sku_number_idx);
        out->family         = smbios_get_string(record, len, out->family_idx);
    } else {
        out->sku_number_idx = 0;
        out->family_idx     = 0;
        out->sku_number     = NULL;
        out->family         = NULL;
    }

    return 1;
}
